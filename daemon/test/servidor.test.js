'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { criar } = require('../src/servidor.js');

// Sobe na porta 0 (o SO escolhe uma livre) para os testes nao brigarem entre si
// nem com um daemon de verdade rodando na 8787.
function comServidor(fn) {
  return new Promise((resolve, reject) => {
    const recebidos = [];
    const s = criar({
      aoEvento: (e) => recebidos.push(e),
      estadoAtual: () => ({ t: 1, agents: {} }),
    });
    const http = s.escutar(0);
    http.on('listening', async () => {
      const porta = http.address().port;
      try { await fn({ porta, recebidos, s }); resolve(); }
      catch (e) { reject(e); }
      finally { s.fechar(); }
    });
  });
}

const postar = (porta, corpo) =>
  fetch(`http://127.0.0.1:${porta}/event`, { method: 'POST', body: corpo });

test('POST /event entrega o objeto parseado a aoEvento', () =>
  comServidor(async ({ porta, recebidos }) => {
    const r = await postar(porta, JSON.stringify({ hook_event_name: 'Stop', session_id: 'x' }));
    assert.equal(r.status, 200);
    await new Promise((f) => setTimeout(f, 30));
    assert.equal(recebidos.length, 1);
    assert.equal(recebidos[0].hook_event_name, 'Stop');
  }));

test('JSON malformado ainda responde 200 e nao chama aoEvento', () =>
  comServidor(async ({ porta, recebidos }) => {
    // O hook roda dentro do fluxo do usuario e bloqueia o Claude enquanto espera:
    // devolver erro aqui transformaria um bug nosso num Claude travado.
    const r = await postar(porta, '{{{ nao e json');
    assert.equal(r.status, 200);
    await new Promise((f) => setTimeout(f, 30));
    assert.equal(recebidos.length, 0);
  }));

test('aoEvento que lanca nao derruba o servidor', () =>
  new Promise((resolve, reject) => {
    const s = criar({
      aoEvento: () => { throw new Error('erro de proposito'); },
      estadoAtual: () => ({ t: 1, agents: {} }),
    });
    const http = s.escutar(0);
    http.on('listening', async () => {
      try {
        const porta = http.address().port;
        assert.equal((await postar(porta, '{"hook_event_name":"Stop"}')).status, 200);
        await new Promise((f) => setTimeout(f, 30));
        assert.equal((await postar(porta, '{"hook_event_name":"Stop"}')).status, 200);
        resolve();
      } catch (e) { reject(e); } finally { s.fechar(); }
    });
  }));

test('corpo grande demais e descartado, e ainda responde 200', () =>
  comServidor(async ({ porta, recebidos }) => {
    const r = await postar(porta, 'x'.repeat(100 * 1024));
    assert.equal(r.status, 200);
    await new Promise((f) => setTimeout(f, 30));
    assert.equal(recebidos.length, 0);
  }));

test('rota ou metodo errado devolve 404', () =>
  comServidor(async ({ porta }) => {
    assert.equal((await fetch(`http://127.0.0.1:${porta}/`)).status, 404);
    assert.equal((await fetch(`http://127.0.0.1:${porta}/event`)).status, 404);
  }));
