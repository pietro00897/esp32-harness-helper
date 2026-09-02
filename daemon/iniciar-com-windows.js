// daemon/iniciar-com-windows.js
// Poe (ou tira) um atalho invisivel na pasta Inicializar do Windows, que
// sobe o icone de bandeja (bandeja.ps1) -- e com ele, o daemon -- toda vez
// que voce faz login. `node iniciar-com-windows.js --remover` desfaz.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');

const PASTA_STARTUP = process.env.APPDATA
  ? path.join(process.env.APPDATA, 'Microsoft', 'Windows', 'Start Menu', 'Programs', 'Startup')
  : path.join(os.homedir(), 'AppData', 'Roaming', 'Microsoft', 'Windows', 'Start Menu', 'Programs', 'Startup');

const NOME_VBS = 'helpbuddy-bandeja.vbs';
const DESTINO = path.join(PASTA_STARTUP, NOME_VBS);
const BANDEJA_PS1 = path.join(__dirname, 'bandeja.ps1');

function conteudoVbs() {
  // WScript.Shell.Run com o terceiro argumento (estilo de janela) = 0
  // esconde por completo -- e o que evita ate o flash rapido de console que
  // "powershell -WindowStyle Hidden" sozinho ainda deixa escapar. O quarto
  // argumento (False) faz o Run devolver na hora, sem esperar o processo
  // terminar -- ele fica rodando o icone de bandeja indefinidamente.
  const ps1Escapado = BANDEJA_PS1.replace(/"/g, '""');
  return [
    'Set objShell = CreateObject("WScript.Shell")',
    `objShell.Run "powershell.exe -NoProfile -ExecutionPolicy Bypass -File ""${ps1Escapado}""", 0, False`,
  ].join('\r\n');
}

function main() {
  const remover = process.argv.includes('--remover');
  if (remover) {
    try { fs.unlinkSync(DESTINO); console.log('removido:', DESTINO); }
    catch (e) { console.log('ja nao estava instalado'); }
    return;
  }
  fs.mkdirSync(PASTA_STARTUP, { recursive: true });
  fs.writeFileSync(DESTINO, conteudoVbs());
  console.log('instalado:', DESTINO);
  console.log('vai subir sozinho no proximo login. Para subir agora tambem, sem esperar:');
  console.log(`  wscript.exe "${DESTINO}"`);
}

main();
