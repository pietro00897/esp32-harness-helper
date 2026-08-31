// daemon/src/pausa.js
// Botao de pausa da coleta de uso, de verdade: um arquivo-flag que o daemon
// confere a cada tentativa de coleta, em vez de uma variavel de ambiente que
// so surte efeito reiniciando o processo. `npm run pausar-uso` cria o
// arquivo; `npm run retomar-uso` apaga.
'use strict';
const fs = require('node:fs');
const path = require('node:path');

const ARQUIVO = path.join(__dirname, '..', '.pausar-uso');

function estaPausado() {
  return fs.existsSync(ARQUIVO);
}

function pausar() {
  fs.writeFileSync(ARQUIVO, '');
}

function retomar() {
  try { fs.unlinkSync(ARQUIVO); } catch (e) { /* ja nao existia */ }
}

module.exports = { ARQUIVO, estaPausado, pausar, retomar };
