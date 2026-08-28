// firmware/tools/png2rgb565.js
// uso: node png2rgb565.js <entrada.png...> --saida arquivo.h --ns hermes --fator 5 [--media]
const fs = require('fs');
const zlib = require('zlib');

function lerPNG(caminho) {
  const b = fs.readFileSync(caminho);
  let o = 8, idat = [], W = 0, H = 0, tipoCor = 0, prof = 0, entrelacado = 0;
  while (o < b.length) {
    const len = b.readUInt32BE(o);
    const tipo = b.toString('ascii', o + 4, o + 8);
    if (tipo === 'IHDR') {
      W = b.readUInt32BE(o + 8); H = b.readUInt32BE(o + 12);
      prof = b[o + 16]; tipoCor = b[o + 17]; entrelacado = b[o + 20];
    } else if (tipo === 'IDAT') {
      idat.push(b.slice(o + 8, o + 8 + len));
    }
    o += 12 + len;
  }
  if (prof !== 8 || tipoCor !== 6) {
    throw new Error(`${caminho}: esperado RGBA 8 bits (color=6 depth=8), veio color=${tipoCor} depth=${prof}`);
  }
  if (entrelacado !== 0) {
    throw new Error(`${caminho}: PNG entrelacado (Adam7) nao e suportado por este conversor`);
  }
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const bpp = 4, stride = W * bpp;
  const px = Buffer.alloc(H * stride);
  let p = 0;
  for (let y = 0; y < H; y++) {
    const filtro = raw[p++];
    const linha = raw.slice(p, p + stride); p += stride;
    const dst = px.slice(y * stride, (y + 1) * stride);
    const ant = y > 0 ? px.slice((y - 1) * stride, y * stride) : Buffer.alloc(stride);
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? dst[x - bpp] : 0;
      const c = x >= bpp ? ant[x - bpp] : 0;
      let v = linha[x];
      if (filtro === 1) v += a;
      else if (filtro === 2) v += ant[x];
      else if (filtro === 3) v += (a + ant[x]) >> 1;
      else if (filtro === 4) {
        const pa = Math.abs(ant[x] - c), pb = Math.abs(a - c);
        const pc = Math.abs(a + ant[x] - 2 * c);
        v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? ant[x] : c);
      }
      dst[x] = v & 0xff;
    }
  }
  return { W, H, px };
}

if (require.main === module) {
  const args = process.argv.slice(2);
  const entradas = args.filter((a) => a.endsWith('.png'));
  const opt = (n, d) => { const i = args.indexOf('--' + n); return i < 0 ? d : args[i + 1]; };
  const media = args.includes('--media');
  const fator = parseInt(opt('fator', '5'), 10);
  const ns = opt('ns', 'sprite');
  const saida = opt('saida', 'assets.h');

  let out = `// GERADO por tools/png2rgb565.js - nao editar a mao\n#pragma once\n#include <stdint.h>\n\nnamespace ${ns} {\n\n`;
  let W2 = 0, H2 = 0;

  entradas.forEach((arq, idx) => {
    const { W, H, px } = lerPNG(arq);
    W2 = Math.floor(W / fator); H2 = Math.floor(H / fator);
    const cores = [], alfas = [];
    for (let y = 0; y < H2; y++) {
      for (let x = 0; x < W2; x++) {
        let r = 0, g = 0, b = 0, a = 0, n = 0;
        if (media) {
          for (let dy = 0; dy < fator; dy++) for (let dx = 0; dx < fator; dx++) {
            const i = ((y * fator + dy) * W + (x * fator + dx)) * 4;
            const av = px[i + 3];
            r += px[i] * av; g += px[i + 1] * av; b += px[i + 2] * av; a += av; n++;
          }
          if (a > 0) { r = r / a; g = g / a; b = b / a; }
          a = a / n;
        } else {
          const i = ((y * fator) * W + (x * fator)) * 4;
          r = px[i]; g = px[i + 1]; b = px[i + 2]; a = px[i + 3];
        }
        cores.push((((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)) & 0xffff);
        alfas.push(a >= 128 ? 1 : 0);
      }
    }
    const hex = (v) => '0x' + v.toString(16).padStart(4, '0');
    out += `static const uint16_t kFrame${idx}[] = {\n  ${cores.map(hex).join(', ').replace(/((?:[^,]+, ){11}[^,]+, )/g, '$1\n  ')}\n};\n`;
    // Mascara: 1 bit por pixel, empacotada em bytes, MSB primeiro.
    const mask = [];
    for (let i = 0; i < alfas.length; i += 8) {
      let byte = 0;
      for (let k = 0; k < 8; k++) if (alfas[i + k]) byte |= (1 << (7 - k));
      mask.push(byte);
    }
    out += `static const uint8_t kMascara${idx}[] = {\n  ${mask.map((v) => '0x' + v.toString(16).padStart(2, '0')).join(', ')}\n};\n\n`;
  });

  out += `static const int kLargura = ${W2};\nstatic const int kAltura = ${H2};\n`;
  out += `static const int kNumFrames = ${entradas.length};\n`;
  out += `static const uint16_t* const kFrames[] = {${entradas.map((_, i) => 'kFrame' + i).join(', ')}};\n`;
  out += `static const uint8_t* const kMascaras[] = {${entradas.map((_, i) => 'kMascara' + i).join(', ')}};\n`;
  out += `\n}  // namespace ${ns}\n`;

  fs.writeFileSync(saida, out);
  console.error(`${saida}: ${entradas.length} frames de ${W2}x${H2}, ${(out.length / 1024).toFixed(0)} KB de fonte`);
}

module.exports = { lerPNG };
