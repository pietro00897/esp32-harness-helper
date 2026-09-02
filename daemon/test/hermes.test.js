'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { DatabaseSync } = require('node:sqlite');
const { sessoesDoBanco, JANELA_ATIVA } = require('../src/hermes.js');

function banco() {
  const db = new DatabaseSync(':memory:');
  db.exec(`
    CREATE TABLE sessions (
      id TEXT PRIMARY KEY, model TEXT, cwd TEXT, title TEXT,
      ended_at INTEGER, last_activity_at INTEGER,
      input_tokens INTEGER, output_tokens INTEGER
    );
    CREATE TABLE messages (
      id INTEGER PRIMARY KEY, session_id TEXT, role TEXT,
      finish_reason TEXT, tool_name TEXT, timestamp INTEGER
    );
  `);
  return db;
}

function sessao(db, over) {
  const s = Object.assign({
    id: 'h1', model: 'Hermes 4 70B', cwd: 'C:\\proj\\Esp32', title: 't',
    ended_at: null, last_activity_at: 1000,
    input_tokens: 800, output_tokens: 200,
  }, over);
  db.prepare(`INSERT INTO sessions VALUES (?,?,?,?,?,?,?,?)`).run(
    s.id, s.model, s.cwd, s.title, s.ended_at, s.last_activity_at,
    s.input_tokens, s.output_tokens);
  return s;
}

function msg(db, over) {
  const m = Object.assign({
    id: null, session_id: 'h1', role: 'assistant',
    finish_reason: 'stop', tool_name: null, timestamp: 1000,
  }, over);
  db.prepare(`INSERT INTO messages (session_id, role, finish_reason, tool_name, timestamp)
              VALUES (?,?,?,?,?)`)
    .run(m.session_id, m.role, m.finish_reason, m.tool_name, m.timestamp);
}

test('sessao com finish_reason=stop e TERMINOU', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'stop' });
  const s = sessoesDoBanco(db, 1000);
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'TERMINOU');
  assert.equal(s[0].model, 'Hermes 4 70B');
  assert.equal(s[0].project, 'Esp32');
});

test('sessao com tool_name na ultima mensagem e TRABALHANDO', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'tool_calls', tool_name: 'shell', timestamp: 1010 });
  const s = sessoesDoBanco(db, 1010);
  assert.equal(s[0].estado, 'TRABALHANDO');
  assert.equal(s[0].tool, 'shell');
});

test('a ultima mensagem manda, nao a primeira', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'tool_calls', tool_name: 'shell', timestamp: 1000 });
  msg(db, { finish_reason: 'stop', timestamp: 1010 });
  assert.equal(sessoesDoBanco(db, 1010)[0].estado, 'TERMINOU');
});

test('mensagem do usuario sem resposta ainda e TRABALHANDO', () => {
  const db = banco();
  sessao(db);
  msg(db, { role: 'user', finish_reason: null, timestamp: 1010 });
  assert.equal(sessoesDoBanco(db, 1010)[0].estado, 'TRABALHANDO');
});

test('sessao com ended_at nao entra', () => {
  const db = banco();
  sessao(db, { ended_at: 1005 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1010).length, 0);
});

test('sessao sem ended_at mas parada ha muito tempo nao entra', () => {
  // Ha sessoes antigas que morreram sem fechar: so `ended_at IS NULL` nao basta.
  const db = banco();
  sessao(db, { last_activity_at: 1000 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000 + JANELA_ATIVA + 1).length, 0);
});

test('contexto e sempre -1: este schema do Hermes nao expoe tokens por sessao', () => {
  // -1 e o que o firmware espera para esconder a barra; 0 pintaria "0%".
  const db = banco();
  sessao(db);
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000)[0].contextPct, -1);
});

test('tokens soma input e output da sessao', () => {
  const db = banco();
  sessao(db, { input_tokens: 900000, output_tokens: 7981 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000)[0].tokens, 907981);
});

test('tokens vira 0 quando os contadores sao nulos, nao NaN', () => {
  const db = banco();
  sessao(db, { input_tokens: null, output_tokens: null });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000)[0].tokens, 0);
});

test('sessao sem mensagem nenhuma e LIVRE', () => {
  const db = banco();
  sessao(db);
  assert.equal(sessoesDoBanco(db, 1000)[0].estado, 'LIVRE');
});

test('o Hermes nunca produz PRECISA_DE_VOCE', () => {
  // Ele nao expoe "esperando aprovacao"; a borda ambar nunca pulsa por ele.
  const db = banco();
  sessao(db, { id: 'a' }); msg(db, { session_id: 'a', finish_reason: 'stop' });
  sessao(db, { id: 'b' }); msg(db, { session_id: 'b', finish_reason: 'tool_calls', tool_name: 'x' });
  for (const s of sessoesDoBanco(db, 1000)) {
    assert.notEqual(s.estado, 'PRECISA_DE_VOCE');
  }
});
