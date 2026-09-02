#include "ui.h"

#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

// 2 px por celula na tela dupla: o palco (34 x 30) vira 68 x 60 px, metade do
// tamanho da tela individual.
static const int kEscAmbos = 2;

// O cartao desenha fundo, titulo, texto e barra -- NAO o mascote. Quem chama
// desenha o sprite depois, porque os dois agentes estao em formatos
// diferentes: o Clawd ja e grade de design com paleta, o cavaleiro do Hermes
// ainda e RGB565 com mascara. `largSprite` e a largura em px reservada a
// esquerda para ele, e so serve para saber onde o texto comeca.
static void cartao(TFT_eSPI& tft, const hb::Tema& t, const hb::AgentState& a,
                   int largSprite, int y0, int altura, uint32_t agoraEpoch,
                   bool completo) {
  if (completo) {
    tft.fillRect(0, y0, HB_LARGURA, altura, t.fundo);
    tft.fillRect(0, y0, HB_LARGURA, 20, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 6, y0 + 2, 2);
  }

  const int tx = 6 + largSprite + 8;
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - tx - 6);
  tft.setTextColor(hb::corDeEstado(a.state), t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), tx, y0 + 34, 2);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), tx, y0 + 56, 4);

  tft.setTextColor(t.textoFraco, t.fundo);
  std::string det = a.tool.empty() ? hb::truncar(a.model, 16)
                                   : hb::truncar(a.tool + " . " + a.project, 16);
  tft.drawString(det.c_str(), tx, y0 + 86, 2);

  // A barra de uso so existe quando a.usage.presente. Quando o dado
  // desaparece (ou nunca chegou), a regiao onde ela iria (bar + percentual)
  // precisa ser repintada com o fundo do cartao - senao uma barra ou um
  // numero de uma rodada anterior fica preso na tela para sempre.
  const int kLarguraPct = 34;
  if (a.usage.presente) {
    // Trava em [0,100]: ver hb::clampPct em format.h.
    const uint8_t pctVal = hb::clampPct(a.usage.sessionPct);
    tft.drawRect(tx, y0 + 108, 110, 10, t.textoFraco);
    tft.fillRect(tx + 1, y0 + 109, 108, 8, t.fundo);
    tft.fillRect(tx + 1, y0 + 109, (108 * pctVal) / 100, 8, t.acento);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)pctVal);
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(kLarguraPct);
    tft.drawString(pct, tx + 116, y0 + 107, 1);
  } else {
    tft.fillRect(tx, y0 + 108, 110, 10, t.fundo);
    tft.fillRect(tx + 116, y0 + 107, kLarguraPct, 10, t.fundo);
  }
  tft.setTextPadding(0);
}

// Reducao pela metade do sprite do Hermes, por amostragem simples (pega 1 a
// cada 2 pixels em cada eixo). `idx` e o indice do pixel amostrado na
// resolucao ORIGINAL (linha j*2, coluna i*2, layout row-major w=sw) - o mesmo
// indice usado tanto para ler a cor quanto para achar o bit de mascara. `i` e
// `j` sao coordenadas na resolucao REDUZIDA e so servem para escrever em
// `linha[i]`. Nunca se mistura um indice cheio com um reduzido.
//
// So o Hermes passa por aqui: o Clawd usa desenharAnim, que amplia a grade de
// design no fator que quiser e nao precisa reduzir nada.
static void spriteMetade(TFT_eSPI& tft, const uint16_t* sprite, const uint8_t* mascara,
                         int sw, int sh, int x, int y, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  const int w2 = sw / 2, h2 = sh / 2;
  // Mesmo motivo de desenharSprite: sem setSwapBytes(true) o pushImage entrega
  // os bytes na ordem do ESP32 e o ILI9341 le trocado.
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

void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const int largClawd = palco::kLarg * kEscAmbos;   // 68
  const int largHermes = hermes::kLargura / 2;      // 56

  // Cartao do Claude: 0..146.
  cartao(tft, hb::temaClaude(), s.claude, largClawd, 0, 147, agoraEpoch, completo);
  // Mesma animacao e mesmo quadro da tela individual do Claude - antes o
  // indice era fixo em 0, e um Claude LIVRE aparecia com a pose de
  // TRABALHANDO ao lado do rotulo errado.
  desenharAnim(tft, animDoEstado(s.claude.state), quadroDoEstado(s.claude.state, ms),
               6, 26, kEscAmbos, hb::temaClaude().fundo);

  if (completo) tft.drawFastHLine(0, 147, HB_LARGURA, hb::temaHermes().acento);

  // Altura 172, nao 147: o segundo cartao vai de 148 ate 319 e fecha a tela.
  // Com 147 ele terminava em 294 e as linhas 295-319 nao eram pintadas por
  // ninguem - sobrava a cor do wipe de transicao, que aparecia como uma faixa
  // coral solida no rodape, so nesta tela.
  cartao(tft, hb::temaHermes(), s.hermes, largHermes, 148, HB_ALTURA - 148,
         agoraEpoch, completo);
  // Hermes nao tem poses por estado (so o ciclo de 8 quadros de animacao, ver
  // desenharHermes), entao o quadro 0 fixo aqui e intencional: nao ha "pose
  // errada" possivel para ele nesta tela.
  spriteMetade(tft, hermes::kFrames[0], hermes::kMascaras[0],
               hermes::kLargura, hermes::kAltura, 6, 148 + 26, hb::temaHermes().fundo);
}

}  // namespace ui
