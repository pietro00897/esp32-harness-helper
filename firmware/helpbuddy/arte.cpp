#include "ui.h"

#include "anim_acenando.h"
#include "anim_andando.h"
#include "anim_laptop.h"
#include "anim_parado.h"
#include "anim_pronto.h"
#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

// Toda a arte dos mascotes mora aqui: os primitivos de desenho (sprite com
// mascara, animacao em grade de design) e a escolha de qual arte pertence a
// qual agente. As telas em screen_*.cpp cuidam so de layout e texto, e pedem
// o mascote por `desenharMascote` sem saber quantas artes existem.

namespace ui {

void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  // pushImage empurra os 16 bits crus para o barramento, e o ESP32 e
  // little-endian enquanto o ILI9341 le RGB565 com o byte alto primeiro. Sem
  // setSwapBytes(true) cada pixel chega com os bytes trocados: o fundo do
  // Claude (0x18A2) virava roxo (0xA218), o do Hermes (0x0895) virava verde
  // limao (0x9508), e a arte dos mascotes virava ruido colorido. Restaurado
  // para false no fim porque drawString e as barras nao passam por aqui e
  // dependem do estado padrao.
  tft.setSwapBytes(true);
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) {
      const int idx = j * w + i;
      const bool visivel = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = visivel ? px[idx] : fundo;
    }
    tft.pushImage(x, y + j, w, 1, linha);
  }
  tft.setSwapBytes(false);
}

// Reducao pela metade por amostragem simples (1 pixel a cada 2 em cada eixo).
// `idx` e o indice do pixel amostrado na resolucao ORIGINAL (linha j*2, coluna
// i*2, layout row-major w=sw) - o mesmo indice usado tanto para ler a cor
// quanto para achar o bit de mascara. `i` e `j` sao coordenadas na resolucao
// REDUZIDA e so servem para escrever em `linha[i]`. Nunca se mistura um indice
// cheio com um reduzido.
static void spriteMetade(TFT_eSPI& tft, const uint16_t* sprite, const uint8_t* mascara,
                         int sw, int sh, int x, int y, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  const int w2 = sw / 2, h2 = sh / 2;
  tft.setSwapBytes(true);
  for (int j = 0; j < h2; j++) {
    for (int i = 0; i < w2; i++) {
      const int idx = (j * 2) * sw + (i * 2);
      const bool vis = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = vis ? sprite[idx] : fundo;
    }
    tft.pushImage(x, y + j, w2, 1, linha);
  }
  tft.setSwapBytes(false);
}

void desenharAnim(TFT_eSPI& tft, const Anim& a, int quadro,
                  int x, int y, int esc, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  const int larg = palco::kLarg * esc;
  const uint8_t* q = a.celulas + (size_t)quadro * a.w * a.h;
  const int dx = a.ox - palco::kCol0;   // deslocamento do recorte dentro da caixa
  const int dy = a.oy - palco::kLin0;

  tft.setSwapBytes(true);
  for (int cl = 0; cl < palco::kAlt; cl++) {
    // A linha so muda de celula a cada `esc` linhas de tela, entao ela e
    // montada uma vez por linha de CELULA e empurrada `esc` vezes. Montar por
    // linha de tela faria 4x mais busca de paleta sem mudar um pixel.
    const int cy = cl - dy;
    int p = 0;
    for (int cc = 0; cc < palco::kLarg; cc++) {
      const int cx = cc - dx;
      uint16_t cor = fundo;
      if (cy >= 0 && cy < a.h && cx >= 0 && cx < a.w) {
        const uint8_t idx = q[cy * a.w + cx];
        if (idx) cor = a.paleta[idx];
      }
      for (int k = 0; k < esc; k++) linha[p++] = cor;
    }
    for (int k = 0; k < esc; k++) {
      tft.pushImage(x, y + cl * esc + k, larg, 1, linha);
    }
  }
  tft.setSwapBytes(false);
}

// As cinco animacoes oficiais do Clawd, uma por estado. LIVRE anda de lado e
// DESCONECTADO fica parado: sao sprites diferentes, entao os dois nao dependem
// so da palavra e da cor para se distinguirem.
static const Anim kAnimLaptop   = {clawd_laptop::kLargura, clawd_laptop::kAltura,
                                   clawd_laptop::kOrigemX, clawd_laptop::kOrigemY,
                                   clawd_laptop::kNumQuadros, clawd_laptop::kMsPorQuadro,
                                   clawd_laptop::kPaleta, clawd_laptop::kCelulas};
static const Anim kAnimAcenando = {clawd_acenando::kLargura, clawd_acenando::kAltura,
                                   clawd_acenando::kOrigemX, clawd_acenando::kOrigemY,
                                   clawd_acenando::kNumQuadros, clawd_acenando::kMsPorQuadro,
                                   clawd_acenando::kPaleta, clawd_acenando::kCelulas};
static const Anim kAnimPronto   = {clawd_pronto::kLargura, clawd_pronto::kAltura,
                                   clawd_pronto::kOrigemX, clawd_pronto::kOrigemY,
                                   clawd_pronto::kNumQuadros, clawd_pronto::kMsPorQuadro,
                                   clawd_pronto::kPaleta, clawd_pronto::kCelulas};
static const Anim kAnimAndando  = {clawd_andando::kLargura, clawd_andando::kAltura,
                                   clawd_andando::kOrigemX, clawd_andando::kOrigemY,
                                   clawd_andando::kNumQuadros, clawd_andando::kMsPorQuadro,
                                   clawd_andando::kPaleta, clawd_andando::kCelulas};
