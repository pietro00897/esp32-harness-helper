'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { carregar } = require('../src/env.js');

function arquivoTemp(conteudo) {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-env-'));
  const f = path.join(d, '.env');
  fs.writeFileSync(f, conteudo);
  return f;
}

test('carrega CHAVE=valor em process.env', () => {
  const f = arquivoTemp('HB_TESTE_A=ola\n');
  delete process.env.HB_TESTE_A;
  carregar(f);
  assert.equal(process.env.HB_TESTE_A, 'ola');
});

test('ignora comentario e linha em branco', () => {
  const f = arquivoTemp('# comentario\n\nHB_TESTE_B=x\n');
  delete process.env.HB_TESTE_B;
  carregar(f);
  assert.equal(process.env.HB_TESTE_B, 'x');
});

test('tira aspas simples ou duplas em volta do valor', () => {
  const f = arquivoTemp('HB_TESTE_C="com espaco"\nHB_TESTE_D=\'outro\'\n');
  delete process.env.HB_TESTE_C; delete process.env.HB_TESTE_D;
  carregar(f);
  assert.equal(process.env.HB_TESTE_C, 'com espaco');
  assert.equal(process.env.HB_TESTE_D, 'outro');
});

test('nao sobrescreve uma variavel de ambiente ja definida', () => {
  // Uma variavel de ambiente de verdade e mais explicita que o arquivo, e
  // vence -- e o que permite `HB_X=y npm start` sobrepor o .env sem editar.
  process.env.HB_TESTE_E = 'do-ambiente';
  const f = arquivoTemp('HB_TESTE_E=do-arquivo\n');
  carregar(f);
  assert.equal(process.env.HB_TESTE_E, 'do-ambiente');
  delete process.env.HB_TESTE_E;
});

test('arquivo inexistente nao lanca', () => {
  assert.doesNotThrow(() => carregar(path.join(os.tmpdir(), 'nao-existe-de-verdade.env')));
});

test('linha sem sinal de igual e ignorada, nao quebra o resto', () => {
  const f = arquivoTemp('isso nao e uma atribuicao\nHB_TESTE_F=ok\n');
  delete process.env.HB_TESTE_F;
  carregar(f);
  assert.equal(process.env.HB_TESTE_F, 'ok');
});
