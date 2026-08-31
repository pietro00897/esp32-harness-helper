// firmware/tools/make_clawd.js
// Desenha o mascote do Claude Code em quatro poses e grava os PNGs em
// assets_src/clawd/.
//
// A referencia e o boneco do estado vazio ("No sessions found") do Claude Code,
// nao o caranguejo: um corpo retangular de cantos chanfrados, dois olhos que
// mudam de posicao conforme o estado, duas maos soltas ao lado do corpo (nao
// presas por bracos), quatro pernas curtas e um cabo cinza saindo por tras,
// arrastando para a esquerda. A ilustracao original e montada inteira de
// retangulos - por isso aqui nao ha nenhuma curva nem diagonal.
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
  'g': [0x6b, 0x63, 0x5c, 0xff],  // cinza do cabo
  'G': [0x39, 0x35, 0x30, 0xff],  // cinza escuro: plugue na ponta do cabo
};

// ---------------------------------------------------------------------------
// Corpo comum. As quatro poses partem exatamente destas linhas: mesmo bloco,
// mesmas proporcoes, mesmas pernas. So os olhos, as maos e o cabo mudam.
//
// O bloco ocupa as linhas 5-20 e as colunas 5-22: 16 x 18 celulas, 64 x 72 px
// depois da ampliacao, quase quadrado como na referencia. Os cantos sao
// chanfrados recuando duas colunas na primeira e na ultima linha e uma coluna
// na segunda e na penultima -- e assim que um retangulo vira um retangulo
// "arredondado" sem nenhuma curva. As linhas 21-22 sao as quatro pernas, e as
// colunas 0-4 das linhas 21-22 ficam livres para o cabo passar.
//
// A altura foi escolhida para o boneco encher a caixa de 100 px: com o corpo
// mais baixo sobravam 36 px mortos no topo do sprite e ele aparecia afundado
// no meio da tela, longe da faixa do titulo.
// ---------------------------------------------------------------------------
//
// colunas:      0         1         2
//               0123456789012345678901234567

// Linha cheia do corpo, sem olhos. Usada por si so e como base das variantes.
const LISA = '.....#oooooooooooooooo#.....';
// Olhos normais: dois blocos de 3 colunas, em 9-11 e 16-18.
const OLHOS = '.....#oooeeeooooeeeooo#.....';
// Olhos arregalados: os mesmos blocos com 4 colunas, em 8-11 e 16-19. E o
// unico recurso que sobra para mudar a expressao num corpo feito so de
// retangulos -- na ilustracao original a expressao vem justamente de mover e
// redimensionar os olhos, nao de sobrancelha nem de boca.
const OLHOS_LARGOS = '.....#ooeeeeooooeeeeoo#.....';

const CORPO = {
   5: '.......##############.......',  // topo: canto chanfrado em 2 colunas
   6: '......#llllllllllllll#......',
   7: '.....#llllllllllllllll#.....',
   8: '.....#oooooooooooooooo#.....',
   9: OLHOS,   // as poses movem os olhos trocando estas
  10: OLHOS,   // duas linhas e a 8 / a 11
  11: LISA,
  12: LISA,
  13: LISA,
  14: LISA,
  15: LISA,
  16: LISA,
  17: LISA,
  18: '.....#mmmmmmmmmmmmmmmm#.....',
  19: '......#mmmmmmmmmmmmmm#......',
  20: '.......##############.......',
  21: '........mm..mm.mm..mm.......',  // quatro pernas
  22: '........##..##.##..##.......',
};

// Mao: um retangulo solto de 3x3, sem braco que a ligue ao corpo. Na
// ilustracao original as maos flutuam mesmo ao lado do tronco, e e disso que
// vem a leitura de "boneco montado de pecas" em vez de "bicho".
const MAO = [
  'ooo',
  'ooo',
  'mmm',
];

const X_MAO_ESQ = 1;
const X_MAO_DIR = 24;
const Y_MAO_BAIXO = 13;  // descansando, na altura do quadril
const Y_MAO_ALTO = 4;    // erguida acima do ombro (topo do corpo e a linha 5)

// Cabo cinza saindo por tras do corpo e arrastando para a esquerda, com o
// plugue escuro na ponta. Duas formas: reta e ondulada. Alternar entre elas de
// uma pose para outra e o que da o meneio sutil do cabo na referencia.
const CABO_RETO = ['Ggggg'];             // em y=21, colunas 0-4
const CABO_ONDA = ['....g', 'Gggg.'];    // em y=20, sobe uma linha antes do plugue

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

// As duas maos de uma vez, cada uma na sua altura. Nao ha braco a desenhar:
// as maos sao pecas soltas (ver MAO).
function maos(tela, yEsq, yDir) {
  por(tela, MAO, X_MAO_ESQ, yEsq);
  por(tela, MAO, X_MAO_DIR, yDir);
}

// ---------------------------------------------------------------------------
// As quatro poses
// ---------------------------------------------------------------------------

// WORKING: olhos descidos uma linha, olhando para o que ele esta fazendo, e as
// maos em alturas diferentes -- o meio de uma digitada alternada. Cabo reto.
function poseTrabalhando() {
  const t = telaVazia();
  corpo(t, { 9: LISA, 10: OLHOS, 11: OLHOS });
  maos(t, 9, Y_MAO_BAIXO);
  por(t, CABO_RETO, 0, 21);
  return t;
}

// NEEDS_YOU: olhos arregalados e uma mao erguida acima do ombro, acenando; a
// outra descansa. Cabo ondulado, para o quadro nao ficar parado enquanto ele
// chama.
function poseAcenando() {
  const t = telaVazia();
  corpo(t, { 9: OLHOS_LARGOS, 10: OLHOS_LARGOS });
  maos(t, Y_MAO_BAIXO, Y_MAO_ALTO);
  por(t, CABO_ONDA, 0, 20);
  return t;
}

// DONE: olhos subidos uma linha (olhar para cima le como alivio) e as duas
// maos erguidas simetricamente. Cabo reto.
function posePronto() {
  const t = telaVazia();
  corpo(t, { 8: OLHOS, 9: OLHOS, 10: LISA });
  maos(t, Y_MAO_ALTO, Y_MAO_ALTO);
  por(t, CABO_RETO, 0, 21);
  return t;
}

// IDLE: olhos fechados -- uma unica linha escura em vez das duas do olho
// aberto -- maos caidas, cabo largado e dois "z" subindo.
function poseDormindo() {
  const t = telaVazia();
  corpo(t, { 9: LISA, 10: OLHOS });
  maos(t, Y_MAO_BAIXO, Y_MAO_BAIXO);
  por(t, CABO_ONDA, 0, 20);
  por(t, ZZZ, 23, 0);
  por(t, ZZZ, 17, 2);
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
