// firmware/tools/make_clawd.js
// Desenha o mascote do Claude Code e grava os PNGs em assets_src/clawd/.
//
// A referencia e o boneco que aparece no canto ao abrir uma sessao nova do
// Claude Code. As proporcoes nao foram estimadas: foram medidas quadro a
// quadro num video da animacao real (ffmpeg -> decodificador PNG -> despejo da
// grade de pixels). O que a medicao mostrou:
//
//   - o corpo e MAIS LARGO QUE ALTO: 23 x 17 px de origem, razao 1,35:1
//   - cantos retos, sem chanfro, e sem contorno: coral chapado sobre o fundo
//   - os olhos ficam colados nas bordas EXTERNAS, com um vao largo no meio
//   - os bracos sao tocos horizontais rentes ao corpo, nao pecas soltas
//   - quatro pernas finas embaixo, com o vao do meio maior que os laterais
//   - um cabo cinza fino arrastando para a esquerda
//
// A cena de TRABALHANDO vem de outra referencia: a animacao `clawd-typing` do
// clawd-on-desk, onde o boneco aparece atras de um teclado com uma janela de
// codigo acima dele que vai se preenchendo linha a linha.
//
// ANIMACAO. Cada estado tem N poses e uma SEQUENCIA DE BATIDAS que as toca com
// pausas e repeticoes irregulares -- padrao tirado do claude-desktop-buddy da
// Anthropic (MIT). Alternar duas poses meio a meio, como era antes, le como
// mecanico; uma sequencia com holds e poses raras le como vivo. O firmware so
// precisa saber o quadro-base de cada estado e a sequencia (ver ANIMACOES na
// saida deste script, que e o que alimenta a tabela em screen_claude.cpp).
//
// A arte e autorada como texto: cada quadro e uma grade grossa de 28x25
// caracteres, um caractere por pixel de design, ampliada 4x por vizinho mais
// proximo para os 112x100 finais.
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

const PALETA = {
  '.': [0x00, 0x00, 0x00, 0x00],  // transparente (o firmware compoe o fundo)
  'e': [0x1a, 0x17, 0x14, 0xff],  // olho: quase preto
  'h': [0xf0, 0xee, 0xe6, 0xff],  // creme: os "z" do sono
  'o': [0xce, 0x6d, 0x57, 0xff],  // coral do corpo (medido no video: 206,109,87)
  'm': [0x9c, 0x51, 0x41, 0xff],  // coral escuro: aresta de baixo
  'g': [0x6b, 0x63, 0x5c, 0xff],  // cinza do cabo
  'G': [0x39, 0x35, 0x30, 0xff],  // cinza escuro: plugue na ponta do cabo
  // Janela de codigo da cena de trabalho
  'W': [0x2c, 0x30, 0x44, 0xff],  // fundo da janela (claro o bastante para
                                  // separar do quase-preto do tema numa TN)
  'w': [0x42, 0x48, 0x62, 0xff],  // barra de titulo da janela
  'v': [0x4a, 0xde, 0x80, 0xff],  // linha de codigo verde
  'b': [0x38, 0xbd, 0xf8, 0xff],  // linha de codigo azul
  'y': [0xf5, 0xa5, 0x24, 0xff],  // linha de codigo amarela
  'r': [0xe0, 0x5a, 0x4a, 0xff],  // bolinha vermelha da janela
  'a': [0xe8, 0xa0, 0x30, 0xff],  // ambar: bolinha, "!" e brilho
  // Teclado
  'k': [0x8a, 0x93, 0xa0, 0xff],  // face da tecla
  'K': [0x46, 0x4e, 0x5a, 0xff],  // vao entre teclas / moldura
  'l': [0xd2, 0xda, 0xe6, 0xff],  // tecla acesa
};

// Toda constante de linha do corpo tem que ter exatamente GRADE_L caracteres.
// Sem esta checagem uma linha curta passa despercebida: `por` simplesmente nao
// escreve as colunas que faltam, a linha de fundo continua com 28 e `valida`
// aprova. Foi assim que OLHOS_LARGOS ficou com 27 e abriu um buraco da cor do
// fundo na borda direita do corpo, exatamente na altura dos olhos -- o
// "terceiro olho" que aparecia so no estado PRECISA DE VOCE.
function linha(s) {
  if (s.length !== GRADE_L) {
    throw new Error(`linha com ${s.length} caracteres, esperado ${GRADE_L}: ${JSON.stringify(s)}`);
  }
  return s;
}

