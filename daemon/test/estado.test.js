'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { decair, agregar, DECAIMENTO_TERMINOU, SEM_EVENTOS } = require('../src/estado.js');

function sessao(over) {
  return Object.assign({
    id: 's1', estado: 'LIVRE', desde: 1000, ultimoEvento: 1000,
    tool: '', project: '', model: '', contextPct: -1, message: '',
  }, over);
}

test('TERMINOU decai para LIVRE depois de 90s', () => {
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + DECAIMENTO_TERMINOU - 1).estado, 'TERMINOU');
  assert.equal(decair(s, 1000 + DECAIMENTO_TERMINOU).estado, 'LIVRE');
});

test('o decaimento preserva o `desde` do TERMINOU que o originou', () => {
  // "livre ha 5 min" e a leitura util; reiniciar o cronometro perderia isso.
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1200).desde, 1000);
});

test('TRABALHANDO sem evento por SEM_EVENTOS vira DESCONECTADO', () => {
  const s = sessao({ estado: 'TRABALHANDO', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + SEM_EVENTOS - 1).estado, 'TRABALHANDO');
  assert.equal(decair(s, 1000 + SEM_EVENTOS).estado, 'DESCONECTADO');
});

test('PRECISA_DE_VOCE sem evento por SEM_EVENTOS vira DESCONECTADO', () => {
  const s = sessao({ estado: 'PRECISA_DE_VOCE', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + SEM_EVENTOS).estado, 'DESCONECTADO');
});

test('TERMINOU sem evento NAO vira DESCONECTADO: decai para LIVRE', () => {
  // Depois de um Stop nenhum hook dispara ate o usuario voltar. Se o timeout
  // valesse aqui, toda sessao terminada viraria DESCONECTADO ao fim de SEM_EVENTOS e o LIVRE
  // por decaimento seria inalcancavel.
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 2000).estado, 'LIVRE');
});

test('LIVRE sem evento continua LIVRE', () => {
  // Sessao aberta e parada e o caso normal, nao um sintoma. Quem fecha sessao
  // e o SessionEnd.
  const s = sessao({ estado: 'LIVRE', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 99999).estado, 'LIVRE');
});

test('sem sessao nenhuma o agente e DESCONECTADO com zero sessoes', () => {
  const a = agregar([], 1000);
  assert.equal(a.estado, 'DESCONECTADO');
  assert.equal(a.sessions, 0);
});

test('a agregacao escolhe a sessao de maior prioridade', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Bash' }),
    sessao({ id: 'b', estado: 'PRECISA_DE_VOCE', ultimoEvento: 1000, message: 'permitir?' }),
    sessao({ id: 'c', estado: 'LIVRE', ultimoEvento: 1000 }),
  ], 1000);
  assert.equal(a.estado, 'PRECISA_DE_VOCE');
  assert.equal(a.message, 'permitir?');
  assert.equal(a.sessions, 3);
});

test('o detalhe exibido vem da sessao vencedora, nao de outra', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'LIVRE', ultimoEvento: 1000, tool: 'Read', project: 'outro' }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Bash', project: 'Esp32' }),
  ], 1000);
  assert.equal(a.tool, 'Bash');
  assert.equal(a.project, 'Esp32');
});

test('sessoes desconectadas nao entram na contagem', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 1000 }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 0 }),  // morta ha muito
  ], 1000);
  assert.equal(a.sessions, 1);
  assert.equal(a.estado, 'TRABALHANDO');
});

test('empate de prioridade escolhe a sessao com evento mais recente', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 990, tool: 'Velha' }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Nova' }),
  ], 1000);
  assert.equal(a.tool, 'Nova');
});

test('o `desde` do estado vazio vem de fora, nao do relogio', () => {
  // Se ele andasse sozinho, a chave do deduplicador mudaria a cada segundo e o
  // daemon difundiria em todo evento.
  assert.equal(agregar([], 5000, 1234).desde, 1234);
  assert.equal(agregar([], 9999, 1234).desde, 1234);
});
