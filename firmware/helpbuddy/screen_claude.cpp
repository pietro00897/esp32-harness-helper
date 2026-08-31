#include "ui.h"

#include "assets_clawd.h"
#include "config.h"
#include "format.h"
#include "theme.h"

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

// Indice do estado do mascote. Declarado em ui.h.
int poseDoEstado(hb::State s) {
  switch (s) {
    case hb::State::WORKING:   return 0;
    case hb::State::NEEDS_YOU: return 1;
    case hb::State::DONE:      return 2;
    default:                   return 3;
  }
}

// Animacao por sequencia de batidas, nao por alternancia de dois quadros.
// Cada estado tem N poses e uma sequencia que as toca com holds e poses raras
// - uma piscada, um "!", um olho que abre. Alternar duas poses meio a meio le
// como mecanico; e a irregularidade da sequencia que faz o loop nao parecer
// loop. Padrao tirado do claude-desktop-buddy da Anthropic (MIT).
//
// ESTE BLOCO E GERADO: rodar `node tools/make_clawd.js` imprime os offsets e
// as sequencias. Nao editar na mao - os offsets sao consequencia da ordem dos
// grupos no script, e manter os dois lados a mao e como eles saem de sincronia.
//
// gerado por tools/make_clawd.js -- 15 quadros
static const uint8_t kSeq_trabalhando[] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 3, 4, 3, 4, 4};
static const uint8_t kSeq_acenando[]    = {0, 1, 0, 1, 2, 2, 0, 1, 0, 1, 3, 0, 1, 2, 2};
static const uint8_t kSeq_pronto[]      = {0, 1, 0, 1, 2, 2, 0, 1, 0, 0};
static const uint8_t kSeq_livre[]       = {0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 2, 0, 0, 1, 1, 1};

struct Animacao {
  uint8_t base;         // primeiro quadro do grupo em clawd::kFrames
  uint8_t nPoses;
  const uint8_t* seq;   // indices RELATIVOS a base
  uint8_t nSeq;
  uint16_t ms;          // duracao de uma batida
};

// Indexada por poseDoEstado. As batidas sao multiplos de 100 ms de proposito:
// o loop roda a HB_FPS_ANIMACAO (10 fps), e uma batida que nao seja multiplo
// do periodo do loop e amostrada de forma desigual - umas aparecem uma vez,
// outras duas, e o compasso da sequencia se perde.
static constexpr Animacao kAnimacoes[4] = {
    {0,  5, kSeq_trabalhando, (uint8_t)sizeof(kSeq_trabalhando), 200},
    {5,  4, kSeq_acenando,    (uint8_t)sizeof(kSeq_acenando),    200},
    {9,  3, kSeq_pronto,      (uint8_t)sizeof(kSeq_pronto),      200},
    {12, 3, kSeq_livre,       (uint8_t)sizeof(kSeq_livre),       400},
};

// Se a arte ganhar ou perder um quadro sem a tabela acompanhar, o indice sai
// do array de quadros e o firmware le memoria alheia - um bug que so
// apareceria como lixo na tela, e so as vezes. Trava aqui, na compilacao.
static_assert(kAnimacoes[3].base + kAnimacoes[3].nPoses == clawd::kNumFrames,
              "tabela de animacao fora de sincronia com assets_clawd.h: "
              "rode `node tools/make_clawd.js` e copie o bloco gerado");

int quadroDoEstado(hb::State s, uint32_t ms) {
  const Animacao& a = kAnimacoes[poseDoEstado(s)];
  // DESCONECTADO congela de proposito. Ele compartilha as poses de LIVRE (as
  // duas caem no mesmo indice em poseDoEstado), entao o movimento e a unica
  // coisa que separa "livre" de "sem conexao" no mascote - e "sem conexao"
  // tem que parecer morto.
  if (s == hb::State::DISCONNECTED) return a.base;
  return a.base + a.seq[(ms / a.ms) % a.nSeq];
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

  // Mascote: a animacao e a troca de quadro, com o sprite parado no lugar.
  // A versao anterior oscilava o sprite inteiro em senoide, o que obrigava a
  // apagar na mao a faixa que ele descobria ao subir ou descer; e nada disso
  // existe na referencia, onde o corpo fica firme e so os bracos, as pernas e
  // o cabo se mexem. Como sx e sy sao constantes e desenharSprite repinta o
  // retangulo inteiro (usando o fundo onde a mascara diz que o pixel nao e
  // visivel), nenhuma linha fica sem ser pintada e a faixa manual saiu.
  const int quadro = quadroDoEstado(a.state, ms);
  const int sx = (HB_LARGURA - clawd::kLargura) / 2;
  desenharSprite(tft, clawd::kFrames[quadro], clawd::kMascaras[quadro],
                 clawd::kLargura, clawd::kAltura, sx, 40, t.fundo);

  // Verticais medidas, nao chutadas: fonte 4 = 26 px, fonte 2 = 16 px. Cada
  // linha abaixo declara a faixa que ocupa, e nenhuma encosta na seguinte -
  // era exatamente esse encosto (barra de contexto em 284-291 colada no
  // modelo em 292) que embolava o texto na tela real.
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);

  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 150, 4);   // 150-176

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);  // 180-206

  // Detalhe: ferramenta e projeto, ou a mensagem quando ele te chama.
  std::string detalhe;
  if (a.state == hb::State::NEEDS_YOU && !a.message.empty()) {
    detalhe = hb::truncar(a.message, 30);
  } else if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 214, 2);               // 214-230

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
  tft.drawString(linhaSess, 8, 234, 2);                     // 234-250

  // Barra da janela de 5h. Esmaece quando o dado esta velho (>5 min).
  if (a.usage.presente) {
    const bool velho = (agoraEpoch > a.usage.coletadoEm + 300);
    const uint16_t corBarra = velho ? t.textoFraco : t.acento;
    // Trava em [0,100]: o daemon ainda nao existe, e um valor invalido
    // pintaria uma barra mais larga que o proprio contorno.
    const uint8_t sessionPct = hb::clampPct(a.usage.sessionPct);
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(0);
    tft.drawString("5h", 8, 260, 2);                        // 260-276
    tft.drawRect(34, 260, 150, 16, t.textoFraco);
    tft.fillRect(35, 261, 148, 14, t.fundo);
    tft.fillRect(35, 261, (148 * sessionPct) / 100, 14, corBarra);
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
