// firmware/tools/make_clawd.js
// Desenha o Clawd (mascote caranguejo do Claude Code) em quatro poses e grava
// os PNGs em assets_src/clawd/.
//
// A arte e autorada como texto: cada pose e uma grade grossa de 28x25
// caracteres, um caractere por pixel de design, ampliada 4x por vizinho mais
// proximo para os 112x100 finais. Isso mantem as bordas duras (8-bit de
// verdade) e deixa a arte diffavel, revisavel e editavel num editor de texto.
//
// uso: node tools/make_clawd.js [diretorio_de_saida]
'use strict';

const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

// ---------------------------------------------------------------------------
// Grade e paleta
// ---------------------------------------------------------------------------

const GRADE_L = 28;   // colunas da grade grossa
const GRADE_A = 25;   // linhas da grade grossa
const ESCALA = 4;     // 28*4 = 112, 25*4 = 100

// Paleta da marca Claude. Quatro cores obrigatorias (corpo, brilho, sombra,
// quase-preto) mais dois tons intermediarios -- o limite para a arte ainda ler
// como 8-bit, e nao como ilustracao pequena e barrenta.
const PALETA = {
  '.': [0x00, 0x00, 0x00, 0x00],  // transparente (o firmware compoe o fundo)
  '#': [0x1a, 0x17, 0x14, 0xff],  // contorno quase preto
  'e': [0x1a, 0x17, 0x14, 0xff],  // pupila (mesma cor do contorno)
  'h': [0xf0, 0xee, 0xe6, 0xff],  // creme: brilho
  'w': [0xf0, 0xee, 0xe6, 0xff],  // creme: branco do olho
  'l': [0xe8, 0xa0, 0x7e, 0xff],  // intermediario claro (coral -> creme)
  'o': [0xd9, 0x77, 0x57, 0xff],  // coral: cor do corpo
  'm': [0xb1, 0x60, 0x44, 0xff],  // intermediario escuro (coral -> sombra)
  's': [0x8a, 0x4a, 0x32, 0xff],  // sombra
};

// ---------------------------------------------------------------------------
// Corpo comum. As quatro poses partem exatamente destas linhas: mesmo casco,
// mesmas proporcoes, mesmas pernas. So garras, agachamento e olhos mudam.
// ---------------------------------------------------------------------------
//
// colunas:      0         1         2
//               0123456789012345678901234567

const CORPO = {
  12: '..........########..........',
  13: '........#hhllooooom#........',
  14: '......#hhlloooooooomm#......',
  15: '.....#hlowewoooowewomm#.....',  // olhos: colunas 9-11 e 16-18
  16: '.....#llowewoooowewomm#.....',
  17: '.....#loowwwoooowwwomm#.....',
  18: '.....#looooo#oo#oooomm#.....',  // cantos da boca
  19: '......#looooo##oooomm#......',  // fundo da boca
  20: '.......#ooooooommmss#.......',
  21: '........#ooooommsss#........',
  22: '.........##########.........',
  23: '........ss.ss..ss.ss........',  // pernas
  24: '........##.##..##.##........',
};

// Garra esquerda: pincer aberto de 9x7, com as duas pontas afinando para uma
// boca em V. E o elemento que carrega a silhueta -- por isso e grande.
const GARRA_ESQ = [
  '.##...##.',
  '#h#...#o#',
  '#hl#.#lo#',
  '#lo###oo#',
  '#loooooo#',
  '.#ooomm#.',
  '..#####..',
];

// A mesma garra virada para baixo, para as poses em que ela descansa ao lado
// do corpo em vez de erguida.
const GARRA_ESQ_BAIXO = GARRA_ESQ.slice().reverse();

const espelha = (arte) => arte.map((l) => l.split('').reverse().join(''));
const GARRA_DIR = espelha(GARRA_ESQ);
const GARRA_DIR_BAIXO = espelha(GARRA_ESQ_BAIXO);

