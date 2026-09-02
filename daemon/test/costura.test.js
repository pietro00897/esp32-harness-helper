'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { Claude } = require('../src/claude.js');
const { agregar } = require('../src/estado.js');
const { montar } = require('../src/protocolo.js');

// Costura: evento cru de hook ate o objeto do fio. Os testes por modulo montam
// objetos a mao, entao uma renomeacao de campo entre `agregar` e `montar` passa
// em todos eles -- e o erro e silencioso, porque o firmware so desenha o default.
test('do hook cru ao objeto do fio, sem perder campo', () => {
  const c = new Claude();
  c.aplicar({ hook_event_name: 'SessionStart', session_id: 's1',
              cwd: 'C:\\proj\\Esp32', model: 'Opus 5' }, 1000);
  c.aplicar({ hook_event_name: 'PreToolUse', session_id: 's1',
              cwd: 'C:\\proj\\Esp32', tool_name: 'Bash' }, 1010);

  const uso = { session_pct: 62, resets_at: 1755000000, week_pct: 41, collected_at: 1005 };
  const o = montar({
    claude: agregar(c.sessoes(1010), 1010),
    hermes: agregar([], 1010, 900),
    uso, agora: 1010,
  });
  const v = JSON.parse(JSON.stringify(o));

  assert.equal(v.t, 1010);
  assert.equal(v.agents.claude.state, 'WORKING');
  assert.equal(v.agents.claude.tool, 'Bash');
  assert.equal(v.agents.claude.project, 'Esp32');
  assert.equal(v.agents.claude.model, 'Opus 5');
  assert.equal(v.agents.claude.since, 1010);
  assert.equal(v.agents.claude.sessions, 1);
  assert.equal(v.agents.claude.usage.session_pct, 62);
  assert.equal(v.agents.claude.usage.collected_at, 1005);
  assert.equal(v.agents.hermes.state, 'DISCONNECTED');
  assert.equal(v.agents.hermes.since, 900);
  assert.equal(v.agents.hermes.usage, undefined);
});

test('os nomes de campo do fio sao exatamente os que o firmware parseia', () => {
  // Contra firmware/libraries/helpbuddy_core/protocol.h. Um nome a mais aqui e
  // ruido; um a menos e um campo que o firmware desenha como default, calado.
  const o = montar({
    claude: agregar([], 1, 1), hermes: agregar([], 1, 1),
    uso: { session_pct: 1, resets_at: 2e9, week_pct: 3, collected_at: 4 }, agora: 1,
  });
  assert.deepEqual(Object.keys(o).sort(), ['agents', 't']);
  assert.deepEqual(Object.keys(o.agents).sort(), ['claude', 'hermes']);
  assert.deepEqual(Object.keys(o.agents.claude).sort(),
    ['context_pct', 'message', 'model', 'project', 'sessions', 'since', 'state', 'tokens', 'tool', 'usage']);
  assert.deepEqual(Object.keys(o.agents.claude.usage).sort(),
    ['collected_at', 'resets_at', 'session_pct', 'week_pct']);
});
