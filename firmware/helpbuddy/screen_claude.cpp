#include "ui.h"

#include "anim_acenando.h"
#include "anim_andando.h"
#include "anim_laptop.h"
#include "anim_parado.h"
#include "anim_pronto.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

// 4 px por celula: a caixa do palco (34 x 30) ocupa 136 x 120 px. Comeca em
// y=28, logo abaixo da faixa do titulo, e termina em 148 - o rotulo de estado
// comeca em 154.
static const int kEscMascote = 4;
static const int kTopoMascote = 28;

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

// As cinco animacoes oficiais, uma por estado. LIVRE anda de lado e
// DESCONECTADO fica parado: sao sprites diferentes agora, entao os dois nao
// dependem mais so da palavra e da cor para se distinguirem.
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
// laptop, 80-90 ms nos GIFs), entao nao ha mais tabela de batidas a manter em
// sincronia com a arte: o ritmo e o que a Anthropic desenhou.
int quadroDoEstado(hb::State s, uint32_t ms) {
  const Anim& a = animDoEstado(s);
  if (a.nQuadros <= 1) return 0;
  return (int)((ms / a.msPorQuadro) % a.nQuadros);
}

// Faixa do titulo: nome do agente a esquerda, modelo a direita. O modelo saiu
// do rodape (onde disputava espaco com a barra de contexto e com os pontos de
// pagina, e ficava ilegivel) para ca, que e onde informacao de identidade
// pertence. Redesenhada em todo quadro, nao so quando `completo`: o modelo
// muda sem que a tela seja repintada inteira.
void faixaTitulo(TFT_eSPI& tft, const hb::Tema& t, const std::string& modelo) {
  tft.setTextColor(t.fundo, t.acento);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(0);
  tft.drawString(t.nome, 8, 5, 2);
  tft.setTextDatum(TR_DATUM);
  tft.setTextPadding(120);
  tft.drawString(hb::truncar(modelo, 16).c_str(), 232, 5, 2);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(0);
}

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const hb::Tema& t = hb::temaClaude();
  const hb::AgentState& a = s.claude;
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
  }
  faixaTitulo(tft, t, a.model);

  // Mascote: 34 x 30 celulas do palco a 4 px por celula = 136 x 120 px,
  // centrado na largura e comecando em y=28. desenharAnim pinta a caixa
  // inteira em todo quadro, entao nao ha faixa a limpar na mao.
  desenharAnim(tft, animDoEstado(a.state), quadroDoEstado(a.state, ms),
               (HB_LARGURA - palco::kLarg * kEscMascote) / 2, kTopoMascote,
               kEscMascote, t.fundo);

  // Verticais medidas, nao chutadas: fonte 4 = 26 px, fonte 2 = 16 px. Cada
  // linha abaixo declara a faixa que ocupa, e nenhuma encosta na seguinte -
  // era exatamente esse encosto (barra de contexto em 284-291 colada no
  // modelo em 292) que embolava o texto na tela real.
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);

  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 154, 4);   // 154-180

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 184, 4);  // 184-210

  // Detalhe: ferramenta e projeto, ou a mensagem quando ele te chama.
  std::string detalhe;
  if (a.state == hb::State::NEEDS_YOU && !a.message.empty()) {
    detalhe = hb::truncar(a.message, 30);
  } else if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 216, 2);               // 216-232

  // Sessoes e contexto na mesma linha. O contexto era uma barra propria no
  // rodape; virou numero porque a barra que importa nesta tela e a de 5 h, e
  // duas barras empilhadas nao cabiam legiveis no que sobra da altura.
  // O plural sai de "sess" + "ao"/"oes": a versao anterior concatenava "es"
  // em "sessao" e escrevia "sessaoes" na tela.
  char linhaSess[40];
  linhaSess[0] = 0;
  int n = 0;
  if (a.sessions) {
    n = snprintf(linhaSess, sizeof(linhaSess), "%u sess%s", (unsigned)a.sessions,
                 a.sessions == 1 ? "ao" : "oes");
    if (n < 0 || n >= (int)sizeof(linhaSess)) n = (int)sizeof(linhaSess) - 1;
  }
  if (a.contextPct >= 0) {
    snprintf(linhaSess + n, sizeof(linhaSess) - n, "%sctx %u%%",
             n ? " . " : "", (unsigned)hb::clampPct(a.contextPct));
  }
  tft.drawString(linhaSess, 8, 236, 2);                     // 236-252

  // Barra da janela de 5h. Esmaece quando o dado esta velho (>5 min).
  if (a.usage.presente) {
    const bool velho = (agoraEpoch > a.usage.coletadoEm + 300);
    const uint16_t corBarra = velho ? t.textoFraco : t.acento;
    // Trava em [0,100]: o daemon ainda nao existe, e um valor invalido
    // pintaria uma barra mais larga que o proprio contorno.
    const uint8_t sessionPct = hb::clampPct(a.usage.sessionPct);
    tft.setTextColor(t.textoFraco, t.fundo);
    // Padding igual ao vao ate a barra (8 a 40): sem isto "5h" ficava
    // espremido contra o contorno, sem respiro nenhum entre letra e retangulo.
    tft.setTextPadding(32);
    tft.drawString("5h", 8, 260, 2);                        // 260-276
    tft.drawRect(40, 260, 144, 16, t.textoFraco);
    tft.fillRect(41, 261, 142, 14, t.fundo);
    tft.fillRect(41, 261, (142 * sessionPct) / 100, 14, corBarra);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)sessionPct);
    tft.setTextPadding(44);
    tft.drawString(pct, 190, 260, 2);

    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString(("reseta em " + hb::contagemRegressiva(
                        (int64_t)a.usage.resetsAt - (int64_t)agoraEpoch)).c_str(),
                   8, 282, 2);                              // 282-298
  } else {
    // fillRect explicito sobre a faixa inteira do bloco de uso (rotulo,
    // barra e contagem), em vez de drawString("") com padding chutado.
    tft.fillRect(8, 260, HB_LARGURA - 16, 38, t.fundo);
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("uso indisponivel", 8, 260, 2);
  }
  tft.setTextPadding(0);
}

}  // namespace ui