// Garra grande: a garra usada erguida (trabalhando, pronto, o lado que acena
// em acenando). E uma massa grossa -- nao uma linha fina -- com um entalhe no
// meio da ponta que a corta em duas pontas (a pinca). Sem o entalhe e so um
// blob; sem a massa e uma antena. Orientacao: ponta para a esquerda (coluna 0),
// base (onde encosta no ombro do corpo) para a direita (coluna 6).
const GARRA_GRANDE = [
  '.#####.',
  '#hhloo#',
  '#hlloo#',
  '.oloo##',  // entalhe: a ponta (coluna 0) recua aqui...
  '.osoo##',  // ...e aqui, abrindo a pinca em duas pontas
  '#mlloo#',
  '#mmsoo#',
  '.#####.',
];
const GARRA_GRANDE_DIR = espelha(GARRA_GRANDE);

// Braco: tres pixels de carne entre dois de contorno.
const BRACO = '#ooo#';

// "z" do sono, 3x3, em creme para aparecer sobre o fundo escuro do tema.
const ZZZ = ['hhh', '.h.', 'hhh'];

// ---------------------------------------------------------------------------
// Composicao
// ---------------------------------------------------------------------------

function telaVazia() {
  return Array.from({ length: GRADE_A }, () => '.'.repeat(GRADE_L).split(''));
}

// Sobrepoe `arte` (array de strings) em (x, y). '.' na arte nao apaga o que ja
// esta embaixo: garras encostam e cruzam o casco sem recortar buracos, e o
// casco aparece atraves da boca aberta do pincer, como deveria.
function por(tela, arte, x, y) {
  arte.forEach((linha, dy) => {
    for (let dx = 0; dx < linha.length; dx++) {
      const c = linha[dx];
      if (c === '.') continue;
      const cy = y + dy, cx = x + dx;
      if (cy < 0 || cy >= GRADE_A || cx < 0 || cx >= GRADE_L) {
        throw new Error(`arte fora da grade em (${cx},${cy})`);
      }
      tela[cy][cx] = c;
    }
  });
}

// Aplica as linhas do corpo, com trocas por linha (olhos, boca, agachamento).
function corpo(tela, trocas = {}) {
  for (const [k, linha] of Object.entries(CORPO)) {
    por(tela, [trocas[k] !== undefined ? trocas[k] : linha], 0, Number(k));
  }
}

// Braco diagonal de cinco linhas, do ombro da garra ate o alto do casco.
// `passo` = +1 desce para a direita (braco esquerdo), -1 para a esquerda.
function braco(tela, x0, y0, passo) {
  for (let i = 0; i < 5; i++) por(tela, [BRACO], x0 + i * passo, y0 + i);
}

// ---------------------------------------------------------------------------
// As quatro poses
// ---------------------------------------------------------------------------

// WORKING: as duas garras grossas erguidas junto aos ombros (nunca do topo do
// casco), uma mais alta que a outra -- o meio de uma martelada alternada --
// e sobrancelhas franzidas no lugar da linha de cima do olho.
function poseTrabalhando() {
  const t = telaVazia();
  corpo(t, {
    15: '.....#hlo###oooo###omm#.....',  // sobrancelhas baixas, olhar focado
  });
  por(t, GARRA_GRANDE, 0, 8);       // esquerda: no alto do golpe
  por(t, GARRA_GRANDE_DIR, 21, 12); // direita: ja descendo, mais perto do corpo
  return t;
}

// NEEDS_YOU: uma garra grossa erguida junto ao ombro, de frente para quem
// olha, acenando; a outra descansa junto ao corpo. Olhos bem abertos.
function poseAcenando() {
  const t = telaVazia();
  corpo(t);
  por(t, GARRA_GRANDE_DIR, 21, 8);
  por(t, GARRA_ESQ_BAIXO, 0, 16);
  return t;
}

// DONE: as duas garras grossas erguidas simetricamente junto aos ombros, e um
// sorriso largo.
function posePronto() {
  const t = telaVazia();
  corpo(t, {
    18: '.....#loooo#oooo#ooomm#.....',
    19: '......#loooo####ooomm#......',
  });
  por(t, GARRA_GRANDE, 0, 7);
  por(t, GARRA_GRANDE_DIR, 21, 7);
  return t;
}

