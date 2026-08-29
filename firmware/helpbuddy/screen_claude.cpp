#include "ui.h"

#include <math.h>

#include "assets_clawd.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) {
      const int idx = j * w + i;
      const bool visivel = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = visivel ? px[idx] : fundo;
    }
    tft.pushImage(x, y + j, w, 1, linha);
  }
}

// Indice do sprite do Clawd conforme o estado.
static int poseDoEstado(hb::State s) {
  switch (s) {
    case hb::State::WORKING:   return 0;
    case hb::State::NEEDS_YOU: return 1;
    case hb::State::DONE:      return 2;
    default:                   return 3;
  }
}

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const hb::Tema& t = hb::temaClaude();
  const hb::AgentState& a = s.claude;
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 8, 5, 2);
  }

  // Mascote: oscila 2 px em senoide enquanto o estado tem pulso.
  const uint16_t periodo = hb::pulsoDoEstado(a.state);
  const int desloc = periodo ? (int)(2.0f * sinf(6.2831f * (ms % periodo) / periodo)) : 0;
  const int sx = (HB_LARGURA - clawd::kLargura) / 2;
  desenharSprite(tft, clawd::kFrames[poseDoEstado(a.state)],
                 clawd::kMascaras[poseDoEstado(a.state)],
                 clawd::kLargura, clawd::kAltura, sx, 40 + desloc, t.fundo);

  // Estado e cronometro.
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);
  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 152, 4);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);

  // Detalhe: ferramenta e projeto, ou a mensagem quando ele te chama.
  std::string detalhe;
  if (a.state == hb::State::NEEDS_YOU && !a.message.empty()) {
    detalhe = hb::truncar(a.message, 32);
  } else if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 208, 2);

  char sess[24];
  snprintf(sess, sizeof(sess), "%u sessao%s", (unsigned)a.sessions,
           a.sessions == 1 ? "" : "es");
  tft.drawString(a.sessions ? sess : "", 8, 226, 2);

  // Barra da janela de 5h. Esmaece quando o dado esta velho (>5 min).
  if (a.usage.presente) {
    const bool velho = (agoraEpoch > a.usage.coletadoEm + 300);
    const uint16_t corBarra = velho ? t.textoFraco : t.acento;
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.drawString("5h", 8, 250, 2);
    tft.drawRect(30, 250, 160, 12, t.textoFraco);
    tft.fillRect(31, 251, 158, 10, t.fundo);
    tft.fillRect(31, 251, (158 * a.usage.sessionPct) / 100, 10, corBarra);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)a.usage.sessionPct);
    tft.drawString(pct, 196, 250, 2);

    const int64_t faltam = (int64_t)a.usage.resetsAt - (int64_t)agoraEpoch;
    tft.drawString(("reseta em " + hb::contagemRegressiva(faltam)).c_str(), 8, 266, 2);
  } else {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("uso indisponivel", 8, 250, 2);
    tft.drawString("", 8, 266, 2);
  }

  // Contexto e modelo.
  if (a.contextPct >= 0) {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.drawString("ctx", 8, 284, 2);
    tft.drawRect(30, 284, 100, 8, t.textoFraco);
    tft.fillRect(31, 285, 98, 6, t.fundo);
    tft.fillRect(31, 285, (98 * a.contextPct) / 100, 6, t.texto);
  }
  tft.setTextPadding(HB_LARGURA - 16);
  tft.drawString(a.model.c_str(), 8, 298, 2);
  tft.setTextPadding(0);
}

}  // namespace ui
