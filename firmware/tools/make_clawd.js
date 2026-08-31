// firmware/tools/make_clawd.js
// Desenha o mascote do Claude Code em oito quadros (quatro estados x duas
// fases de animacao) e grava os PNGs em assets_src/clawd/.
//
// A referencia e o boneco que aparece no canto ao abrir uma sessao nova do
// Claude Code. As proporcoes abaixo nao foram estimadas: foram medidas quadro
// a quadro num video da animacao real (ffmpeg -> decodificador PNG -> despejo
// da grade de pixels). O que a medicao mostrou:
//
//   - o corpo e MAIS LARGO QUE ALTO: 23 x 17 px de origem, razao 1,35:1
//   - cantos retos, sem chanfro, e sem contorno: coral chapado sobre o fundo
//   - os olhos ficam colados nas bordas EXTERNAS (2 px de recuo de cada lado),
//     com um vao largo no meio -- nao centralizados
//   - os bracos sao tocos horizontais rentes ao corpo (nao pecas soltas),
//     saindo a cerca de 35% da altura
//   - quatro pernas finas embaixo, com o vao do meio maior que os laterais
//   - um cabo cinza fino arrastando para a esquerda
//   - a animacao e um BALANCO DE BRACOS em contrafase, com o cabo
//     acompanhando -- o corpo nao sobe nem desce
//
// A arte e autorada como texto: cada quadro e uma grade grossa de 28x25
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

// Paleta enxuta, porque a referencia e chapada: coral do corpo, um tom escuro
// so para a aresta de baixo, o quase-preto dos olhos, o creme dos "z" e dois
// cinzas para o cabo. Sem meio-tom de brilho -- o boneco original nao tem
// sombreado nenhum, e inventar um o afasta da referencia.
const PALETA = {
  '.': [0x00, 0x00, 0x00, 0x00],  // transparente (o firmware compoe o fundo)
  'e': [0x1a, 0x17, 0x14, 0xff],  // olho: quase preto
  'h': [0xf0, 0xee, 0xe6, 0xff],  // creme: os "z" do sono
  'o': [0xce, 0x6d, 0x57, 0xff],  // coral do corpo (medido no video: 206,109,87)
  'm': [0x9c, 0x51, 0x41, 0xff],  // coral escuro: aresta de baixo
  'g': [0x6b, 0x63, 0x5c, 0xff],  // cinza do cabo
  'G': [0x39, 0x35, 0x30, 0xff],  // cinza escuro: plugue na ponta do cabo
};

// ---------------------------------------------------------------------------
// Anatomia. Todas as poses partem destas mesmas linhas: so os olhos, a altura
// dos bracos e o formato do cabo mudam.
//
// O corpo ocupa as colunas 5-22 (18) e as linhas 4-16 (13): 72 x 52 px depois
// da ampliacao, razao 1,38:1 -- a mesma da referencia. Os bracos ocupam as
// colunas 0-4 e 23-27, entao a silhueta de bracos abertos preenche os 112 px
// de largura inteiros. As pernas ficam nas linhas 17-21, e as colunas 0-4 das
// linhas 20-21 ficam livres para o cabo passar.
// ---------------------------------------------------------------------------
//
// colunas:      0         1         2
//               0123456789012345678901234567

// Linha cheia do corpo, sem olhos.
const LISA = '.....oooooooooooooooooo.....';
// Olhos normais: dois blocos de 3 colunas, recuados 2 das bordas do corpo, nas
// colunas 7-9 e 18-20. O vao largo do meio e o que faz o boneco parecer o
// boneco -- olhos centralizados dao outra criatura.
const OLHOS = '.....ooeeeooooooooeeeoo.....';
// Olhos arregalados: os mesmos blocos com 4 colunas, em 7-10 e 17-20. Sem boca
// nem sobrancelha, mexer nos olhos e o unico recurso de expressao que sobra --
// e e exatamente o recurso que a animacao original usa.
const OLHOS_LARGOS = '.....ooeeeeoooooeeeeoo.....';
// Aresta escura da base do corpo.
const BASE = '.....mmmmmmmmmmmmmmmmmm.....';

const CORPO = {
   4: LISA,
   5: LISA,
   6: OLHOS,   // as poses trocam estas duas linhas
   7: OLHOS,
   8: LISA,
   9: LISA,
  10: LISA,
  11: LISA,
  12: LISA,
  13: LISA,
  14: LISA,
  15: LISA,
  16: BASE,
  // Quatro pernas: pares colados nas bordas e o vao do meio maior que os
  // laterais, como na referencia. Colunas 5-6, 9-10, 17-18 e 21-22.
  17: '.....oo..oo......oo..oo.....',
  18: '.....oo..oo......oo..oo.....',
  19: '.....oo..oo......oo..oo.....',
  20: '.....oo..oo......oo..oo.....',
  21: '.....mm..mm......mm..mm.....',
};

// Braco: um toco de 5 x 5 rente ao corpo, sem juncao nem contorno -- na
// referencia braco e corpo sao uma massa continua de coral.
const BRACO = [
  'ooooo',
  'ooooo',
  'ooooo',
  'ooooo',
  'mmmmm',
];

const X_BRACO_ESQ = 0;
const X_BRACO_DIR = 23;

// Pernas alternadas, so para a caminhada. A perna "no ar" perde a ultima
// linha e ganha a aresta escura uma linha acima, entao fica um pixel de
// design (4 px na tela) mais curta que a que esta no chao. Sem isso o boneco
// balanca os bracos com os quatro pes colados, que le como tremer, nao como
// andar. As duas fases levantam pares cruzados: 1 e 3, depois 2 e 4.
const PERNAS_PASSO = [
  { 20: '.....mm..oo......mm..oo.....', 21: '.........mm..........mm.....' },
  { 20: '.....oo..mm......oo..mm.....', 21: '.....mm..........mm.........' },
];

