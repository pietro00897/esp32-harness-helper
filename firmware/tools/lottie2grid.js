// firmware/tools/lottie2grid.js
// Converte uma animacao Lottie oficial do Clawd para a grade de design do
// help buddy: uma celula por pixel de arte, um byte de indice de paleta por
// celula.
//
// POR QUE ESTE FORMATO. Guardavamos cada quadro como RGB565 ja ampliado 4x
// mais uma mascara de 1 bit: 23.800 bytes por quadro. A mesma arte como grade
// de design com paleta custa 700 bytes -- 34 vezes menos -- porque a
// ampliacao passa a ser feita na hora de desenhar, e nao assada dentro do
// arquivo. O recorte pela caixa delimitadora corta ainda mais: metade dos
// nossos quadros era fundo transparente pago a peso de flash.
//
// COMO O LOTTIE DO CLAWD E MONTADO (medido, nao suposto):
//   - 4 camadas, uma por cor chapada: black, orange, dark_orange, color_3
//   - cada camada tem N grupos; cada grupo e um punhado de retangulos
//     alinhados aos eixos (path de 4 pontos, tangentes zeradas) com um unico
//     preenchimento
//   - os paths NAO sao animados, nem as transformacoes. A animacao esta na
//     OPACIDADE DO PREENCHIMENTO de cada grupo, com 43 keyframes de
//     interpolacao `hold` (h:1): cada grupo simplesmente liga e desliga por
//     quadro. Nao ha nada para interpolar, entao nao ha rasterizador de
//     verdade aqui -- so ligar/desligar retangulos e pintar celulas.
//
// uso: node tools/lottie2grid.js <entrada.json> --celula 50 [--ns clawd_laptop]
'use strict';

const fs = require('fs');

function argOpt(nome, padrao) {
  const i = process.argv.indexOf('--' + nome);
  return i >= 0 ? process.argv[i + 1] : padrao;
}

const entrada = process.argv[2];
if (!entrada) {
  console.error('uso: node tools/lottie2grid.js <entrada.json> [--celula 50] [--ns nome]');
  process.exit(2);
}
const CELULA = parseInt(argOpt('celula', '50'), 10);

const j = JSON.parse(fs.readFileSync(entrada, 'utf8'));
const nQuadros = j.op - j.ip;

// --- leitura das formas ------------------------------------------------------

// Um path do Lottie vira um retangulo se tem 4 vertices e todas as tangentes
// sao zero. Qualquer outra coisa aqui seria curva, que esta arte nao tem --
// entao e melhor falhar alto do que aproximar em silencio.
function retangulo(ks, ondeErro) {
  const p = ks.a ? ks.k[0].s[0] : ks.k;
  const v = p.v;
  if (v.length !== 4) throw new Error(`${ondeErro}: path com ${v.length} vertices, esperado 4`);
  for (const t of [...p.i, ...p.o]) {
    if (t[0] !== 0 || t[1] !== 0) throw new Error(`${ondeErro}: path com tangente nao-zero (curva)`);
  }
  const xs = v.map((q) => q[0]), ys = v.map((q) => q[1]);
  return { x0: Math.min(...xs), y0: Math.min(...ys), x1: Math.max(...xs), y1: Math.max(...ys) };
}

// Valor de uma propriedade animada por hold no quadro `f`: o ultimo keyframe
// cujo t <= f. Sem interpolacao, porque todos os keyframes daqui sao h:1.
function valorEm(prop, f) {
  if (!prop.a) return Array.isArray(prop.k) ? prop.k[0] : prop.k;
  let v = prop.k[0].s[0];
  for (const kf of prop.k) {
    if (kf.t > f) break;
    v = kf.s[0];
  }
  return v;
}

const rgb = (c) => c.map((x) => Math.round(x * 255)).slice(0, 3);

// Cada grupo: seus retangulos, sua cor, e a opacidade quadro a quadro.
const grupos = [];
for (const L of j.layers) {
  for (const g of (L.shapes || [])) {
    if (g.ty !== 'gr') continue;
    const fl = g.it.find((x) => x.ty === 'fl');
    if (!fl) continue;
    const rects = g.it.filter((x) => x.ty === 'sh')
                      .map((x, i) => retangulo(x.ks, `${L.nm} grupo/${i}`));
    if (!rects.length) continue;
    grupos.push({ camada: L.nm, rects, cor: rgb(fl.c.k), opac: fl.o });
  }
}
console.error(`${grupos.length} grupos, ${nQuadros} quadros, canvas ${j.w}x${j.h}`);

// --- rasterizacao para a grade ----------------------------------------------

const GL = Math.round(j.w / CELULA), GA = Math.round(j.h / CELULA);

