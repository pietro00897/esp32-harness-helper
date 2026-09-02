'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { montar } = require('../src/protocolo.js');

const agente = (over) => Object.assign({
  estado: 'LIVRE', desde: 900, tool: '', project: '', model: '',
  contextPct: -1, message: '', sessions: 0,
}, over);

test('monta o objeto com t e os dois agentes', () => {
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 1000 });
  assert.equal(o.t, 1000);
  assert.ok(o.agents.claude);
  assert.ok(o.agents.hermes);
});

test('t nunca e zero', () => {
  // O firmware usa 0 como sentinela de "ainda nao recebi nada" e mostraria um
  // SEM CONEXAO permanente e convincente enquanto tudo funciona.
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 0 });
  assert.ok(o.t > 0);
});

test('traduz os nomes internos para os do fio', () => {
  const o = montar({
    claude: agente({ estado: 'PRECISA_DE_VOCE', contextPct: 34, message: 'oi' }),
    hermes: agente({ estado: 'TRABALHANDO' }), uso: null, agora: 1000,
  });
  assert.equal(o.agents.claude.state, 'NEEDS_YOU');
  assert.equal(o.agents.claude.context_pct, 34);
  assert.equal(o.agents.claude.message, 'oi');
  assert.equal(o.agents.hermes.state, 'WORKING');
});

test('traduz todos os cinco estados', () => {
  const pares = [
    ['TRABALHANDO', 'WORKING'], ['PRECISA_DE_VOCE', 'NEEDS_YOU'],
    ['TERMINOU', 'DONE'], ['LIVRE', 'IDLE'], ['DESCONECTADO', 'DISCONNECTED'],
  ];
  for (const [interno, fio] of pares) {
    const o = montar({ claude: agente({ estado: interno }), hermes: agente(), uso: null, agora: 1 });
    assert.equal(o.agents.claude.state, fio, interno);
  }
});

test('usage aparece so no Claude, e so quando ha dado', () => {
  const uso = { session_pct: 62, resets_at: 12000, week_pct: 41, collected_at: 900 };
  const o = montar({ claude: agente(), hermes: agente(), uso, agora: 1000 });
  assert.deepEqual(o.agents.claude.usage, uso);
  assert.equal(o.agents.hermes.usage, undefined, 'o Hermes nao tem janela de uso');
});

test('sem uso, o campo some em vez de vir zerado', () => {
  // Campo ausente e legitimo e o firmware desenha "uso indisponivel";
  // zeros pintariam uma barra vazia convincente.
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 1000 });
  assert.equal(o.agents.claude.usage, undefined);
});

test('collected_at e preservado e diferente de t', () => {
  const uso = { session_pct: 1, resets_at: 2, week_pct: 3, collected_at: 500 };
  const o = montar({ claude: agente(), hermes: agente(), uso, agora: 1000 });
  assert.equal(o.agents.claude.usage.collected_at, 500);
  assert.equal(o.t, 1000);
});

test('o objeto sobrevive a JSON.stringify/parse sem perder campo', () => {
  const o = montar({
    claude: agente({ estado: 'TRABALHANDO', tool: 'Bash', project: 'Esp32', sessions: 2 }),
    hermes: agente(), uso: null, agora: 1000,
  });
  const v = JSON.parse(JSON.stringify(o));
  assert.equal(v.agents.claude.tool, 'Bash');
  assert.equal(v.agents.claude.sessions, 2);
});

test('estado desconhecido cai em DISCONNECTED, nao em undefined', () => {
  // `undefined` viraria JSON sem o campo `state`, e o firmware leria lixo. O
  // fallback e o que garante que o fio sempre carrega um dos cinco nomes.
  for (const ruim of ['TYPO', '', null, undefined]) {
    const o = montar({ claude: agente({ estado: ruim }), hermes: agente(), uso: null, agora: 1 });
    assert.equal(o.agents.claude.state, 'DISCONNECTED', JSON.stringify(ruim));
    assert.ok('state' in JSON.parse(JSON.stringify(o)).agents.claude);
  }
});
