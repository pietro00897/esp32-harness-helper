// daemon/src/env.js
// Le um arquivo estilo .env (CHAVE=valor, um por linha, # e linha em branco
// ignorados) e poe cada chave em process.env, sem sobrescrever o que ja
// estiver la (uma variavel de ambiente de verdade sempre vence o arquivo).
// Escrito a mao para nao adicionar dependencia de runtime -- so o `ws` esta
// autorizado -- e o formato e simples o bastante para nao precisar de uma.
'use strict';
const fs = require('node:fs');

function carregar(caminho) {
  let bruto;
  try {
    bruto = fs.readFileSync(caminho, 'utf8');
  } catch (e) {
    return;   // arquivo opcional: nao existir e o caso comum
  }
  for (const linhaCrua of bruto.split('\n')) {
    const linha = linhaCrua.trim();
    if (!linha || linha.startsWith('#')) continue;
    const i = linha.indexOf('=');
    if (i < 0) continue;
    const chave = linha.slice(0, i).trim();
    let valor = linha.slice(i + 1).trim();
    // Aspas opcionais em volta do valor, para poder conter espacos ou '#'.
    if ((valor.startsWith('"') && valor.endsWith('"')) ||
        (valor.startsWith("'") && valor.endsWith("'"))) {
      valor = valor.slice(1, -1);
    }
    if (!(chave in process.env)) process.env[chave] = valor;
  }
}

module.exports = { carregar };
