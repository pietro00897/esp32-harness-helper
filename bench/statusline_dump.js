// BANCADA / DESCARTAVEL - spike 3.
// Confirma se o Claude Code entrega rate_limits (barra de 5h) no statusLine.
// Grava o JSON cru num arquivo e imprime o veredito na propria statusline.
const fs = require('fs');
const OUT = 'C:\\Users\\pedro\\Esp32\\bench\\statusline_capture.json';

let buf = '';
process.stdin.on('data', (c) => (buf += c));
process.stdin.on('end', () => {
  try { fs.writeFileSync(OUT, buf); } catch (e) {}

  let linha;
  try {
    const j = JSON.parse(buf);
    const modelo = (j.model && j.model.display_name) || '?';
    const rl = j.rate_limits;
    if (rl && rl.session && rl.session.used_percentage != null) {
      linha = `[spike] ${modelo} | 5h ${rl.session.used_percentage}% | RATE_LIMITS OK`;
    } else if (rl) {
      linha = `[spike] ${modelo} | rate_limits presente mas sem session.used_percentage`;
    } else {
      linha = `[spike] ${modelo} | SEM rate_limits no payload`;
    }
  } catch (e) {
    linha = '[spike] json invalido: ' + e.message;
  }
  process.stdout.write(linha);
});
