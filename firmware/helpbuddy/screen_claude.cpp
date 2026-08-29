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

// Indice do sprite do Clawd conforme o estado. Declarado em ui.h: tambem
// usado por screen_both.cpp para a tela dupla mostrar a mesma pose.
int poseDoEstado(hb::State s) {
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

  // Mascote: oscila em senoide enquanto o estado tem pulso. Amplitude maxima
  // em pixels - usada tanto no calculo do deslocamento quanto para saber a
  // faixa constante de linhas que precisa ser repintada a cada frame (ver
  // comentario abaixo). Se a amplitude ou a altura do sprite mudarem, a
  // faixa se ajusta sozinha porque e calculada a partir destas mesmas
  // constantes.
  const int kAmplitudeMascote = 2;
  const uint16_t periodo = hb::pulsoDoEstado(a.state);
  const int desloc = periodo
      ? (int)(kAmplitudeMascote * sinf(6.2831f * (ms % periodo) / periodo))
      : 0;
  const int sx = (HB_LARGURA - clawd::kLargura) / 2;
  const int syBase = 40;
  const int sy = syBase + desloc;

  // desenharSprite so repinta as linhas [sy, sy+kAltura) do frame atual.
  // Como sy oscila entre quadros, uma linha coberta num quadro pode ficar
  // fora da caixa no proximo, e nunca seria apagada. A faixa
  // [bandaTopo, bandaFundo) e constante entre quadros (nao depende de
  // desloc), entao apagamos manualmente, a cada quadro, a parte dela que o
  // sprite nao esta cobrindo agora. Resultado: toda linha da faixa e
  // pintada em todo quadro, seja pelo sprite (com sua propria mascara) seja
  // pelo fundo aqui.
  const int bandaTopo = syBase - kAmplitudeMascote;
  const int bandaFundo = syBase + kAmplitudeMascote + clawd::kAltura;
  if (sy > bandaTopo) {
    tft.fillRect(sx, bandaTopo, clawd::kLargura, sy - bandaTopo, t.fundo);
  }
  if (sy + clawd::kAltura < bandaFundo) {
    tft.fillRect(sx, sy + clawd::kAltura, clawd::kLargura,
                 bandaFundo - (sy + clawd::kAltura), t.fundo);
  }
  desenharSprite(tft, clawd::kFrames[poseDoEstado(a.state)],
                 clawd::kMascaras[poseDoEstado(a.state)],
                 clawd::kLargura, clawd::kAltura, sx, sy, t.fundo);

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
    // Trava em [0,100]: o daemon ainda nao existe, e um valor invalido
    // pintaria uma barra mais larga que o proprio contorno.
    const uint8_t sessionPct = hb::clampPct(a.usage.sessionPct);
    tft.fillRect(31, 251, (158 * sessionPct) / 100, 10, corBarra);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)sessionPct);
    tft.drawString(pct, 196, 250, 2);

    const int64_t faltam = (int64_t)a.usage.resetsAt - (int64_t)agoraEpoch;
    tft.drawString(("reseta em " + hb::contagemRegressiva(faltam)).c_str(), 8, 266, 2);
  } else {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("uso indisponivel", 8, 250, 2);
    // fillRect explicito sobre a banda conhecida (altura real da fonte 2),
    // em vez de um drawString("") cujo padding era um chute sobre se a
    // altura da fonte cobre mesmo a linha inteira.
    tft.fillRect(8, 266, HB_LARGURA - 16, tft.fontHeight(2), t.fundo);
  }

  // Contexto e modelo. Mesmo mecanismo do bloco de uso acima: quando o dado
  // e desconhecido, a linha e sobrescrita com um drawString de padding
  // largo em vez de deixar a barra da rodada anterior no ar.
  if (a.contextPct >= 0) {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.drawString("ctx", 8, 284, 2);
    tft.drawRect(30, 284, 100, 8, t.textoFraco);
    tft.fillRect(31, 285, 98, 6, t.fundo);
    tft.fillRect(31, 285, (98 * hb::clampPct(a.contextPct)) / 100, 6, t.texto);
  } else {
    // fillRect explicito sobre a banda conhecida (rotulo "ctx" + barra,
    // cobertas pela altura real da fonte 2), em vez de um drawString("")
    // cujo padding era um chute sobre a cobertura.
    tft.fillRect(8, 284, HB_LARGURA - 16, tft.fontHeight(2), t.fundo);
  }
  // y=292: fonte 2 mede 16px de altura (medido via TFT_eSPI::fontHeight),
  // entao esta linha ocupa as linhas 292-307. Router::desenharPontos desenha
  // os pontos de pagina em HB_ALTURA-7=313 (raio 3, linhas 310-316): as duas
  // faixas nao se tocam. O antigo y=298 ocupava 298-313, direto sob os
  // pontos em 312 - um modelo longo (padding de HB_LARGURA-16) apagava os
  // pontos a cada quadro. 292 tambem fica abaixo da barra de contexto (fillRect
  // em y=284, altura 8 -> termina em 291), entao nao arranha a barra.
  tft.setTextPadding(HB_LARGURA - 16);
  tft.drawString(a.model.c_str(), 8, 292, 2);
  tft.setTextPadding(0);
}

}  // namespace ui
