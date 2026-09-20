#include "ui.h"

#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

// 4 px por celula: a caixa do palco (34 x 30) ocupa 136 x 120 px. Comeca em
// y=28, logo abaixo da faixa do titulo, e termina em 148 - o rotulo de estado
// comeca em 154.
static const int kEscMascote = 4;
static const int kTopoMascote = 28;

// Faixa do titulo: nome do agente a esquerda, modelo a direita. O modelo saiu
// do rodape (onde disputava espaco com a barra de contexto e com os pontos de
// pagina, e ficava ilegivel) para ca, que e onde informacao de identidade
// pertence. Redesenhada em todo quadro, nao so quando `completo`: o modelo
// muda sem que a tela seja repintada inteira.
//
// O nome vem do daemon (`name` no fio). t.nome so entra quando ele vem vazio,
// como rotulo de emergencia - sem isso a faixa ficaria em branco e a tela
// perderia a unica coisa que diz de quem ela e.
void faixaTitulo(TFT_eSPI& tft, const hb::Tema& t, const std::string& nome,
                 const std::string& modelo) {
  tft.setTextColor(t.fundo, t.acento);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(0);
  tft.drawString(hb::truncar(nome.empty() ? std::string(t.nome) : nome, 14).c_str(), 8, 5, 2);
  tft.setTextDatum(TR_DATUM);
  tft.setTextPadding(120);
  tft.drawString(hb::truncar(modelo, 16).c_str(), 232, 5, 2);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(0);
}

// Tela cheia de UM agente, seja ele qual for. Nao existe mais uma tela por
// agente: o que muda de um para o outro e o tema, o mascote e quais campos
// vem preenchidos - e tudo isso ja vem no proprio AgentState.
void desenharAgente(TFT_eSPI& tft, const hb::AgentState& a, const hb::Tema& t,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
  }
  faixaTitulo(tft, t, a.nome, a.model);

  // Mascote centrado, comecando em y=28. Cada arte tem largura propria (o
  // Clawd ocupa 136, o cavaleiro 112), por isso a centralizacao pergunta a
  // largura em vez de assumir a do palco.
  desenharMascote(tft, a, ms,
                  (HB_LARGURA - larguraMascote(a.id, kEscMascote)) / 2,
                  kTopoMascote, kEscMascote, t);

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
    detalhe = hb::truncar(a.tool, 16) +
              (a.project.empty() ? "" : " . " + hb::truncar(a.project, 12));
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

  // O bloco de baixo mostra o dado de uso que o agente tiver, nesta ordem:
  // janela de 5h (so o Claude tem), tokens acumulados (o Hermes tem), ou o
  // aviso de que nao ha nenhum. Nao e' "a tela do Claude" nem "a do Hermes":
  // e' o que veio preenchido no AgentState.
  if (a.usage.presente) {
    // Barra da janela de 5h. Esmaece quando o dado esta velho (>5 min).
    const bool velho = (agoraEpoch > a.usage.coletadoEm + 300);
    const uint16_t corBarra = velho ? t.textoFraco : t.acento;
    // Trava em [0,100]: um valor invalido pintaria uma barra mais larga que o
    // proprio contorno, por cima do rotulo vizinho.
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
    // fillRect explicito sobre a faixa inteira do bloco de uso (rotulo, barra
    // e contagem), em vez de drawString("") com padding chutado.
    tft.fillRect(8, 260, HB_LARGURA - 16, 38, t.fundo);
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    if (a.tokens > 0) {
      tft.drawString(("tokens " + hb::tokensCurto(a.tokens)).c_str(), 8, 260, 2);
    } else {
      tft.drawString("uso indisponivel", 8, 260, 2);
    }
  }
  tft.setTextPadding(0);
}

}  // namespace ui
