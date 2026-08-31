'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { Claude, DESPEJO } = require('../src/claude.js');

function ev(nome, over) {
  return Object.assign({
    hook_event_name: nome, session_id: 's1',
    cwd: 'C:\\Users\\pedro\\Esp32',
  }, over);
}

test('SessionStart abre uma sessao LIVRE', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  const s = c.sessoes();
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'LIVRE');
  assert.equal(s[0].project, 'Esp32');
});

test('UserPromptSubmit poe a sessao em TRABALHANDO', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  c.aplicar(ev('UserPromptSubmit'), 1010);
  assert.equal(c.sessoes()[0].estado, 'TRABALHANDO');
  assert.equal(c.sessoes()[0].desde, 1010);
});

test('PreToolUse guarda a ferramenta', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  assert.equal(c.sessoes()[0].estado, 'TRABALHANDO');
  assert.equal(c.sessoes()[0].tool, 'Bash');
});

test('Notification poe em PRECISA_DE_VOCE e guarda a mensagem', () => {
  const c = new Claude();
  c.aplicar(ev('Notification', { message: 'Permitir rodar git push?' }), 1000);
  assert.equal(c.sessoes()[0].estado, 'PRECISA_DE_VOCE');
  assert.equal(c.sessoes()[0].message, 'Permitir rodar git push?');
});

test('Stop poe em TERMINOU e limpa a ferramenta', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  c.aplicar(ev('Stop'), 1010);
  assert.equal(c.sessoes()[0].estado, 'TERMINOU');
  assert.equal(c.sessoes()[0].tool, '');
});

test('Stop limpa a mensagem do PRECISA_DE_VOCE anterior', () => {
  // Senao a tela continua mostrando "Permitir rodar git push?" depois de o
  // usuario ja ter respondido.
  const c = new Claude();
  c.aplicar(ev('Notification', { message: 'permitir?' }), 1000);
  c.aplicar(ev('Stop'), 1010);
  assert.equal(c.sessoes()[0].message, '');
});

test('SessionEnd remove a sessao', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  c.aplicar(ev('SessionEnd'), 1010);
  assert.equal(c.sessoes().length, 0);
});

test('um evento de sessao desconhecida cria a sessao', () => {
  // O daemon pode subir depois do Claude. Ignorar o evento deixaria a tela
  // vazia ate o usuario reiniciar a sessao.
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Read' }), 1000);
  assert.equal(c.sessoes().length, 1);
});

test('sessoes diferentes sao independentes', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { session_id: 'a', tool_name: 'Bash' }), 1000);
  c.aplicar(ev('Stop', { session_id: 'b' }), 1000);
  const ids = c.sessoes().map((s) => s.id).sort();
  assert.deepEqual(ids, ['a', 'b']);
});

test('ultimoEvento avanca a cada evento, mesmo sem mudar de estado', () => {
  // E o que impede o timeout de 60s de disparar numa sessao viva que ficou
  // muito tempo na mesma ferramenta.
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  c.aplicar(ev('PostToolUse', { tool_name: 'Bash' }), 1050);
  assert.equal(c.sessoes()[0].ultimoEvento, 1050);
  assert.equal(c.sessoes()[0].desde, 1000, 'desde nao se move dentro do mesmo estado');
});

test('evento sem hook_event_name e ignorado sem quebrar', () => {
  const c = new Claude();
  c.aplicar({ session_id: 's1' }, 1000);
  assert.equal(c.sessoes().length, 0);
});

test('modelo e guardado quando vem', () => {
  const c = new Claude();
  c.aplicar(ev('UserPromptSubmit', { model: 'Opus 5' }), 1000);
  assert.equal(c.sessoes()[0].model, 'Opus 5');
});

test('sessao sem evento ha uma hora e despejada', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  assert.equal(c.sessoes(1000 + DESPEJO - 1).length, 1);
  assert.equal(c.sessoes(1000 + DESPEJO).length, 0);
});

test('sessoes() sem argumento nao despeja nada', () => {
  const c = new Claude();
  c.aplicar(ev('Stop'), 1000);
  assert.equal(c.sessoes().length, 1);
});
