// firmware/tools/grid_comum.js
// Recorte pela caixa delimitadora e emissao do header, compartilhados pelos
// dois conversores (lottie2grid.js e gif2grid.js) para que as duas fontes
// gerem exatamente o mesmo formato -- se cada um emitisse o seu, o renderizador
// do firmware teria que conhecer dois.
'use strict';

const path = require('path');

// Recorta todos os quadros pela MESMA caixa: a uniao das caixas de cada um.
// Tem que ser a uniao, e nao a caixa por quadro, senao o personagem pula de
// posicao quando um quadro tem um braco a mais que o outro.
function recortar(quadros, GL, GA) {
  let x0 = GL, y0 = GA, x1 = -1, y1 = -1;
  for (const cel of quadros) {
    for (let y = 0; y < GA; y++) {
      for (let x = 0; x < GL; x++) {
        if (!cel[y * GL + x]) continue;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
    }
  }
  if (x1 < 0) throw new Error('nenhuma celula visivel em quadro nenhum');
  const w = x1 - x0 + 1, h = y1 - y0 + 1;
  const out = quadros.map((cel) => {
    const q = new Uint8Array(w * h);
    for (let y = 0; y < h; y++)
      for (let x = 0; x < w; x++) q[y * w + x] = cel[(y0 + y) * GL + (x0 + x)];
    return q;
  });
  return { quadros: out, w, h, ox: x0, oy: y0 };
}

const rgb565 = (c) => (((c[0] & 0xF8) << 8) | ((c[1] & 0xFC) << 3) | (c[2] >> 3));

// `paleta[0]` e sempre null (transparente): o firmware pinta o fundo do tema
// nessas celulas em vez de pular, senao sobra rastro do quadro anterior.
function emitir({ ns, fonte, origem, rec, paleta, nQuadros, msPorQuadro, palco }) {
  const { w, h, ox, oy } = rec;
  const L = [];
  L.push(`// GERADO por tools/${path.basename(origem)} a partir de ${fonte}.`);
  L.push(`// Nao editar na mao -- rode o conversor de novo.`);
  L.push(`//`);
  L.push(`// Uma celula = um pixel de arte. O firmware amplia na hora de desenhar;`);
  L.push(`// guardar o quadro ja ampliado em RGB565, como antes, custava 34x mais.`);
  L.push(`#pragma once`);
  L.push(`#include <stdint.h>`);
  L.push('');
  L.push(`namespace ${ns} {`);
  L.push(`static const uint8_t kLargura = ${w};`);
  L.push(`static const uint8_t kAltura = ${h};`);
  L.push(`// Origem do recorte no palco de ${palco[0]}x${palco[1]} celulas que todas as`);
  L.push(`// animacoes oficiais compartilham. Desenhar pelo palco, e nao pelo recorte,`);
  L.push(`// e o que mantem o personagem do mesmo tamanho e no mesmo lugar quando o`);
  L.push(`// estado muda -- cada animacao tem um recorte de tamanho diferente.`);
  L.push(`static const uint8_t kOrigemX = ${ox};`);
  L.push(`static const uint8_t kOrigemY = ${oy};`);
  L.push(`static const uint8_t kNumQuadros = ${nQuadros};`);
  L.push(`static const uint16_t kMsPorQuadro = ${msPorQuadro};`);
  L.push(`static const uint8_t kNumPaleta = ${paleta.length};`);
  L.push(`// Indice 0 = transparente.`);
  L.push(`static const uint16_t kPaleta[${paleta.length}] = {`);
  L.push('    ' + paleta.map((c) => '0x' + (c ? rgb565(c) : 0).toString(16).padStart(4, '0')).join(', '));
  L.push(`};`);
  L.push(`static const uint8_t kCelulas[${nQuadros} * ${w} * ${h}] = {`);
  for (let f = 0; f < nQuadros; f++) {
    L.push(`    // quadro ${f}`);
    for (let y = 0; y < h; y++) {
      L.push('    ' + Array.from(rec.quadros[f].slice(y * w, (y + 1) * w)).join(',') + ',');
    }
  }
  L.push(`};`);
  L.push(`}  // namespace ${ns}`);
  L.push('');
  return L.join('\n');
}

module.exports = { recortar, emitir, rgb565 };
