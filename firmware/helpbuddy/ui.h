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

// Uma animacao oficial do Clawd em grade de design: uma celula por pixel de
// arte, um byte de indice de paleta por celula, ampliada na hora de desenhar.
// Guardavamos o quadro ja ampliado em RGB565 mais mascara -- 23.800 bytes por
// quadro contra os ~700 daqui.
struct Anim {
  uint8_t w, h;            // celulas do recorte
  uint8_t ox, oy;          // origem do recorte no palco de 55x37
  uint8_t nQuadros;
  uint16_t msPorQuadro;
  const uint16_t* paleta;  // indice 0 = transparente
  const uint8_t* celulas;  // nQuadros * w * h
};

// Todas as animacoes oficiais sao recortes do MESMO palco de 55x37 celulas.
// Desenhar pela posicao no palco, e nao pelo recorte, e o que mantem o Clawd
// do mesmo tamanho e no mesmo lugar quando o estado muda: cada animacao tem um
// recorte de tamanho diferente (o pulo do TERMINOU e 30 celulas de altura, o
// Clawd parado tem 16). Estas quatro constantes sao a uniao dos recortes das
// cinco animacoes que usamos, e um static_assert em screen_claude.cpp trava a
// compilacao se alguma nao couber.
namespace palco {
static const int kCol0 = 15;   // primeira coluna usada
static const int kLin0 = 7;    // primeira linha usada
static const int kLarg = 34;   // celulas
static const int kAlt = 30;
}  // namespace palco

// Desenha `quadro` de `a` com `esc` pixels por celula, com o canto do PALCO
// (nao do recorte) em (x, y). Pinta a caixa inteira do palco em todo quadro,
// usando `fundo` fora do recorte e nas celulas transparentes: quadros de
// tamanhos diferentes se sucedem, e pular o que esta fora deixaria rastro do
// anterior.
void desenharAnim(TFT_eSPI& tft, const Anim& a, int quadro,
                  int x, int y, int esc, uint16_t fundo);

// A animacao de cada estado, e o quadro dela no instante `ms`. Compartilhados
// com screen_both.cpp para que a tela dupla mostre o mesmo que a individual.
const Anim& animDoEstado(hb::State s);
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
