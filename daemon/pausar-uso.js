// daemon/pausar-uso.js
// O botao de pausa: `npm run pausar-uso`. Cria o arquivo que src/pausa.js
// confere a cada tentativa de coleta -- funciona com o daemon ja rodando, sem
// reiniciar nada.
'use strict';
const { pausar } = require('./src/pausa.js');
pausar();
console.log('coleta de uso pausada. "npm run retomar-uso" para religar.');
