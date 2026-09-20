'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { DatabaseSync } = require('node:sqlite');
const {
  sessoesDoBanco, estadoDaConversa, epochDeTexto, projetoDeUris, JANELA_ATIVA,
} = require('../src/antigravity.js');

function banco() {
  const db = new DatabaseSync(':memory:');
  db.exec(`
    CREATE TABLE conversation_summaries (
      conversation_id TEXT PRIMARY KEY, status TEXT, not_fully_idle INTEGER,
      killed INTEGER, step_count INTEGER, last_modified_time TEXT,
      workspace_uris TEXT, agent_name TEXT
    );
  `);
  return db;
}

// 2026-09-19 05:24:18 UTC
const QUANDO = '2026-09-19 05:24:18.1915752+00:00';
const EPOCH = Math.floor(Date.parse('2026-09-19T05:24:18.191Z') / 1000);

function conversa(db, over) {
  const c = Object.assign({
    conversation_id: 'c1', status: 'CASCADE_RUN_STATUS_IDLE', not_fully_idle: 0,
    killed: 0, step_count: 10, last_modified_time: QUANDO,
    workspace_uris: '["file:///C:/Users/pedro/proj/TutorIA"]', agent_name: 'self',
  }, over);
  db.prepare(`INSERT INTO conversation_summaries VALUES (?,?,?,?,?,?,?,?)`).run(
    c.conversation_id, c.status, c.not_fully_idle, c.killed, c.step_count,
    c.last_modified_time, c.workspace_uris, c.agent_name);
  return c;
}

test('epochDeTexto le o formato de 7 digitos de fracao do Antigravity', () => {
  assert.equal(epochDeTexto(QUANDO), EPOCH);
});

test('epochDeTexto devolve 0 em texto ilegivel, nunca NaN', () => {
  // NaN contamina toda a aritmetica de tempo depois e vira uma sessao que
  // nunca expira (qualquer comparacao com NaN e falsa).
  for (const ruim of ['', 'ontem', null, undefined, 42]) {
    assert.equal(epochDeTexto(ruim), 0, JSON.stringify(ruim));
  }
});

test('projetoDeUris devolve o nome da pasta', () => {
  assert.equal(projetoDeUris('["file:///C:/Users/pedro/proj/TutorIA"]'), 'TutorIA');
});

test('projetoDeUris aguenta JSON quebrado, lista vazia e nulo', () => {
  for (const ruim of ['', '[]', 'nao e json', null, '{}']) {
    assert.equal(projetoDeUris(ruim), '', JSON.stringify(ruim));
  }
});

test('projetoDeUris decodifica escapes de URI', () => {
  assert.equal(projetoDeUris('["file:///C:/Users/pedro/Meu%20Projeto"]'), 'Meu Projeto');
});

test('status RUNNING e TRABALHANDO', () => {
  assert.equal(estadoDaConversa({ status: 'CASCADE_RUN_STATUS_RUNNING', not_fully_idle: 0 }),
               'TRABALHANDO');
});

test('not_fully_idle manda mesmo com status desconhecido', () => {
  // O enum do app tem valores que nao observamos. A flag do proprio app cobre
  // o que o mapeamento de nomes nao cobre.
  assert.equal(estadoDaConversa({ status: 'CASCADE_RUN_STATUS_SEI_LA', not_fully_idle: 1 }),
               'TRABALHANDO');
});

test('IDLE vira TERMINOU, e o decaimento em estado.js leva a LIVRE', () => {
  assert.equal(estadoDaConversa({ status: 'CASCADE_RUN_STATUS_IDLE', not_fully_idle: 0 }),
               'TERMINOU');
});

test('o Antigravity nunca produz PRECISA_DE_VOCE', () => {
  // Nenhum status de "esperando o usuario" foi observado; inventar o nome de
  // um acenderia a borda ambar por engano.
  for (const s of ['CASCADE_RUN_STATUS_IDLE', 'CASCADE_RUN_STATUS_RUNNING', 'QUALQUER']) {
    for (const idle of [0, 1]) {
      assert.notEqual(estadoDaConversa({ status: s, not_fully_idle: idle }), 'PRECISA_DE_VOCE');
    }
  }
});

test('conversa rodando aparece como TRABALHANDO com projeto e sub-agente', () => {
  const db = banco();
  conversa(db, { status: 'CASCADE_RUN_STATUS_RUNNING', agent_name: 'qa_specialist' });
  const s = sessoesDoBanco(db, EPOCH + 10);
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'TRABALHANDO');
  assert.equal(s[0].project, 'TutorIA');
  assert.equal(s[0].tool, 'qa_specialist');
  assert.equal(s[0].desde, EPOCH);
});

test('agent_name "self" nao vira ferramenta', () => {
  // "self" e o agente principal, nao o nome de uma ferramenta -- escrever
  // "self" na tela nao diz nada a ninguem.
  const db = banco();
  conversa(db, { agent_name: 'self' });
  assert.equal(sessoesDoBanco(db, EPOCH + 10)[0].tool, '');
});

test('conversa matada nao entra', () => {
  const db = banco();
  conversa(db, { killed: 1, status: 'CASCADE_RUN_STATUS_RUNNING' });
  assert.equal(sessoesDoBanco(db, EPOCH + 10).length, 0);
});