// ---------------------------------------------------------------------------
// Anatomia do boneco em pe (acenando / comemorando / dormindo).
//
// O corpo ocupa as colunas 5-22 e as linhas 4-16. Os bracos ocupam as colunas
// 0-4 e 23-27. As pernas ficam nas linhas 17-21, e as colunas 0-4 das linhas
// 20-21 ficam livres para o cabo passar.
// ---------------------------------------------------------------------------
//
// colunas:             0         1         2
//                      0123456789012345678901234567

const LISA         = linha('.....oooooooooooooooooo.....');
// Olhos normais: dois blocos de 3 colunas, recuados 2 das bordas do corpo, nas
// colunas 7-9 e 18-20. O vao largo do meio e o que faz o boneco parecer o
// boneco -- olhos centralizados dao outra criatura.
const OLHOS        = linha('.....ooeeeooooooooeeeoo.....');
// Olhos arregalados: os mesmos blocos com 4 colunas, em 7-10 e 17-20.
const OLHOS_LARGOS = linha('.....ooeeeeooooooeeeeoo.....');
const BASE         = linha('.....mmmmmmmmmmmmmmmmmm.....');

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
  17: linha('.....oo..oo......oo..oo.....'),
  18: linha('.....oo..oo......oo..oo.....'),
  19: linha('.....oo..oo......oo..oo.....'),
  20: linha('.....oo..oo......oo..oo.....'),
  21: linha('.....mm..mm......mm..mm.....'),
};

// Braco: um toco de 5 x 5 rente ao corpo, sem juncao nem contorno.
const BRACO = ['ooooo', 'ooooo', 'ooooo', 'ooooo', 'mmmmm'];

const X_BRACO_ESQ = 0;
const X_BRACO_DIR = 23;

const Y_ALTO = 2;
const Y_ALTO_2 = 4;
const Y_BAIXO = 11;

// Cabo cinza saindo por tras do corpo e arrastando para a esquerda, com o
// plugue escuro na ponta. As duas formas alternam de uma pose para outra.
const CABO_A = ['....g', 'Gggg.'];  // em y=20
const CABO_B = ['.gggg', 'G....'];  // em y=20

// "z" do sono, 4x4 com a diagonal de verdade. A versao anterior era 3x3
// ('hhh' / '.h.' / 'hhh'): com a haste no centro e sem espaco para a diagonal,
// aquilo desenhava um "i" maiusculo, nao um "z".
const ZZZ = [
  'hhhh',
  '..h.',
  '.h..',
  'hhhh',
];

// "!" do chamado e brilho da comemoracao.
const EXCLAMA = ['aa', 'aa', '..', 'aa'];
const BRILHO = ['.a.', 'aaa', '.a.'];

// ---------------------------------------------------------------------------
// Cena de TRABALHANDO: janela de codigo em cima, cabeca do boneco no meio,
// teclado embaixo. E outra composicao, nao o boneco em pe -- por isso nao usa
// CORPO. Da referencia `clawd-typing`: a janela vai ganhando linhas de codigo
// enquanto as maos alternam no teclado.
// ---------------------------------------------------------------------------

const JAN_VAZIA = linha('....WWWWWWWWWWWWWWWWWWWW....');
const JAN_TITULO = linha('....wrwawvwwwwwwwwwwwwww....');
// As quatro linhas de codigo, com recuos diferentes para parecer codigo mesmo.
const COD_1 = linha('....WWvvvvvvvvvWWWWWWWWW....');
const COD_2 = linha('....WWWWvvvvvvvvvWWWWWWW....');
const COD_3 = linha('....WWWWbbbbbbWWWWWWWWWW....');
const COD_4 = linha('....WWyyyyWWWWWWWWWWWWWW....');

