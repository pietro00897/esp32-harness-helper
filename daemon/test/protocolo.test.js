'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { montar, MAX_AGENTES } = require('../src/protocolo.js');

const agente = (over) => Object.assign({
  id: 'claude', nome: 'CLAUDE',
  estado: 'LIVRE', desde: 900, tool: '', project: '', model: '',
  contextPct: -1, tokens: 0, message: '', sessions: 0,
}, over);

const hermes = (over) => agente(Object.assign({ id: 'hermes', nome: 'HERMES' }, over));

test('monta o objeto com t e a lista de agentes', () => {
  const o = montar({ agentes: [agente(), hermes()], agora: 1000 });
  assert.equal(o.t, 1000);
  assert.ok(Array.isArray(o.agents), 'agents e uma lista, nao um objeto');
  assert.equal(o.agents.length, 2);
  assert.equal(o.agents[0].id, 'claude');
  assert.equal(o.agents[1].id, 'hermes');
});

test('a ordem da lista e preservada: ela e a ordem das telas', () => {
  const o = montar({ agentes: [hermes(), agente()], agora: 1000 });
  assert.deepEqual(o.agents.map((a) => a.id), ['hermes', 'claude']);
});

test('lista vazia e valida: nenhum agente configurado', () => {
  // Nao e o mesmo que "desconectado" -- e "nao ha o que mostrar". O firmware
  // precisa aguentar isso sem acessar posicao nenhuma.
  const o = montar({ agentes: [], agora: 1000 });
  assert.deepEqual(o.agents, []);
  assert.equal(o.t, 1000);
});

test('agentes alem do teto do firmware sao cortados aqui', () => {
  const muitos = [];
  for (let i = 0; i < MAX_AGENTES + 3; i++) muitos.push(agente({ id: 'a' + i }));
  const o = montar({ agentes: muitos, agora: 1 });
  assert.equal(o.agents.length, MAX_AGENTES);
  assert.equal(o.agents[MAX_AGENTES - 1].id, 'a' + (MAX_AGENTES - 1));
});

test('t nunca e zero', () => {
  // O firmware usa 0 como sentinela de "ainda nao recebi nada" e mostraria um
  // SEM CONEXAO permanente e convincente enquanto tudo funciona.
  const o = montar({ agentes: [agente()], agora: 0 });
  assert.ok(o.t > 0);
});

test('traduz os nomes internos para os do fio', () => {
  const o = montar({
    agentes: [agente({ estado: 'PRECISA_DE_VOCE', contextPct: 34, message: 'oi' }),
              hermes({ estado: 'TRABALHANDO' })],
    agora: 1000,
  });
  assert.equal(o.agents[0].state, 'NEEDS_YOU');
  assert.equal(o.agents[0].context_pct, 34);
  assert.equal(o.agents[0].message, 'oi');
  assert.equal(o.agents[1].state, 'WORKING');
});

test('traduz todos os cinco estados', () => {
  const pares = [
    ['TRABALHANDO', 'WORKING'], ['PRECISA_DE_VOCE', 'NEEDS_YOU'],
    ['TERMINOU', 'DONE'], ['LIVRE', 'IDLE'], ['DESCONECTADO', 'DISCONNECTED'],
  ];
  for (const [interno, fio] of pares) {
    const o = montar({ agentes: [agente({ estado: interno })], agora: 1 });
    assert.equal(o.agents[0].state, fio, interno);
  }
});

test('usage vem do agente que tem, e so quando ha dado', () => {
  const uso = { session_pct: 62, resets_at: 12000, week_pct: 41, collected_at: 900 };
  const o = montar({ agentes: [agente({ uso }), hermes()], agora: 1000 });
  assert.deepEqual(o.agents[0].usage, uso);
  assert.equal(o.agents[1].usage, undefined, 'o Hermes nao tem janela de uso');
});

test('o usage acompanha o agente, nao a posicao na lista', () => {
  // O protocolo nao sabe que "o do uso e o Claude": quem carrega o campo e o
  // agente. Inverter a ordem nao pode mudar de quem e a barra.
  const uso = { session_pct: 7, resets_at: 2, week_pct: 3, collected_at: 4 };
  const o = montar({ agentes: [hermes(), agente({ uso })], agora: 1000 });
  assert.equal(o.agents[0].usage, undefined);
  assert.deepEqual(o.agents[1].usage, uso);
});

test('sem uso, o campo some em vez de vir zerado', () => {
  // Campo ausente e legitimo e o firmware desenha "uso indisponivel";
  // zeros pintariam uma barra vazia convincente.
  const o = montar({ agentes: [agente()], agora: 1000 });
  assert.equal(o.agents[0].usage, undefined);
});

test('collected_at e preservado e diferente de t', () => {
  const uso = { session_pct: 1, resets_at: 2, week_pct: 3, collected_at: 500 };
  const o = montar({ agentes: [agente({ uso })], agora: 1000 });
  assert.equal(o.agents[0].usage.collected_at, 500);
  assert.equal(o.t, 1000);
});

test('o objeto sobrevive a JSON.stringify/parse sem perder campo', () => {
  const o = montar({
    agentes: [agente({ estado: 'TRABALHANDO', tool: 'Bash', project: 'Esp32', sessions: 2 })],
    agora: 1000,
  });
  const v = JSON.parse(JSON.stringify(o));
  assert.equal(v.agents[0].tool, 'Bash');
  assert.equal(v.agents[0].sessions, 2);
});

test('estado desconhecido cai em DISCONNECTED, nao em undefined', () => {
  // `undefined` viraria JSON sem o campo `state`, e o firmware leria lixo. O
  // fallback e o que garante que o fio sempre carrega um dos cinco nomes.
  for (const ruim of ['TYPO', '', null, undefined]) {
    const o = montar({ agentes: [agente({ estado: ruim })], agora: 1 });
    assert.equal(o.agents[0].state, 'DISCONNECTED', JSON.stringify(ruim));
    assert.ok('state' in JSON.parse(JSON.stringify(o)).agents[0]);
  }
});
