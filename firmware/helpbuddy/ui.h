#pragma once
#include <TFT_eSPI.h>

#include "agent_state.h"
#include "theme.h"

namespace ui {

// Faixa de titulo comum as telas do Claude e do Hermes: nome do agente a
// esquerda, modelo a direita, sobre a cor de acento do tema. Definida em
// screen_claude.cpp. Compartilhada para que as duas telas fiquem alinhadas
// pixel a pixel - trocar de tela com um swipe nao deve mexer no cabecalho.
void faixaTitulo(TFT_eSPI& tft, const hb::Tema& t, const std::string& modelo);

// Desenha um sprite RGB565 com mascara de 1 bit. Pixels mascarados recebem
// `fundo`, e nao sao pulados: pular deixaria rastro do frame anterior.
void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo);

// Indice do ESTADO do mascote (0..3), nao do quadro. Definido em
// screen_claude.cpp. Cada estado tem dois quadros de animacao no
// assets_clawd.h, entao o quadro e estado*2 + fase - ver quadroDoEstado.
int poseDoEstado(hb::State s);

// Quadro do mascote (0..7): o estado mais a fase da animacao no instante
// `ms`. Compartilhado com screen_both.cpp para que a tela dupla mostre o
// mesmo quadro que a tela individual do Claude - antes o indice era fixo em
// 0 ali, e um Claude LIVRE aparecia andando ao lado do rotulo errado.
int quadroDoEstado(hb::State s, uint32_t ms);

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharHermes(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo);
// `completo` segue a mesma convencao das outras telas: true so no primeiro
// quadro apos entrar no diagnostico (repinta o fundo e o rotulo fixo);
// false nos quadros seguintes, quando so os campos que mudam sao
// redesenhados, sem fillScreen - senao a tela pisca a 10 fps enquanto fica
// aberta.
void desenharDiagnostico(TFT_eSPI& tft, const char* ssid, const char* ip,
                         uint32_t uptimeSeg, bool conectado, bool completo);

class Router {
 public:
  explicit Router(TFT_eSPI& tft) : tft_(tft) {}
  void processar(hb::Gesto g, const hb::AppState& s);
  void desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms);
  void definirRede(const char* ssid, const char* ip) { ssid_ = ssid; ip_ = ip; }
  hb::Tela tela() const { return tela_; }

 private:
  void ir(hb::Tela destino, int direcao);
  void wipe(hb::Tela destino, int direcao);
  void desenharPontos();
  void desenharBordaAlerta(const hb::AppState& s, uint32_t ms);

  TFT_eSPI& tft_;
  hb::Tela tela_ = hb::Tela::CLAUDE;
  bool precisaCompleto_ = true;
  bool alertaReconhecido_ = false;
  // Rastreia se a borda de alerta foi desenhada (visivel) no quadro
  // anterior, para saber quando repintar os aneis com o fundo na borda de
  // descida (alerta acabou de ser reconhecido ou de se encerrar).
  bool bordaVisivelAnterior_ = false;
  bool diagnostico_ = false;
  hb::State claudeAnterior_ = hb::State::DISCONNECTED;
  // Hermes nao tem estado NEEDS_YOU no protocolo (so o Claude chama o
  // usuario), entao nao ha "hermesAnterior_" a rastrear: nunca haveria uma
  // transicao para auto-navegar.
  const char* ssid_ = "";
  const char* ip_ = "";
};

}  // namespace ui