// Alturas do braco. O balanco da caminhada e a troca entre MEIO_ALTO e
// MEIO_BAIXO nos dois lados em contrafase; ALTO e ALTO_2 sao o aceno e a
// comemoracao, e BAIXO e o braco caido.
const Y_ALTO = 2;
const Y_ALTO_2 = 4;
const Y_MEIO_ALTO = 8;
const Y_MEIO_BAIXO = 10;
const Y_BAIXO = 11;

// Cabo cinza saindo por tras do corpo e arrastando para a esquerda, com o
// plugue escuro na ponta. As duas formas alternam junto com os bracos: e esse
// meneio, e nao um movimento do corpo inteiro, que da vida ao quadro.
const CABO_A = ['....g', 'Gggg.'];  // em y=20
const CABO_B = ['.gggg', 'G....'];  // em y=20

// "z" do sono, 3x3, em creme para aparecer sobre o fundo escuro do tema.
const ZZZ = ['hhh', '.h.', 'hhh'];

// ---------------------------------------------------------------------------
// Composicao
// ---------------------------------------------------------------------------

function telaVazia() {
  return Array.from({ length: GRADE_A }, () => '.'.repeat(GRADE_L).split(''));
}

// Sobrepoe `arte` (array de strings) em (x, y). '.' na arte nao apaga o que ja
// esta embaixo, entao um braco encosta no corpo sem recortar buraco nele.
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

// Aplica as linhas do corpo, com trocas por linha (os olhos).
function corpo(tela, trocas = {}) {
  for (const [k, linha] of Object.entries(CORPO)) {
    por(tela, [trocas[k] !== undefined ? trocas[k] : linha], 0, Number(k));
  }
}

// ---------------------------------------------------------------------------
// Os oito quadros: quatro estados, duas fases cada. O firmware alterna entre
// as duas fases de um mesmo estado no ritmo de hb::pulsoDoEstado, do mesmo
// jeito que a tela do Hermes ja cicla os oito quadros do cavaleiro.
// ---------------------------------------------------------------------------

// Monta um quadro: corpo, olhos, os dois bracos nas suas alturas, e o cabo.
function quadro({ olhos, yEsq, yDir, cabo, passo = null, dormindo = false }) {
  const t = telaVazia();
  const trocas = {};
  if (olhos === 'largos') { trocas[6] = OLHOS_LARGOS; trocas[7] = OLHOS_LARGOS; }
  // Olho fechado: uma unica linha escura no lugar das duas do olho aberto.
  if (olhos === 'fechados') { trocas[6] = LISA; }
  // So a caminhada levanta os pes; acenando, comemorando e dormindo ele fica
  // plantado, e mexer as pernas ali leria como marchar sem sair do lugar.
  if (passo !== null) Object.assign(trocas, PERNAS_PASSO[passo]);
  corpo(t, trocas);
  por(t, BRACO, X_BRACO_ESQ, yEsq);
  por(t, BRACO, X_BRACO_DIR, yDir);
  por(t, cabo, 0, 20);
  if (dormindo) { por(t, ZZZ, 24, 0); por(t, ZZZ, 19, 1); }
  return t;
}

// TRABALHANDO: bracos balancando em contrafase -- a caminhada da referencia.
const trabalhando0 = () =>
  quadro({ yEsq: Y_MEIO_ALTO, yDir: Y_MEIO_BAIXO, cabo: CABO_A, passo: 0 });
const trabalhando1 = () =>
  quadro({ yEsq: Y_MEIO_BAIXO, yDir: Y_MEIO_ALTO, cabo: CABO_B, passo: 1 });

// PRECISA DE VOCE: olhos arregalados e o braco direito erguido, acenando -- o
// balanco fica so nele, entre duas alturas altas.
const acenando0 = () =>
  quadro({ olhos: 'largos', yEsq: Y_BAIXO, yDir: Y_ALTO, cabo: CABO_A });
const acenando1 = () =>
  quadro({ olhos: 'largos', yEsq: Y_BAIXO, yDir: Y_ALTO_2, cabo: CABO_B });

// TERMINOU: os dois bracos erguidos, quicando juntos entre as duas alturas.
const pronto0 = () => quadro({ yEsq: Y_ALTO, yDir: Y_ALTO, cabo: CABO_A });
const pronto1 = () => quadro({ yEsq: Y_ALTO_2, yDir: Y_ALTO_2, cabo: CABO_B });

// LIVRE: olhos fechados, bracos caidos, e so o cabo se mexendo -- e assim que
// o boneco fica no estado vazio da referencia: parado, mas nao morto.
const dormindo0 = () =>
  quadro({ olhos: 'fechados', yEsq: Y_BAIXO, yDir: Y_BAIXO, cabo: CABO_A, dormindo: true });
const dormindo1 = () =>
  quadro({ olhos: 'fechados', yEsq: Y_BAIXO, yDir: Y_BAIXO, cabo: CABO_B, dormindo: true });

// A ORDEM IMPORTA: o firmware indexa por estado * 2 + fase, com o estado vindo
// de ui::poseDoEstado (0 trabalhando, 1 acenando, 2 pronto, 3 livre).
const POSES = [
  ['clawd-trabalhando-0.png', trabalhando0],
  ['clawd-trabalhando-1.png', trabalhando1],
  ['clawd-acenando-0.png', acenando0],
  ['clawd-acenando-1.png', acenando1],
  ['clawd-pronto-0.png', pronto0],
  ['clawd-pronto-1.png', pronto1],
  ['clawd-dormindo-0.png', dormindo0],
  ['clawd-dormindo-1.png', dormindo1],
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
