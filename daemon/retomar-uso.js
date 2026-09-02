// daemon/retomar-uso.js
// Desfaz o pausar-uso.js: apaga o arquivo de pausa. O daemon ja rodando volta
// a coletar a partir da proxima tentativa (a cada 5 min), sem reiniciar nada.
'use strict';
const { retomar } = require('./src/pausa.js');
retomar();
console.log('coleta de uso retomada.');