// Cabeca: as mesmas 18 colunas do corpo em pe, so que curta -- o resto do
// tronco fica escondido atras do teclado.
const CENA_BASE = {
   0: JAN_TITULO,
   1: JAN_VAZIA,
   2: JAN_VAZIA,
   3: JAN_VAZIA,
   4: JAN_VAZIA,
   5: JAN_VAZIA,
   6: JAN_VAZIA,
   7: JAN_VAZIA,
   8: JAN_VAZIA,
   9: JAN_VAZIA,
  10: LISA,
  11: LISA,
  12: OLHOS,
  13: OLHOS,
  14: LISA,
  15: LISA,
  16: BASE,
  17: linha('..KKKKKKKKKKKKKKKKKKKKKKKK..'),
  18: linha('..kKkKkKkKkKkKkKkKkKkKkKkK..'),
  19: linha('..KkKkKkKkKkKkKkKkKkKkKkKk..'),
  20: linha('..KkkkkkkkkkkkkkkkkkkkkkkK..'),
  21: linha('......ooo.........ooo.......'),
};

// Braco de digitar: desce do lado da cabeca ate o teclado. Mais estreito que o
// braco do boneco em pe, porque aqui ele e um antebraco, nao um toco lateral.
const BRACO_TECLA = ['ooo', 'ooo', 'mmm'];
const X_TECLA_ESQ = 2;
const X_TECLA_DIR = 23;

// ---------------------------------------------------------------------------
// Composicao
// ---------------------------------------------------------------------------

function telaVazia() {
  return Array.from({ length: GRADE_A }, () => '.'.repeat(GRADE_L).split(''));
}

// Sobrepoe `arte` (array de strings) em (x, y). '.' na arte nao apaga o que ja
// esta embaixo, entao um braco encosta no corpo sem recortar buraco nele.
function por(tela, arte, x, y) {
  arte.forEach((l, dy) => {
    for (let dx = 0; dx < l.length; dx++) {
      const c = l[dx];
      if (c === '.') continue;
      const cy = y + dy, cx = x + dx;
      if (cy < 0 || cy >= GRADE_A || cx < 0 || cx >= GRADE_L) {
        throw new Error(`arte fora da grade em (${cx},${cy})`);
      }
      tela[cy][cx] = c;
    }
  });
}

// Aplica um mapa de linhas (CORPO ou CENA_BASE), com trocas por linha.
function fundo(tela, mapa, trocas = {}) {
  for (const [k, l] of Object.entries(mapa)) {
    por(tela, [trocas[k] !== undefined ? trocas[k] : l], 0, Number(k));
  }
}

// ---------------------------------------------------------------------------
// As poses, agrupadas por estado. A ORDEM importa: o firmware indexa os
// quadros pelo offset do grupo, e a checagem em screen_claude.cpp garante que
// a soma dos grupos bate com clawd::kNumFrames.
// ---------------------------------------------------------------------------

// --- TRABALHANDO: digitando, com a janela de codigo se preenchendo ---------

function cenaDigitando(nLinhas, maoEsqBaixa) {
  const t = telaVazia();
  const trocas = {};
  if (nLinhas >= 1) trocas[2] = COD_1;
  if (nLinhas >= 2) trocas[4] = COD_2;
  if (nLinhas >= 3) trocas[6] = COD_3;
  if (nLinhas >= 4) trocas[8] = COD_4;
  fundo(t, CENA_BASE, trocas);
  // As maos alternam uma linha entre si: uma no ar enquanto a outra bate.
  por(t, BRACO_TECLA, X_TECLA_ESQ, maoEsqBaixa ? 15 : 14);
  por(t, BRACO_TECLA, X_TECLA_DIR, maoEsqBaixa ? 14 : 15);
  // Tecla acesa: anda pelo teclado conforme a pose, para o olho perceber que
  // ele esta batendo em teclas diferentes e nao segurando uma so.
  por(t, ['l'], 4 + (nLinhas * 5) % 20, maoEsqBaixa ? 18 : 19);
  return t;
}

// --- PRECISA DE VOCE: olhos arregalados, um braco acenando -----------------

function poseAcenando(yDir, comExclama, piscando) {
  const t = telaVazia();
  const olhos = piscando ? OLHOS : OLHOS_LARGOS;
  fundo(t, CORPO, { 6: olhos, 7: olhos });
  por(t, BRACO, X_BRACO_ESQ, Y_BAIXO);
  por(t, BRACO, X_BRACO_DIR, yDir);
  por(t, CABO_A, 0, 20);
  if (comExclama) por(t, EXCLAMA, 13, 0);
  return t;
}

// --- TERMINOU: os dois bracos erguidos -------------------------------------

function posePronto(y, comBrilho) {
  const t = telaVazia();
  fundo(t, CORPO);
  por(t, BRACO, X_BRACO_ESQ, y);
  por(t, BRACO, X_BRACO_DIR, y);
  por(t, CABO_A, 0, 20);
  if (comBrilho) { por(t, BRILHO, 12, 0); }
  return t;
}

