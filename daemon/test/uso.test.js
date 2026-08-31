'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { lerToken, coletar, TokenExpirado } = require('../src/uso.js');

function respostaCom(cabecalhos, status = 200) {
  // Case-insensitive como o Headers real do fetch: um Map cru mascararia um
  // erro de capitalizacao no nome do cabecalho.
  const m = new Map(Object.entries(cabecalhos).map(([k, v]) => [k.toLowerCase(), v]));
  return async () => ({
    ok: status < 400, status,
    headers: { get: (n) => m.get(String(n).toLowerCase()) },
  });
}

test('lerToken tira o accessToken do formato direto', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, JSON.stringify({ accessToken: 'abc123' }));
  assert.equal(lerToken(f), 'abc123');
});

test('lerToken tira o accessToken do formato aninhado', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, JSON.stringify({ claudeAiOauth: { accessToken: 'xyz789' } }));
  assert.equal(lerToken(f), 'xyz789');
});

test('lerToken devolve null se o arquivo nao existe', () => {
  assert.equal(lerToken(path.join(os.tmpdir(), 'nao-existe-mesmo.json')), null);
});

test('lerToken devolve null em JSON invalido, sem lancar', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, '{{{ nao e json');
  assert.equal(lerToken(f), null);
});

test('coletar le os cabecalhos de 5h e 7d', async () => {
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: respostaCom({
      'anthropic-ratelimit-unified-5h-utilization': '0.235',
      // Epoch de verdade: o piso de 1e9 em uso.js descarta numero pequeno demais
      // para ser data (era uma data em texto lida como numero).
      'anthropic-ratelimit-unified-5h-reset': '1755000000',
      'anthropic-ratelimit-unified-7d-utilization': '0.412',
    }),
  });
  assert.equal(r.session_pct, 24, 'fracao 0..1 vira percentual arredondado');
  assert.equal(r.resets_at, 1755000000);
  assert.equal(r.week_pct, 41);
  assert.equal(r.collected_at, 5000, 'a hora da coleta, nao a do envio');
});

test('coletar devolve null quando os cabecalhos nao vem', async () => {
  // Conta que nao e Pro/Max: nao ha barra a mostrar, e inventar seria mentir.
  const r = await coletar({ token: 't', agora: 5000, buscar: respostaCom({}) });
  assert.equal(r, null);
});

test('coletar lanca TokenExpirado em 401', async () => {
  await assert.rejects(
    () => coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 401) }),
    TokenExpirado);
});

test('coletar lanca TokenExpirado em 403', async () => {
  await assert.rejects(
    () => coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 403) }),
    TokenExpirado);
});

test('coletar devolve null em erro de rede, sem lancar', async () => {
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: async () => { throw new Error('ENOTFOUND'); },
  });
  assert.equal(r, null);
});

test('coletar devolve null em 500, sem lancar', async () => {
  const r = await coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 500) });
  assert.equal(r, null);
});

test('o token nunca aparece na mensagem de erro do TokenExpirado', async () => {
  const segredo = 'sk-ant-oat01-SEGREDO-NAO-VAZAR';
  try {
    await coletar({ token: segredo, agora: 1, buscar: respostaCom({}, 401) });
    assert.fail('devia ter lancado');
  } catch (e) {
    assert.ok(!String(e.message).includes(segredo));
    assert.ok(!String(e.stack).includes(segredo));
  }
});

test('cabecalho de 7d ausente omite week_pct em vez de zerar', async () => {
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: respostaCom({
      'anthropic-ratelimit-unified-5h-utilization': '0.5',
      'anthropic-ratelimit-unified-5h-reset': '9000',
    }),
  });
  assert.equal(r.session_pct, 50);
  assert.equal(r.week_pct, undefined, 'zero diria "voce nao usou nada esta semana"');
  assert.ok(!('week_pct' in JSON.parse(JSON.stringify(r))));
});

test('cabecalho de reset ausente omite resets_at em vez de zerar', async () => {
  // Epoch 0 viraria uma contagem regressiva a partir de 1970 na tela.
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: respostaCom({ 'anthropic-ratelimit-unified-5h-utilization': '0.5' }),
  });
  assert.equal(r.session_pct, 50);
  assert.equal(r.resets_at, undefined);
});

test('coletar manda o token no Authorization e um corpo minimo', async () => {
  let visto = null;
  await coletar({
    token: 'tok', agora: 1,
    buscar: async (url, opts) => { visto = { url, opts }; return respostaCom({})(); },
  });
  assert.equal(visto.url, 'https://api.anthropic.com/v1/messages');
  assert.equal(visto.opts.headers.Authorization, 'Bearer tok');
  const corpo = JSON.parse(visto.opts.body);
  assert.equal(corpo.max_tokens, 1, 'o menor request que ainda devolve os cabecalhos');
});

test('utilization fora de faixa e travado em [0,100]', async () => {
  const r = await coletar({ token: 't', agora: 1,
    buscar: respostaCom({ 'anthropic-ratelimit-unified-5h-utilization': '45' }) });
  assert.equal(r.session_pct, 100);
});

test('reset em texto RFC3339 e descartado em vez de virar o ano', async () => {
  const r = await coletar({ token: 't', agora: 1,
    buscar: respostaCom({
      'anthropic-ratelimit-unified-5h-utilization': '0.5',
      'anthropic-ratelimit-unified-5h-reset': '2026-08-31T12:00:00Z' }) });
  assert.equal(r.resets_at, undefined);
});