// Paleta: indice 0 e sempre o transparente. A ordem das outras entradas segue
// a ordem em que as camadas aparecem no arquivo, que e a ordem de pintura.
const paleta = [null];
const idxDaCor = new Map();
for (const g of grupos) {
  const k = g.cor.join(',');
  if (!idxDaCor.has(k)) { idxDaCor.set(k, paleta.length); paleta.push(g.cor); }
}

const quadros = [];
for (let f = 0; f < nQuadros; f++) {
  const cel = new Uint8Array(GL * GA);
  for (const g of grupos) {
    if (valorEm(g.opac, f) <= 0) continue;
    const idx = idxDaCor.get(g.cor.join(','));
    for (const r of g.rects) {
      // As coordenadas do Lottie sao cantos em px do canvas; dividir pela
      // celula da o intervalo de celulas COBERTO, meio-aberto nas duas pontas.
      const cx0 = Math.round(r.x0 / CELULA), cx1 = Math.round(r.x1 / CELULA);
      const cy0 = Math.round(r.y0 / CELULA), cy1 = Math.round(r.y1 / CELULA);
      for (let y = cy0; y < cy1; y++) {
        if (y < 0 || y >= GA) continue;
        for (let x = cx0; x < cx1; x++) {
          if (x < 0 || x >= GL) continue;
          cel[y * GL + x] = idx;
        }
      }
    }
  }
  quadros.push(cel);
}

// --- recorte pela caixa delimitadora comum a todos os quadros ---------------

let x0 = GL, y0 = GA, x1 = -1, y1 = -1;
for (const cel of quadros) {
  for (let y = 0; y < GA; y++) {
    for (let x = 0; x < GL; x++) {
      if (!cel[y * GL + x]) continue;
      if (x < x0) x0 = x; if (x > x1) x1 = x;
      if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
  }
}
if (x1 < 0) throw new Error('nenhum pixel visivel em quadro nenhum');
const w = x1 - x0 + 1, h = y1 - y0 + 1;

const recortados = quadros.map((cel) => {
  const out = new Uint8Array(w * h);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) out[y * w + x] = cel[(y0 + y) * GL + (x0 + x)];
  return out;
});

// --- saida -------------------------------------------------------------------

const rgb565 = (c) => (((c[0] & 0xF8) << 8) | ((c[1] & 0xFC) << 3) | (c[2] >> 3));
const ns = argOpt('ns', 'clawd');
const holdMs = Math.round(1000 / j.fr);

const L = [];
L.push(`// GERADO por tools/lottie2grid.js a partir de ${require('path').basename(entrada)}`);
L.push(`// Fonte: animacao oficial ${JSON.stringify(j.nm)} da Anthropic (${j.fr} fps).`);
L.push(`// Nao editar na mao -- rode o conversor de novo.`);
L.push(`#pragma once`);
L.push(`#include <stdint.h>`);
L.push('');
L.push(`namespace ${ns} {`);
L.push(`static const uint8_t kLargura = ${w};    // celulas`);
L.push(`static const uint8_t kAltura = ${h};`);
L.push(`static const uint8_t kOrigemX = ${x0};   // no palco de ${GL}x${GA} celulas`);
L.push(`static const uint8_t kOrigemY = ${y0};`);
L.push(`static const uint8_t kNumQuadros = ${nQuadros};`);
L.push(`static const uint16_t kMsPorQuadro = ${holdMs};`);
L.push(`// Indice 0 e transparente: o firmware pinta o fundo do tema no lugar.`);
L.push(`static const uint8_t kNumPaleta = ${paleta.length};`);
L.push(`static const uint16_t kPaleta[${paleta.length}] = {`);
L.push('    ' + paleta.map((c) => (c ? '0x' + rgb565(c).toString(16).padStart(4, '0') : '0x0000')).join(', '));
L.push(`};`);
L.push(`static const uint8_t kCelulas[${nQuadros} * ${w} * ${h}] = {`);
for (let f = 0; f < nQuadros; f++) {
  L.push(`    // quadro ${f}`);
  for (let y = 0; y < h; y++) {
    L.push('    ' + Array.from(recortados[f].slice(y * w, (y + 1) * w)).join(',') + ',');
  }
}
L.push(`};`);
L.push(`}  // namespace ${ns}`);
L.push('');

const saida = argOpt('saida', null);
const texto = L.join('\n');
if (saida) fs.writeFileSync(saida, texto); else process.stdout.write(texto);
console.error(`${ns}: ${w}x${h} celulas em palco ${GL}x${GA}, origem (${x0},${y0}), ` +
              `${nQuadros} quadros, ${paleta.length} cores, ` +
              `${(nQuadros * w * h / 1024).toFixed(1)} KB de celulas`);
