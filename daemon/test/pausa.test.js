'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const { ARQUIVO, estaPausado, pausar, retomar } = require('../src/pausa.js');

// Limpa antes e depois: o estado do botao e um arquivo real no disco, e um
// teste anterior que tenha deixado o flag ligado nao pode vazar para os
// outros.
test.beforeEach(() => retomar());
test.after(() => retomar());

test('comeca destravado', () => {
  assert.equal(estaPausado(), false);
});

test('pausar cria o arquivo e liga o flag', () => {
  pausar();
  assert.equal(estaPausado(), true);
  assert.ok(fs.existsSync(ARQUIVO));
});

test('retomar apaga o arquivo e desliga o flag', () => {
  pausar();
  retomar();
  assert.equal(estaPausado(), false);
  assert.ok(!fs.existsSync(ARQUIVO));
});

test('retomar sem estar pausado nao lanca', () => {
  assert.doesNotThrow(() => retomar());
});

test('pausar duas vezes seguidas nao lanca', () => {
  assert.doesNotThrow(() => { pausar(); pausar(); });
  assert.equal(estaPausado(), true);
});
