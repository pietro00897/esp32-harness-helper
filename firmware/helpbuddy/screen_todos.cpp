#include "ui.h"

#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

// 2 px por celula na tela "Todos": o palco (34 x 30) vira 68 x 60 px, metade
// do tamanho da tela individual.
static const int kEscTodos = 2;

// Altura minima de cartao para cada extra caber sem encostar no de baixo.
// Com 2 agentes o cartao tem 160 px e cabe tudo; com 4 ele cai para 80 e
// sobra so o essencial (nome, estado, cronometro).
static const int kAlturaComDetalhe = 120;
static const int kAlturaComBarra = 100;

// Um cartao compacto. `altura` varia com quantos agentes existem, entao o que
// cabe dentro dele tambem varia - e por isso o cartao pergunta a altura antes
// de desenhar cada extra, em vez de assumir dois agentes como antes.
static void cartao(TFT_eSPI& tft, const hb::AgentState& a, const hb::Tema& t,
                   int y0, int altura, uint32_t agoraEpoch, uint32_t ms,
                   bool completo) {
  if (completo) {
    tft.fillRect(0, y0, HB_LARGURA, altura, t.fundo);
    tft.fillRect(0, y0, HB_LARGURA, 20, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.setTextDatum(TL_DATUM);
    tft.setTextPadding(0);
    tft.drawString(
        hb::truncar(a.nome.empty() ? std::string(t.nome) : a.nome, 16).c_str(),
        6, y0 + 2, 2);
  }

  const int largSprite = larguraMascote(a.id, kEscTodos);
  desenharMascote(tft, a, ms, 6, y0 + 24, kEscTodos, t);

  const int tx = 6 + largSprite + 8;
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - tx - 6);

  tft.setTextColor(hb::corDeEstado(a.state), t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), tx, y0 + 24, 2);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), tx, y0 + 44, 4);

  if (altura >= kAlturaComDetalhe) {
    tft.setTextColor(t.textoFraco, t.fundo);
    std::string det = a.tool.empty() ? hb::truncar(a.model, 16)
                                     : hb::truncar(a.tool, 16);
    tft.drawString(det.c_str(), tx, y0 + 74, 2);
  }

  // A barra de uso so existe quando a.usage.presente. Quando o dado some (ou
  // nunca chegou), a faixa onde ela iria precisa ser repintada com o fundo do
  // cartao - senao uma barra de uma rodada anterior fica presa na tela para
  // sempre.
  if (altura >= kAlturaComBarra) {
    const int yBarra = y0 + altura - 26;
    const int kLarguraPct = 34;
    if (a.usage.presente) {
      const uint8_t pctVal = hb::clampPct(a.usage.sessionPct);
      tft.drawRect(tx, yBarra, 110, 10, t.textoFraco);
      tft.fillRect(tx + 1, yBarra + 1, 108, 8, t.fundo);
      tft.fillRect(tx + 1, yBarra + 1, (108 * pctVal) / 100, 8, t.acento);
      char pct[8];
      snprintf(pct, sizeof(pct), "%u%%", (unsigned)pctVal);
      tft.setTextColor(t.textoFraco, t.fundo);
      tft.setTextPadding(kLarguraPct);
      tft.drawString(pct, tx + 116, yBarra - 1, 1);
    } else {
      tft.fillRect(tx, yBarra - 1, HB_LARGURA - tx - 6, 12, t.fundo);
      if (a.tokens > 0) {
        tft.setTextColor(t.textoFraco, t.fundo);
        tft.setTextPadding(HB_LARGURA - tx - 6);
        tft.drawString(("tokens " + hb::tokensCurto(a.tokens)).c_str(),
                       tx, yBarra - 1, 1);
      }
    }
  }
  tft.setTextPadding(0);
}

void desenharTodos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo) {
  if (s.n == 0) return;

  // A divisao inteira sobra pixels no fim (320/3 = 106, restam 2). O ultimo
  // cartao fica com a sobra em vez de deixar uma faixa sem dono no rodape,
  // onde ficava a cor do wipe de transicao.
  const int altura = HB_ALTURA / s.n;
  for (uint8_t i = 0; i < s.n; i++) {
    const int y0 = i * altura;
    const int h = (i == s.n - 1) ? (HB_ALTURA - y0) : altura;
    cartao(tft, s.agentes[i], hb::temaDoAgente(s.agentes[i].id, i),
           y0, h, agoraEpoch, ms, completo);
    if (completo && i > 0) {
      tft.drawFastHLine(0, y0, HB_LARGURA, hb::temaDoAgente(s.agentes[i].id, i).acento);
    }
  }
}

}  // namespace ui
