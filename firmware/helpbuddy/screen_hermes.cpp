#include "ui.h"

#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

void desenharHermes(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const hb::Tema& t = hb::temaHermes();
  const hb::AgentState& a = s.hermes;
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 8, 5, 2);
  }

  // O cavaleiro anima trocando de frame, parado no lugar (sem oscilacao de
  // posicao). Como desenharSprite sempre repinta as h linhas inteiras do
  // retangulo [sx, sy, kLargura, kAltura) - usando o fundo onde a mascara diz
  // que o pixel nao e visivel - o retangulo inteiro e reescrito em todo
  // quadro, mesmo quando o frame muda. Nao existe, portanto, o problema da
  // "faixa" do Claude: ali a posicao Y do sprite oscilava e uma linha coberta
  // num quadro podia ficar descoberta no proximo; aqui sx e sy sao constantes
  // entre quadros, entao nenhuma linha da tela deixa de ser pintada por causa
  // da troca de frame.
  const uint16_t periodo = hb::pulsoDoEstado(a.state);
  const int frame = periodo
      ? (int)((ms / (periodo / hermes::kNumFrames)) % hermes::kNumFrames)
      : 0;
  const int sx = (HB_LARGURA - hermes::kLargura) / 2;
  desenharSprite(tft, hermes::kFrames[frame], hermes::kMascaras[frame],
                 hermes::kLargura, hermes::kAltura, sx, 40, t.fundo);

  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);
  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 152, 4);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);

  std::string detalhe;
  if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 208, 2);

  tft.drawString(a.model.empty() ? "sem dados" : hb::truncar(a.model, 26).c_str(), 8, 236, 2);

  if (a.contextPct >= 0) {
    // Trava em [0,100]: ver hb::clampPct em format.h.
    const uint8_t ctxPct = hb::clampPct(a.contextPct);
    tft.drawString("contexto", 8, 258, 2);
    tft.drawRect(80, 258, 110, 10, t.textoFraco);
    tft.fillRect(81, 259, 108, 8, t.fundo);
    tft.fillRect(81, 259, (108 * ctxPct) / 100, 8, t.acento);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)ctxPct);
    tft.drawString(pct, 196, 258, 2);
  } else {
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("contexto indisponivel", 8, 258, 2);
  }

  char sess[24];
  snprintf(sess, sizeof(sess), "%u sessao%s", (unsigned)a.sessions,
           a.sessions == 1 ? "" : "es");
  tft.setTextPadding(HB_LARGURA - 16);
  // Zero sessoes fica em branco, igual a tela do Claude (screen_claude.cpp):
  // "0 sessoes" e ruido quando ja sabemos que nao ha nenhuma.
  tft.drawString(a.sessions ? sess : "", 8, 280, 2);
  tft.setTextPadding(0);
}

}  // namespace ui
