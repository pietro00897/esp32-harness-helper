'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { bloqueado, chaveDoDia, devePreAtivar } = require('../src/janela4h.js');

function em(h, m) {
  const d = new Date(2026, 8, 2, h, m, 0);
  return d;
}

test('bloqueado e falso antes das 00:30', () => {
  assert.equal(bloqueado(em(0, 29)), false);
});

test('bloqueado e verdadeiro exatamente as 00:30', () => {
  assert.equal(bloqueado(em(0, 30)), true);
});

test('bloqueado e verdadeiro no meio da madrugada', () => {
  assert.equal(bloqueado(em(2, 0)), true);
});

test('bloqueado e falso exatamente as 04:00 (fim exclusive)', () => {
  assert.equal(bloqueado(em(4, 0)), false);
});

test('bloqueado e falso durante o dia', () => {
  assert.equal(bloqueado(em(14, 30)), false);
});

test('bloqueado e falso logo depois da meia-noite (antes de 00:30)', () => {
  assert.equal(bloqueado(em(0, 0)), false);
});

test('chaveDoDia distingue dias diferentes e nao muda dentro do mesmo dia', () => {
  const chaveManha = chaveDoDia(em(4, 0));
  const chaveNoite = chaveDoDia(em(23, 59));
  assert.equal(chaveManha, chaveNoite);
  const outroDia = chaveDoDia(new Date(2026, 8, 3, 4, 0, 0));
  assert.notEqual(chaveManha, outroDia);
});

test('devePreAtivar e falso antes das 04:00', () => {
  assert.equal(devePreAtivar(em(3, 59), null), false);
});

test('devePreAtivar e verdadeiro as 04:00 se ainda nao ativou hoje', () => {
  assert.equal(devePreAtivar(em(4, 0), null), true);
});

test('devePreAtivar e falso se o dia de hoje ja ativou', () => {
  assert.equal(devePreAtivar(em(4, 5), chaveDoDia(em(4, 0))), false);
});

test('devePreAtivar volta a ser verdadeiro no dia seguinte', () => {
  const chaveOntem = chaveDoDia(em(4, 0));
  const amanha = new Date(2026, 8, 3, 4, 0, 0);
  assert.equal(devePreAtivar(amanha, chaveOntem), true);
});