static const Anim kAnimParado   = {clawd_parado::kLargura, clawd_parado::kAltura,
                                   clawd_parado::kOrigemX, clawd_parado::kOrigemY,
                                   clawd_parado::kNumQuadros, clawd_parado::kMsPorQuadro,
                                   clawd_parado::kPaleta, clawd_parado::kCelulas};

// A caixa do palco em ui.h tem que cobrir todo recorte, senao desenharAnim
// escreve fora do buffer de linha e corta a arte. Trava na compilacao.
#define HB_CABE(ns)                                                            \
  static_assert(ns::kOrigemX >= palco::kCol0 && ns::kOrigemY >= palco::kLin0 && \
                    ns::kOrigemX + ns::kLargura <= palco::kCol0 + palco::kLarg && \
                    ns::kOrigemY + ns::kAltura <= palco::kLin0 + palco::kAlt,  \
                #ns " nao cabe na caixa do palco declarada em ui.h")
HB_CABE(clawd_laptop);
HB_CABE(clawd_acenando);
HB_CABE(clawd_pronto);
HB_CABE(clawd_andando);
HB_CABE(clawd_parado);
#undef HB_CABE

const Anim& animDoEstado(hb::State s) {
  switch (s) {
    case hb::State::WORKING:   return kAnimLaptop;
    case hb::State::NEEDS_YOU: return kAnimAcenando;
    case hb::State::DONE:      return kAnimPronto;
    case hb::State::IDLE:      return kAnimAndando;
    default:                   return kAnimParado;
  }
}

// O tempo de cada quadro vem da propria animacao oficial (12 fps no Lottie do
// laptop, 80-90 ms nos GIFs), entao nao ha tabela de batidas a manter em
// sincronia com a arte: o ritmo e o que a Anthropic desenhou.
int quadroDoEstado(hb::State s, uint32_t ms) {
  const Anim& a = animDoEstado(s);
  if (a.nQuadros <= 1) return 0;
  return (int)((ms / a.msPorQuadro) % a.nQuadros);
}

// A arte sai do `id`, nao da posicao na lista: reordenar os agentes no daemon
// nao pode trocar os mascotes de lugar. Harness sem arte propria cai no
// distintivo generico, que funciona para qualquer nome.
Arte arteDoAgente(const std::string& id) {
  if (id == "claude") return Arte::CLAWD;
  if (id == "hermes") return Arte::CAVALEIRO;
  return Arte::GENERICO;
}

int larguraMascote(const std::string& id, int esc) {
  switch (arteDoAgente(id)) {
    case Arte::CLAWD:     return palco::kLarg * esc;          // 136 a esc 4
    case Arte::CAVALEIRO: return hermes::kLargura * esc / 4;  // 112 a esc 4
    default:              return kLadoDistintivo * esc / 4;   // 112 a esc 4
  }
}

// Distintivo das harness sem mascote: um disco na cor de acento com a inicial
// do agente, cercado por um anel na cor do estado. Nao e' um mascote -- e um
// lugar honesto para um agente que o firmware nao conhece, em vez de emprestar
// o Clawd ou o cavaleiro e dizer que aquilo e outra coisa.
static void desenharDistintivo(TFT_eSPI& tft, const hb::AgentState& a,
                               int x, int y, int lado, const hb::Tema& t) {
  const int r = lado / 2;
  const int cx = x + r, cy = y + r;
  tft.fillRect(x, y, lado, lado, t.fundo);
  tft.fillCircle(cx, cy, r - 4, t.acento);
  // O anel usa a cor do estado: e o mesmo codigo de cor do rotulo escrito
  // logo abaixo, entao o distintivo tambem comunica estado, nao so identidade.
  tft.drawCircle(cx, cy, r - 1, hb::corDeEstado(a.state));
  tft.drawCircle(cx, cy, r - 2, hb::corDeEstado(a.state));

  const std::string& fonte = a.nome.empty() ? a.id : a.nome;
  char inicial[2] = {fonte.empty() ? '?' : fonte[0], 0};
  if (inicial[0] >= 'a' && inicial[0] <= 'z') inicial[0] -= 32;
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(t.fundo, t.acento);
  tft.setTextSize(lado >= 80 ? 2 : 1);
  tft.drawString(inicial, cx, cy, 4);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
}

void desenharMascote(TFT_eSPI& tft, const hb::AgentState& a, uint32_t ms,
                     int x, int y, int esc, const hb::Tema& t) {
  switch (arteDoAgente(a.id)) {
    case Arte::CLAWD:
      desenharAnim(tft, animDoEstado(a.state), quadroDoEstado(a.state, ms),
                   x, y, esc, t.fundo);
      break;
    case Arte::CAVALEIRO: {
      // O cavaleiro nao tem pose por estado (so o ciclo de 8 quadros), entao
      // o pulso do estado define o ritmo da animacao em vez da pose.
      const uint16_t periodo = hb::pulsoDoEstado(a.state);
      const int frame = periodo
          ? (int)((ms / (periodo / hermes::kNumFrames)) % hermes::kNumFrames)
          : 0;
      if (esc >= 4) {
        desenharSprite(tft, hermes::kFrames[frame], hermes::kMascaras[frame],
                       hermes::kLargura, hermes::kAltura, x, y, t.fundo);
      } else {
        spriteMetade(tft, hermes::kFrames[frame], hermes::kMascaras[frame],
                     hermes::kLargura, hermes::kAltura, x, y, t.fundo);
      }
      break;
    }
    default:
      desenharDistintivo(tft, a, x, y, kLadoDistintivo * esc / 4, t);
      break;
  }
}

}  // namespace ui