// IDLE: sem a linha de topo do casco (agachado), olhos fechados numa linha
// escura, as duas garras recolhidas rente ao chao, e dois "z" subindo.
function poseDormindo() {
  const t = telaVazia();
  corpo(t, {
    12: '............................',  // topo do casco removido: agachado
    15: '.....#hloooooooooooomm#.....',
    16: '.....#llo###oooo###omm#.....',  // olhos fechados
    17: '.....#looooooooooooomm#.....',
  });
  por(t, GARRA_ESQ_BAIXO, 0, 16);
  por(t, GARRA_DIR_BAIXO, 19, 16);
  por(t, ZZZ, 23, 3);
  por(t, ZZZ, 19, 7);
  return t;
}

const POSES = [
  ['clawd-trabalhando.png', poseTrabalhando],
  ['clawd-acenando.png', poseAcenando],
  ['clawd-pronto.png', posePronto],
  ['clawd-dormindo.png', poseDormindo],
];

// ---------------------------------------------------------------------------
// Rasterizacao e PNG
// ---------------------------------------------------------------------------

function rasteriza(tela) {
  const L = GRADE_L * ESCALA, A = GRADE_A * ESCALA;
  const px = Buffer.alloc(L * A * 4);
  for (let y = 0; y < A; y++) {
    for (let x = 0; x < L; x++) {
      const c = tela[(y / ESCALA) | 0][(x / ESCALA) | 0];
      const cor = PALETA[c];
      if (!cor) throw new Error(`caractere fora da paleta: ${JSON.stringify(c)}`);
      const i = (y * L + x) * 4;
      px[i] = cor[0]; px[i + 1] = cor[1]; px[i + 2] = cor[2]; px[i + 3] = cor[3];
    }
  }
  return { L, A, px };
}

const TAB_CRC = (() => {
  const t = new Int32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = TAB_CRC[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function chunk(tipo, dados) {
  const len = Buffer.alloc(4);
  len.writeUInt32BE(dados.length, 0);
  const corpoChunk = Buffer.concat([Buffer.from(tipo, 'ascii'), dados]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(corpoChunk), 0);
  return Buffer.concat([len, corpoChunk, crc]);
}

function gravaPNG(caminho, L, A, px) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(L, 0);
  ihdr.writeUInt32BE(A, 4);
  ihdr[8] = 8;   // 8 bits por canal
  ihdr[9] = 6;   // RGBA
  ihdr[10] = 0;  // deflate
  ihdr[11] = 0;  // filtro adaptativo
  ihdr[12] = 0;  // nao entrelacado
  const stride = L * 4;
  const bruto = Buffer.alloc(A * (stride + 1));
  for (let y = 0; y < A; y++) {
    bruto[y * (stride + 1)] = 0;  // filtro None: previsivel e diffavel
    px.copy(bruto, y * (stride + 1) + 1, y * stride, (y + 1) * stride);
  }
  const png = Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(bruto, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
  fs.writeFileSync(caminho, png);
  return png.length;
}

// ---------------------------------------------------------------------------

function valida(nome, tela) {
  if (tela.length !== GRADE_A) throw new Error(`${nome}: ${tela.length} linhas, esperado ${GRADE_A}`);
  tela.forEach((l, y) => {
    if (l.length !== GRADE_L) throw new Error(`${nome}: linha ${y} com ${l.length} colunas`);
    l.forEach((c) => { if (!(c in PALETA)) throw new Error(`${nome}: caractere ${c} fora da paleta`); });
  });
}

if (require.main === module) {
  const destino = process.argv[2] || path.join(__dirname, '..', 'assets_src', 'clawd');
  fs.mkdirSync(destino, { recursive: true });
  for (const [arquivo, fn] of POSES) {
    const tela = fn();
    valida(arquivo, tela);
    const { L, A, px } = rasteriza(tela);
    const bytes = gravaPNG(path.join(destino, arquivo), L, A, px);
    console.error(`${arquivo}: ${L}x${A} RGBA8, ${bytes} bytes`);
  }
}

module.exports = { POSES, PALETA, GRADE_L, GRADE_A, ESCALA, telaVazia, valida };