test('conversa velha demais nao entra', () => {
  const db = banco();
  conversa(db, {});
  assert.equal(sessoesDoBanco(db, EPOCH + JANELA_ATIVA + 1).length, 0);
});

test('conversa no limite da janela ainda entra', () => {
  const db = banco();
  conversa(db, {});
  assert.equal(sessoesDoBanco(db, EPOCH + JANELA_ATIVA).length, 1);
});

test('timestamp ilegivel descarta a conversa parada em vez de data-la de 1970', () => {
  const db = banco();
  conversa(db, { last_modified_time: 'quinta passada' });
  assert.equal(sessoesDoBanco(db, EPOCH).length, 0);
});

test('o DateTime zero do .NET nao vira epoch negativo', () => {
  // Observado no banco real: conversa recem-criada nasce com
  // "0001-01-01 00:00:00+00:00", que o Date.parse aceita e devolve como epoch
  // negativo gigante. Aceitar isso viraria um cronometro de meio milhao de
  // horas na tela -- a mesma classe de bug do `since` fracionario do Hermes.
  assert.equal(epochDeTexto('0001-01-01 00:00:00+00:00'), 0);
});

test('conversa recem-criada e rodando aparece, com o relogio comecando agora', () => {
  // Medido: ela fica ate ~45s com a data zero e status RUNNING. Descartar
  // seria esconder justamente o agente que acabou de comecar a trabalhar.
  const db = banco();
  conversa(db, { status: 'CASCADE_RUN_STATUS_RUNNING', not_fully_idle: 1,
                 step_count: 0, last_modified_time: '0001-01-01 00:00:00+00:00' });
  const s = sessoesDoBanco(db, EPOCH + 10);
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'TRABALHANDO');
  assert.equal(s[0].desde, EPOCH + 10, 'o relogio comeca agora, nao no ano 1');
});

test('conversa sem hora e parada nao entra: nao da para situar no tempo', () => {
  const db = banco();
  conversa(db, { status: 'CASCADE_RUN_STATUS_IDLE', not_fully_idle: 0,
                 last_modified_time: '0001-01-01 00:00:00+00:00' });
  assert.equal(sessoesDoBanco(db, EPOCH + 10).length, 0);
});

test('status oscilando nao pisca o cartao enquanto a tarefa nao acaba', () => {
  // Medido: durante UMA tarefa o status vai RUNNING->IDLE->RUNNING varias
  // vezes por minuto, mas not_fully_idle fica 1 o tempo todo.
  assert.equal(estadoDaConversa({ status: 'CASCADE_RUN_STATUS_IDLE', not_fully_idle: 1 }),
               'TRABALHANDO');
});

test('varios agentes rodando em paralelo viram varias sessoes', () => {
  // O Antigravity roda sub-agentes simultaneos; a agregacao em estado.js e
  // quem escolhe a mais urgente.
  const db = banco();
  conversa(db, { conversation_id: 'a', status: 'CASCADE_RUN_STATUS_RUNNING' });
  conversa(db, { conversation_id: 'b', status: 'CASCADE_RUN_STATUS_RUNNING' });
  const s = sessoesDoBanco(db, EPOCH + 10);
  assert.equal(s.length, 2);
  assert.ok(s.every((x) => x.estado === 'TRABALHANDO'));
});

test('com algo rodando, conversas ja encerradas nao contam como sessao', () => {
  // Senao o cartao diria "14 sessoes" com 13 sendo tarefas de ontem: um
  // numero que parece atividade e nao e.
  const db = banco();
  conversa(db, { conversation_id: 'viva', status: 'CASCADE_RUN_STATUS_RUNNING' });
  for (let i = 0; i < 12; i++) {
    conversa(db, { conversation_id: 'velha' + i, status: 'CASCADE_RUN_STATUS_IDLE' });
  }
  const s = sessoesDoBanco(db, EPOCH + 10);
  assert.equal(s.length, 1);
  assert.equal(s[0].id, 'viva');
});

test('sem nada rodando, sobra so a conversa mais recente', () => {
  // Uma sessao, e nao zero: zero viraria SEM CONEXAO ("nao sei de nada"), e
  // nos sabemos -- ele rodou ha pouco e esta parado.
  const db = banco();
  conversa(db, { conversation_id: 'antiga', last_modified_time: '2026-09-19 01:00:00.0000000+00:00' });
  conversa(db, { conversation_id: 'ultima', last_modified_time: QUANDO });
  const s = sessoesDoBanco(db, EPOCH + 10);
  assert.equal(s.length, 1);
  assert.equal(s[0].id, 'ultima');
  assert.equal(s[0].estado, 'TERMINOU');
});

test('worktree do Antigravity mostra o projeto, nao o nome generico', () => {
  // Medido no banco real: todas as conversas caiam em "new_worktree".
  assert.equal(
    projetoDeUris('["file:///C:/Users/pedro/.gemini/antigravity/worktrees/TutorIA/new_worktree"]'),
    'TutorIA');
});

test('campos sem fonte saem nos sentinelas de "sem dado"', () => {
  // O resumo nao tem modelo, tokens nem contexto. 0 em tokens e -1 em
  // contexto sao o que o firmware ja entende como "esconda a linha".
  const db = banco();
  conversa(db, {});
  const s = sessoesDoBanco(db, EPOCH + 10)[0];
  assert.equal(s.model, '');
  assert.equal(s.tokens, 0);
  assert.equal(s.contextPct, -1);
});
