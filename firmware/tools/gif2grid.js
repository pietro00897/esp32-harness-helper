// firmware/tools/gif2grid.js
// Converte um GIF oficial do Clawd para a mesma grade de design que
// lottie2grid.js produz.
//
// A decodificacao do GIF e delegada ao ffmpeg (GIF -> PNGs RGBA), e os PNGs
// sao lidos pelo decodificador que ja temos em png2rgb565.js. Escrever um
// decodificador LZW de GIF a mao seria mais codigo nosso para manter, e o
// ffmpeg ja resolve composicao de quadros e metodos de descarte, que sao
// exatamente a parte chata e facil de errar.
//
// A arte oficial vem num canvas de 2750x1850 com 50 px por pixel de arte, e a
// amostragem e feita no CENTRO de cada celula: pegar o canto pegaria a borda
// entre duas celulas, onde o antialiasing do GIF deixa cor intermediaria.
//
// uso: node tools/gif2grid.js <entrada.gif> --ns clawd_waving [--celula 50]
//                              [--ms 80] [--saida arquivo.h] [--tmp dir]
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const { lerPNG } = require('./png2rgb565.js');
const { recortar, emitir } = require('./grid_comum.js');

function argOpt(nome, padrao) {
  const i = process.argv.indexOf('--' + nome);
  return i >= 0 ? process.argv[i + 1] : padrao;
}

const entrada = process.argv[2];
if (!entrada) {
  console.error('uso: node tools/gif2grid.js <entrada.gif> --ns <nome> [--celula 50] [--ms 80]');
  process.exit(2);
}
const CELULA = parseInt(argOpt('celula', '50'), 10);
const ns = argOpt('ns', null);
if (!ns) { console.error('faltou --ns'); process.exit(2); }

const tmp = argOpt('tmp', fs.mkdtempSync(path.join(os.tmpdir(), 'gif2grid-')));
fs.mkdirSync(tmp, { recursive: true });
for (const f of fs.readdirSync(tmp)) fs.unlinkSync(path.join(tmp, f));

execFileSync('ffmpeg', ['-y', '-v', 'error', '-i', entrada,
                        '-pix_fmt', 'rgba', path.join(tmp, 'q%04d.png')]);
const arquivos = fs.readdirSync(tmp).filter((f) => f.endsWith('.png')).sort();
if (!arquivos.length) throw new Error('ffmpeg nao produziu quadro nenhum');

// Paleta compartilhada por todos os quadros: indice 0 = transparente.
const paleta = [null];
const idxDaCor = new Map();
const quadros = [];
let GL = 0, GA = 0;

for (const arq of arquivos) {
  const { W, H, px } = lerPNG(path.join(tmp, arq));
  GL = Math.round(W / CELULA);
  GA = Math.round(H / CELULA);
  const cel = new Uint8Array(GL * GA);
  for (let cy = 0; cy < GA; cy++) {
    for (let cx = 0; cx < GL; cx++) {
      const x = cx * CELULA + (CELULA >> 1);
      const y = cy * CELULA + (CELULA >> 1);
      const i = (y * W + x) * 4;
      // Limiar duro de alfa: a grade nao tem meio-tom, entao meio transparente
      // vira opaco ou some. 128 e o meio, e o contorno da arte oficial e
      // chapado -- so os pixels de borda do antialiasing caem perto do limiar.
      if (px[i + 3] < 128) { cel[cy * GL + cx] = 0; continue; }
      const cor = [px[i], px[i + 1], px[i + 2]];
      const k = cor.join(',');
      if (!idxDaCor.has(k)) { idxDaCor.set(k, paleta.length); paleta.push(cor); }
      cel[cy * GL + cx] = idxDaCor.get(k);
    }
  }
  quadros.push(cel);
}

if (paleta.length > 16) {
  throw new Error(`${paleta.length} cores distintas: a arte oficial e chapada, ` +
                  `entao isso quase sempre quer dizer que --celula esta errado ` +
                  `e a amostragem esta caindo em cima do antialiasing`);
}

const rec = recortar(quadros, GL, GA);
const texto = emitir({
  ns,
  fonte: path.basename(entrada),
  origem: 'gif2grid.js',
  rec,
  paleta,
  nQuadros: quadros.length,
  msPorQuadro: parseInt(argOpt('ms', '80'), 10),
  palco: [GL, GA],
});

const saida = argOpt('saida', null);
if (saida) fs.writeFileSync(saida, texto); else process.stdout.write(texto);
console.error(`${ns}: ${rec.w}x${rec.h} celulas em palco ${GL}x${GA}, ` +
              `origem (${rec.ox},${rec.oy}), ${quadros.length} quadros, ` +
              `${paleta.length} cores, ${(quadros.length * rec.w * rec.h / 1024).toFixed(1)} KB`);
