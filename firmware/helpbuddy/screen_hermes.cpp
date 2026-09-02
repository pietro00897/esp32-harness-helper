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
  }
  // Modelo na faixa do titulo, igual a tela do Claude: era uma linha solta em
  // y=236, no meio do bloco de dados, sem relacao visual com nada em volta.
  faixaTitulo(tft, t, a.model.empty() ? std::string("sem dados") : a.model);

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

  // Mesmas verticais da tela do Claude, de proposito: passar de uma para a
  // outra com um swipe nao deve mover o rotulo de estado nem o cronometro.
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);

  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 150, 4);   // 150-176

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);  // 180-206

  std::string detalhe;
  if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 214, 2);               // 214-230

  if (a.contextPct >= 0) {
    // Trava em [0,100]: ver hb::clampPct em format.h.
    const uint8_t ctxPct = hb::clampPct(a.contextPct);
    tft.setTextPadding(0);
    tft.drawString("contexto", 8, 240, 2);                  // 240-256
    tft.drawRect(76, 240, 108, 16, t.textoFraco);
    tft.fillRect(77, 241, 106, 14, t.fundo);
    tft.fillRect(77, 241, (106 * ctxPct) / 100, 14, t.acento);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)ctxPct);
    tft.setTextPadding(44);
    tft.drawString(pct, 190, 240, 2);
  } else if (a.tokens > 0) {
    // O Hermes nao expoe janela de contexto (ver hermes.js), so o total
    // acumulado de tokens da sessao -- menos preciso que um percentual, mas
    // real, ao contrario de "contexto indisponivel" ocupando a mesma linha
    // sem dizer nada.
    tft.fillRect(8, 240, HB_LARGURA - 16, 16, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString(("tokens " + hb::tokensCurto(a.tokens)).c_str(), 8, 240, 2);
  } else {
    tft.fillRect(8, 240, HB_LARGURA - 16, 16, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("sem dados de uso", 8, 240, 2);
  }

  // Plural por sufixo em "sess", nao por concatenar "es" em "sessao" - era
  // isso que escrevia "sessaoes" na tela.
  char sess[24];
  snprintf(sess, sizeof(sess), "%u sess%s", (unsigned)a.sessions,
           a.sessions == 1 ? "ao" : "oes");
  tft.setTextPadding(HB_LARGURA - 16);
  // Zero sessoes fica em branco, igual a tela do Claude (screen_claude.cpp):
  // "0 sessoes" e ruido quando ja sabemos que nao ha nenhuma.
  tft.drawString(a.sessions ? sess : "", 8, 266, 2);         // 266-282
  tft.setTextPadding(0);
}

}  // namespace ui
