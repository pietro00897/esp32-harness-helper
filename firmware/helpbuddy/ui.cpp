#include "ui.h"

#include "config.h"
#include "theme.h"

namespace ui {

void Router::ir(hb::Tela destino, int direcao) {
  if (destino == tela_) return;
  wipe(direcao);
  tela_ = destino;
  precisaCompleto_ = true;
}

// Wipe direcional: uma barra da cor de acento varre a tela. Custa ~31 ms,
// suficiente para a troca parecer intencional em vez de um piscar.
void Router::wipe(int direcao) {
  const uint16_t cor = hb::temaClaude().acento;
  const int passo = 16;
  if (direcao >= 0) {
    for (int x = 0; x < HB_LARGURA; x += passo)
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
  } else {
    for (int x = HB_LARGURA - passo; x >= 0; x -= passo)
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
  }
}

void Router::processar(hb::Gesto g, const hb::AppState& s) {
  // Auto-navegacao vence o gesto: se um agente chama, o buddy vai ate ele.
  if (hb::deveAutoNavegar(claudeAnterior_, s.claude.state)) {
    ir(hb::Tela::CLAUDE, +1);
    alertaReconhecido_ = false;
  }
  claudeAnterior_ = s.claude.state;
  hermesAnterior_ = s.hermes.state;

  if (g == hb::Gesto::SWIPE_ESQ) {
    ir(hb::proximaTela(tela_, g), +1);
  } else if (g == hb::Gesto::SWIPE_DIR) {
    ir(hb::proximaTela(tela_, g), -1);
  } else if (g == hb::Gesto::TOQUE) {
    alertaReconhecido_ = true;
  } else if (g == hb::Gesto::TOQUE_LONGO) {
    diagnostico_ = !diagnostico_;
    precisaCompleto_ = true;
  }
}

void Router::desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms) {
  const bool completo = precisaCompleto_;
  precisaCompleto_ = false;
  if (diagnostico_) { desenharDiagnostico(tft_, ssid_, ip_, ms / 1000, s.conectado); return; }
  switch (tela_) {
    case hb::Tela::CLAUDE: desenharClaude(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::HERMES: desenharHermes(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::AMBOS:  desenharAmbos(tft_, s, agoraEpoch, ms, completo);  break;
  }
  desenharPontos();
  if (!alertaReconhecido_) desenharBordaAlerta(s, ms);
}

void Router::desenharPontos() {
  const int y = HB_ALTURA - 8;
  for (int i = 0; i < 3; i++) {
    const int x = HB_LARGURA / 2 - 16 + i * 16;
    tft_.fillCircle(x, y, 3, (i == (int)tela_) ? TFT_WHITE : hb::rgb565(0x44, 0x44, 0x44));
  }
}

// Borda ambar pulsante enquanto algum agente precisa de voce e o alerta nao
// foi reconhecido com um toque.
void Router::desenharBordaAlerta(const hb::AppState& s, uint32_t ms) {
  const bool chamando = (s.claude.state == hb::State::NEEDS_YOU) ||
                        (s.hermes.state == hb::State::NEEDS_YOU);
  if (!chamando) return;
  const uint16_t periodo = hb::pulsoDoEstado(hb::State::NEEDS_YOU);
  const bool aceso = ((ms % periodo) < periodo / 2);
  const uint16_t cor = aceso ? hb::corDeEstado(hb::State::NEEDS_YOU) : hb::rgb565(0x1A, 0x17, 0x14);
  for (int i = 0; i < 3; i++)
    tft_.drawRect(i, i, HB_LARGURA - 2 * i, HB_ALTURA - 2 * i, cor);
}

}  // namespace ui
