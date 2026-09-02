#include "ui.h"

#include "config.h"
#include "theme.h"

namespace ui {

// Acento da tela para a qual estamos indo, usado pelo wipe: o coral e o
// dourado sao a marca de cada agente, entao a transicao precisa varrer com a
// cor de destino, nao sempre a do Claude.
static uint16_t acentoDaTela(hb::Tela t) {
  return (t == hb::Tela::HERMES) ? hb::temaHermes().acento : hb::temaClaude().acento;
}

// Fundo da tela atual, usado para apagar a borda de alerta (fase apagada do
// pulso e repintura na borda de descida). AMBOS mistura os dois temas, mas
// o alerta so pode vir do Claude (Hermes nao tem NEEDS_YOU - ver
// hb::deveAutoNavegar), entao o fundo do Claude e a aproximacao certa ali.
static uint16_t fundoDaTela(hb::Tela t) {
  return (t == hb::Tela::HERMES) ? hb::temaHermes().fundo : hb::temaClaude().fundo;
}

void Router::ir(hb::Tela destino, int direcao) {
  if (destino == tela_) return;
  wipe(destino, direcao);
  tela_ = destino;
  precisaCompleto_ = true;
}

// Wipe direcional: uma barra da cor de acento da tela de destino varre a
// tela. Passo fino (8px, 30 fatias) com um atraso pequeno entre elas: sem o
// atraso o loop terminava em ~15ms, rapido demais pro olho perceber
// movimento -- parecia um pisca, nao uma transicao. ~90ms no total e
// perceptivel sem atrapalhar quem esta navegando rapido entre as 3 telas.
//
// direcao >= 0 e' SWIPE_ESQ (dedo andou pra esquerda, tela avanca): a barra
// tem que varrer no MESMO sentido que o dedo -- da direita pra esquerda --
// senao a transicao parece andar contra o gesto que a disparou. Por isso o
// loop de direcao>=0 comeca em HB_LARGURA e desce, nao o contrario: antes
// disto a barra visualmente ia na direcao errada (so ficou perceptivel
// depois de desacelerar o wipe; a 15ms ninguem notava o sentido).
void Router::wipe(hb::Tela destino, int direcao) {
  const uint16_t cor = acentoDaTela(destino);
  const int passo = 8;
  const int atrasoMs = 3;
  if (direcao >= 0) {
    for (int x = HB_LARGURA - passo; x >= 0; x -= passo) {
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
      delay(atrasoMs);
    }
  } else {
    for (int x = 0; x < HB_LARGURA; x += passo) {
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
      delay(atrasoMs);
    }
  }
}

void Router::processar(hb::Gesto g, const hb::AppState& s) {
  const bool autoNavegou = hb::deveAutoNavegar(claudeAnterior_, s.claude.state);
  const hb::Tela destino = hb::resolverTela(tela_, g, claudeAnterior_, s.claude.state);
  claudeAnterior_ = s.claude.state;
  // Hermes nao tem estado NEEDS_YOU no protocolo, entao nunca dispara
  // auto-navegacao: nao ha nada equivalente a rastrear do lado dele.

  // Auto-navegacao vence o gesto (hb::resolverTela ja decidiu o destino
  // acima): se o Claude chama, o buddy vai ate ele e descarta qualquer
  // gesto chegado no mesmo quadro. Sem isso, um swipe recebido no mesmo
  // instante navegaria para longe da tela que acabou de ser forcada, e o
  // alerta que causou o salto nunca seria visto.
  if (autoNavegou) {
    ir(destino, +1);
    alertaReconhecido_ = false;
    return;
  }

  if (g == hb::Gesto::SWIPE_ESQ) {
    ir(destino, +1);
  } else if (g == hb::Gesto::SWIPE_DIR) {
    ir(destino, -1);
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
  if (diagnostico_) { desenharDiagnostico(tft_, ssid_, ip_, ms / 1000, s.conectado, completo); return; }
  switch (tela_) {
    case hb::Tela::CLAUDE: desenharClaude(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::HERMES: desenharHermes(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::AMBOS:  desenharAmbos(tft_, s, agoraEpoch, ms, completo);  break;
  }
  desenharPontos();
  // Sempre chamada, mesmo com o alerta reconhecido: desenharBordaAlerta e'
  // quem decide se ha algo para desenhar ou para apagar (borda de descida).
  desenharBordaAlerta(s, ms);
}

void Router::desenharPontos() {
  // y = HB_ALTURA - 7 = 313, raio 3 -> ocupa as linhas 310-316. A tela do
  // Claude desenha o modelo em y=292 (fonte 2, 16px -> linhas 292-307), que
  // termina antes de 310: sem essa folga o texto do modelo (padding de
  // largura quase total) apagava os pontos a cada quadro. Ver screen_claude.cpp.
  const int y = HB_ALTURA - 7;
  for (int i = 0; i < 3; i++) {
    const int x = HB_LARGURA / 2 - 16 + i * 16;
    tft_.fillCircle(x, y, 3, (i == (int)tela_) ? TFT_WHITE : hb::rgb565(0x44, 0x44, 0x44));
  }
}

// Borda ambar pulsante enquanto algum agente precisa de voce e o alerta nao
// foi reconhecido com um toque. "Pulsa ate ser visto, entao para" (spec) so
// e verdade se alguem apagar os 3 aneis quando o alerta deixa de estar
// ativo - nada mais nesta tela repinta essas linhas, entao sem isso elas
// congelam na ultima cor desenhada ate a proxima troca de tela forcar um
// repaint completo.
void Router::desenharBordaAlerta(const hb::AppState& s, uint32_t ms) {
  const bool chamando = (s.claude.state == hb::State::NEEDS_YOU) ||
                        (s.hermes.state == hb::State::NEEDS_YOU);
  const bool ativo = chamando && !alertaReconhecido_;
  const uint16_t fundo = fundoDaTela(tela_);

  if (!ativo) {
    if (bordaVisivelAnterior_) {
      for (int i = 0; i < 3; i++)
        tft_.drawRect(i, i, HB_LARGURA - 2 * i, HB_ALTURA - 2 * i, fundo);
      bordaVisivelAnterior_ = false;
    }
    return;
  }

  const uint16_t periodo = hb::pulsoDoEstado(hb::State::NEEDS_YOU);
  const bool aceso = ((ms % periodo) < periodo / 2);
  // Fase apagada usa o fundo do TEMA ATUAL, nao uma constante do Claude:
  // sem isso, na tela do Hermes o pulso alternava ambar contra o quase-preto
  // quente do Claude por cima do azul profundo do Hermes.
  const uint16_t cor = aceso ? hb::corDeEstado(hb::State::NEEDS_YOU) : fundo;
  for (int i = 0; i < 3; i++)
    tft_.drawRect(i, i, HB_LARGURA - 2 * i, HB_ALTURA - 2 * i, cor);
  bordaVisivelAnterior_ = true;
}

}  // namespace ui
