#include "ui.h"

#include "assets_clawd.h"
#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

static void cartao(TFT_eSPI& tft, const hb::Tema& t, const hb::AgentState& a,
                   const uint16_t* sprite, const uint8_t* mascara, int sw, int sh,
                   int y0, int altura, uint32_t agoraEpoch, bool completo) {
  if (completo) {
    tft.fillRect(0, y0, HB_LARGURA, altura, t.fundo);
    tft.fillRect(0, y0, HB_LARGURA, 20, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 6, y0 + 2, 2);
  }

  // Mascote reduzido pela metade, por amostragem simples (pega 1 a cada 2
  // pixels em cada eixo). `idx` e o indice do pixel amostrado na resolucao
  // ORIGINAL do sprite (linha j*2, coluna i*2, layout row-major w=sw) - o
  // mesmo indice usado tanto para ler o pixel de cor em `sprite[idx]` quanto
  // para achar o bit de mascara correspondente, exatamente como
  // desenharSprite faz para o indice cheio (j*sw+i) sem amostragem. `i` e `j`
  // por outro lado sao coordenadas na resolucao REDUZIDA (0..w2, 0..h2) e so
  // servem para escrever em `linha[i]` e para contar quantas linhas reduzidas
  // já foram emitidas. Nunca se mistura um indice cheio com um indice
  // reduzido no mesmo lugar: a leitura (sprite/mascara) usa sempre `idx`
  // (cheio), a escrita (linha/pushImage) usa sempre `i`/`j` (reduzido).
  static uint16_t linha[HB_LARGURA];
  const int w2 = sw / 2, h2 = sh / 2;
  // Mesmo motivo de desenharSprite (screen_claude.cpp): sem setSwapBytes(true)
  // o pushImage entrega os bytes na ordem do ESP32 e o ILI9341 le trocado.
  tft.setSwapBytes(true);
  for (int j = 0; j < h2; j++) {
    for (int i = 0; i < w2; i++) {
      const int idx = (j * 2) * sw + (i * 2);
      const bool vis = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = vis ? sprite[idx] : t.fundo;
    }
    tft.pushImage(6, y0 + 26 + j, w2, 1, linha);
  }
  tft.setSwapBytes(false);

  const int tx = 6 + w2 + 8;
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - tx - 6);
  tft.setTextColor(hb::corDeEstado(a.state), t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), tx, y0 + 34, 2);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), tx, y0 + 56, 4);

  tft.setTextColor(t.textoFraco, t.fundo);
  std::string det = a.tool.empty() ? hb::truncar(a.model, 18)
                                   : hb::truncar(a.tool + " . " + a.project, 18);
  tft.drawString(det.c_str(), tx, y0 + 86, 2);

  // A barra de uso so existe quando a.usage.presente. Quando o dado
  // desaparece (ou nunca chegou), a regiao onde ela iria precisa ser
  // repintada com o fundo do cartao - senao uma barra de uma rodada anterior
  // fica presa na tela para sempre (o mesmo bug do Task 9 achado 1, agora no
  // cartao duplo em vez da tela do Claude).
  if (a.usage.presente) {
    // Trava em [0,100]: ver hb::clampPct em format.h.
    tft.drawRect(tx, y0 + 108, 120, 10, t.textoFraco);
    tft.fillRect(tx + 1, y0 + 109, 118, 8, t.fundo);
    tft.fillRect(tx + 1, y0 + 109, (118 * hb::clampPct(a.usage.sessionPct)) / 100, 8, t.acento);
  } else {
    tft.fillRect(tx, y0 + 108, 120, 10, t.fundo);
  }
  tft.setTextPadding(0);
}

void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo) {
  (void)ms;
  // Clawd precisa da mesma pose que a tela individual do Claude (ver
  // poseDoEstado em ui.h/screen_claude.cpp) - antes o indice 0 era fixo,
  // sempre a pose de TRABALHANDO (martelando), entao um Claude LIVRE ou
  // SEM CONEXAO aparecia martelando ao lado do rotulo errado.
  const int poseClaude = poseDoEstado(s.claude.state);
  cartao(tft, hb::temaClaude(), s.claude, clawd::kFrames[poseClaude],
         clawd::kMascaras[poseClaude], clawd::kLargura, clawd::kAltura, 0, 147,
         agoraEpoch, completo);
  if (completo) tft.drawFastHLine(0, 147, HB_LARGURA, hb::temaHermes().acento);
  // Hermes nao tem poses por estado (so o ciclo de 8 frames de animacao, ver
  // desenharHermes), entao o frame 0 fixo aqui e intencional, nao o mesmo
  // bug do Clawd: nao ha "pose errada" possivel para ele nesta tela.
  //
  // Altura 172, nao 147: o segundo cartao vai de 148 ate 319 e fecha a tela.
  // Com 147 ele terminava em 294 e as linhas 295-319 nao eram pintadas por
  // ninguem - sobrava a cor do wipe de transicao, que aparecia como uma faixa
  // coral solida no rodape, so nesta tela.
  cartao(tft, hb::temaHermes(), s.hermes, hermes::kFrames[0], hermes::kMascaras[0],
         hermes::kLargura, hermes::kAltura, 148, HB_ALTURA - 148, agoraEpoch,
         completo);
}

}  // namespace ui
