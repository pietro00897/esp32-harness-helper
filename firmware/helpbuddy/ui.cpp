#include "ui.h"

#include "botoes.h"
#include "config.h"
#include "theme.h"

namespace ui {

// O tema da tela atual. Numa tela de agente e o tema dele; na "Todos" (e na
// lista vazia) cai no primeiro agente, que e quem pinta o topo da tela. Usado
// pelo wipe e pela borda de alerta, que precisam da cor certa de fundo para
// apagar o que desenharam.
const hb::Tema& Router::temaAtual(const hb::AppState& s) const {
  const uint8_t i = (tela_ < s.n) ? tela_ : 0;
  if (s.n == 0) return hb::temaGenerico(0);
  return hb::temaDoAgente(s.agentes[i].id, i);
}

void Router::ir(uint8_t destino, int direcao, const hb::AppState& s) {
  if (destino == tela_) return;
  // A cor do wipe e a do DESTINO: e ela que diz para onde voce esta indo
  // antes mesmo da tela nova aparecer.
  const uint8_t i = (destino < s.n) ? destino : 0;
  const uint16_t cor = (s.n == 0) ? hb::temaGenerico(0).acento
                                  : hb::temaDoAgente(s.agentes[i].id, i).acento;
  wipe(cor, direcao);
  tela_ = destino;
  precisaCompleto_ = true;
}

// Wipe direcional: uma barra da cor de acento da tela de destino varre a
// tela. Passo fino (8px, 30 fatias) com um atraso pequeno entre elas: sem o
// atraso o loop terminava em ~15ms, rapido demais pro olho perceber
// movimento -- parecia um pisca, nao uma transicao. ~90ms no total e
// perceptivel sem atrapalhar quem esta navegando rapido entre as telas.
//
// direcao >= 0 e' SWIPE_ESQ (dedo andou pra esquerda, tela avanca): a barra
// tem que varrer no MESMO sentido que o dedo -- da direita pra esquerda --
// senao a transicao parece andar contra o gesto que a disparou.
void Router::wipe(uint16_t cor, int direcao) {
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

void Router::processar(hb::Gesto g, const hb::AppState& s, int16_t toqueX, int16_t toqueY) {
  // Qualquer agente pode chamar agora, nao so o Claude: quem entrar em
  // NEEDS_YOU neste quadro ganha a tela.
  const int chamando = hb::agenteChamando(s, anteriores_, hb::kMaxAgentes);
  const uint8_t nTelas = hb::totalDeTelas(s.n);
  const uint8_t destino = hb::resolverTela(tela_, g, chamando, nTelas);
  for (uint8_t i = 0; i < hb::kMaxAgentes; i++) {
    anteriores_[i] = (i < s.n) ? s.agentes[i].state : hb::State::DISCONNECTED;
  }

  // Auto-navegacao vence o gesto (hb::resolverTela ja decidiu o destino
  // acima): se alguem chama, o buddy vai ate ele e descarta qualquer gesto
  // chegado no mesmo quadro. Sem isso, um swipe recebido no mesmo instante
  // navegaria para longe da tela que acabou de ser forcada, e o alerta que
  // causou o salto nunca seria visto.
  if (chamando >= 0) {
    ir(destino, +1, s);
    alertaReconhecido_ = false;
    return;
  }

  if (g == hb::Gesto::SWIPE_ESQ) {
    ir(destino, +1, s);
  } else if (g == hb::Gesto::SWIPE_DIR) {
    ir(destino, -1, s);
  } else if (g == hb::Gesto::TOQUE) {
    // No diagnostico o toque e' do botao de recalibrar, nao de reconhecer
    // alerta: aquela tela nao mostra alerta nenhum para reconhecer.
    if (diagnostico_ && hb::dentroDoRetangulo(hb::kBotaoRecalibrar, toqueX, toqueY)) {
      pedidoRecalibrar_ = true;
    } else {
      alertaReconhecido_ = true;
    }
  } else if (g == hb::Gesto::TOQUE_LONGO) {
    diagnostico_ = !diagnostico_;
    precisaCompleto_ = true;
  }
}

void Router::desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms) {
  const bool completo = precisaCompleto_;
  precisaCompleto_ = false;
  if (diagnostico_) {
    desenharDiagnostico(tft_, ssid_, ip_, ms / 1000, s.conectado, completo);
    return;
  }

  const uint8_t nTelas = hb::totalDeTelas(s.n);
  // A lista pode encolher entre um quadro e outro (o daemon deixou de mandar
  // um agente): sem isto a tela ficaria apontando para um indice que nao
  // existe mais e desenharia lixo.
  if (tela_ >= nTelas) { tela_ = 0; precisaCompleto_ = true; }

  if (s.n == 0) {
    // Nenhum agente configurado no daemon. Nao e "sem conexao" (isso e
    // estado de agente); e nao ha o que mostrar.
    if (completo) {
      const hb::Tema& t = hb::temaGenerico(0);
      tft_.fillScreen(t.fundo);
      tft_.setTextDatum(MC_DATUM);
      tft_.setTextColor(t.textoFraco, t.fundo);
      tft_.drawString("nenhum agente", HB_LARGURA / 2, HB_ALTURA / 2, 2);
      tft_.setTextDatum(TL_DATUM);
    }
    return;
  }

  if (hb::telaEhTodos(tela_, s.n)) {
    desenharTodos(tft_, s, agoraEpoch, ms, completo);
  } else {
    desenharAgente(tft_, s.agentes[tela_],
                   hb::temaDoAgente(s.agentes[tela_].id, tela_),
                   agoraEpoch, ms, completo);
  }
  desenharPontos(nTelas);
  // Sempre chamada, mesmo com o alerta reconhecido: desenharBordaAlerta e'
  // quem decide se ha algo para desenhar ou para apagar (borda de descida).
  desenharBordaAlerta(s, ms);
}

void Router::desenharPontos(uint8_t nTelas) {
  // y = HB_ALTURA - 7 = 313, raio 3 -> ocupa as linhas 310-316. A tela de
  // agente desenha a contagem de reset em y=282 (fonte 2, 16px -> linhas
  // 282-298), que termina antes de 310: sem essa folga o texto apagava os
  // pontos a cada quadro.
  //
  // Com um agente so nao ha para onde navegar, e um ponto solitario seria
  // ruido: nada e desenhado.
  if (nTelas <= 1) return;
  const int y = HB_ALTURA - 7;
  const int largura = (nTelas - 1) * 16;
  for (uint8_t i = 0; i < nTelas; i++) {
    const int x = HB_LARGURA / 2 - largura / 2 + i * 16;
    tft_.fillCircle(x, y, 3, (i == tela_) ? TFT_WHITE : hb::rgb565(0x44, 0x44, 0x44));
  }
}

// Borda ambar pulsante enquanto algum agente precisa de voce e o alerta nao
// foi reconhecido com um toque. "Pulsa ate ser visto, entao para" (spec) so
// e verdade se alguem apagar os 3 aneis quando o alerta deixa de estar
// ativo - nada mais nesta tela repinta essas linhas, entao sem isso elas
// congelam na ultima cor desenhada ate a proxima troca de tela forcar um
// repaint completo.
void Router::desenharBordaAlerta(const hb::AppState& s, uint32_t ms) {
  bool chamando = false;
  for (uint8_t i = 0; i < s.n; i++) {
    if (s.agentes[i].state == hb::State::NEEDS_YOU) { chamando = true; break; }
  }
  const bool ativo = chamando && !alertaReconhecido_;
  const uint16_t fundo = temaAtual(s).fundo;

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
  // Fase apagada usa o fundo do TEMA ATUAL, nao uma constante: sem isso, na
  // tela de um agente o pulso alternaria ambar contra o fundo de outro.
  const uint16_t cor = aceso ? hb::corDeEstado(hb::State::NEEDS_YOU) : fundo;
  for (int i = 0; i < 3; i++)
    tft_.drawRect(i, i, HB_LARGURA - 2 * i, HB_ALTURA - 2 * i, cor);
  bordaVisivelAnterior_ = true;
}

}  // namespace ui