// --- LIVRE: cochilando, so o cabo se mexendo -------------------------------

function poseDormindo(cabo, comZ, espiando) {
  const t = telaVazia();
  // Olho fechado: uma unica linha escura no lugar das duas do olho aberto.
  const trocas = espiando ? {} : { 6: LISA };
  fundo(t, CORPO, trocas);
  por(t, BRACO, X_BRACO_ESQ, Y_BAIXO);
  por(t, BRACO, X_BRACO_DIR, Y_BAIXO);
  por(t, cabo, 0, 20);
  if (comZ) { por(t, ZZZ, 23, 0); }
  return t;
}

// Grupos na ordem em que o firmware espera: trabalhando, acenando, pronto,
// livre. `seq` e a sequencia de batidas (indices RELATIVOS ao grupo) e `ms` o
// tempo de cada batida.
const GRUPOS = [
  {
    nome: 'trabalhando',
    ms: 200,
    poses: [
      ['clawd-trab-0.png', () => cenaDigitando(1, true)],
      ['clawd-trab-1.png', () => cenaDigitando(2, false)],
      ['clawd-trab-2.png', () => cenaDigitando(3, true)],
      ['clawd-trab-3.png', () => cenaDigitando(4, false)],
      ['clawd-trab-4.png', () => cenaDigitando(4, true)],
    ],
    // Escreve as quatro linhas, depois fica batendo com a janela cheia antes
    // de recomecar -- e o compasso da referencia, nao um loop uniforme.
    seq: [0, 0, 1, 1, 2, 2, 3, 3, 4, 3, 4, 3, 4, 4],
  },
  {
    nome: 'acenando',
    ms: 200,
    poses: [
      ['clawd-acen-0.png', () => poseAcenando(Y_ALTO, false, false)],
      ['clawd-acen-1.png', () => poseAcenando(Y_ALTO_2, false, false)],
      ['clawd-acen-2.png', () => poseAcenando(Y_ALTO, true, false)],
      ['clawd-acen-3.png', () => poseAcenando(Y_ALTO_2, false, true)],
    ],
    // Acena, acena, mostra o "!", acena, pisca. O "!" e a piscada sao raros de
    // proposito: e a raridade que faz o loop nao parecer loop.
    seq: [0, 1, 0, 1, 2, 2, 0, 1, 0, 1, 3, 0, 1, 2, 2],
  },
  {
    nome: 'pronto',
    ms: 200,
    poses: [
      ['clawd-pron-0.png', () => posePronto(Y_ALTO, false)],
      ['clawd-pron-1.png', () => posePronto(Y_ALTO_2, false)],
      ['clawd-pron-2.png', () => posePronto(Y_ALTO, true)],
    ],
    seq: [0, 1, 0, 1, 2, 2, 0, 1, 0, 0],
  },
  {
    nome: 'livre',
    ms: 400,
    poses: [
      ['clawd-livr-0.png', () => poseDormindo(CABO_A, true, false)],
      ['clawd-livr-1.png', () => poseDormindo(CABO_B, true, false)],
      ['clawd-livr-2.png', () => poseDormindo(CABO_A, false, true)],
    ],
    // Cochila devagar; de vez em quando abre o olho e volta a dormir.
    seq: [0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 2, 0, 0, 1, 1, 1],
  },
];

const POSES = GRUPOS.flatMap((g) => g.poses);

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
    gravaPNG(path.join(destino, arquivo), L, A, px);
  }

  // Tabela para copiar em screen_claude.cpp. Emitida daqui porque os offsets
  // sao consequencia da ordem dos grupos: escrever os dois lados na mao e
  // como eles saem de sincronia.
  console.error(`// gerado por tools/make_clawd.js -- ${POSES.length} quadros`);
  let base = 0;
  for (const g of GRUPOS) {
    console.error(`static const uint8_t kSeq_${g.nome}[] = {${g.seq.join(', ')}};`);
    console.error(`//   base ${base}, ${g.poses.length} poses, ${g.ms} ms por batida`);
    base += g.poses.length;
  }
  console.error(`// total de quadros: ${base}`);
}

module.exports = { POSES, GRUPOS, PALETA, GRADE_L, GRADE_A, ESCALA, telaVazia, valida };
