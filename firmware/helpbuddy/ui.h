#pragma once
#include <TFT_eSPI.h>

#include <string>

#include "agent_state.h"
#include "theme.h"

namespace ui {

// Faixa de titulo comum a todas as telas de agente: nome a esquerda, modelo a
// direita, sobre a cor de acento do tema. Compartilhada para que as telas
// fiquem alinhadas pixel a pixel - trocar de agente com um swipe nao deve
// mexer no cabecalho.
void faixaTitulo(TFT_eSPI& tft, const hb::Tema& t, const std::string& nome,
                 const std::string& modelo);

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
// cinco animacoes que usamos, e um static_assert em arte.cpp trava a
// compilacao se alguma nao couber.
namespace palco {
static const int kCol0 = 15;   // primeira coluna usada
static const int kLin0 = 7;    // primeira linha usada
static const int kLarg = 34;   // celulas
static const int kAlt = 30;
}  // namespace palco

// Lado do distintivo generico a escala 4, em pixels. Igual a largura do
// cavaleiro para que trocar de agente nao mova o texto ao lado.
static const int kLadoDistintivo = 112;

// Qual arte pertence a qual agente. GENERICO e o caso das harness que o
// firmware nao conhece: elas ganham um distintivo com a inicial, e nao um
// mascote emprestado de outro agente.
enum class Arte : uint8_t { CLAWD, CAVALEIRO, GENERICO };
Arte arteDoAgente(const std::string& id);
int larguraMascote(const std::string& id, int esc);

// Desenha `quadro` de `a` com `esc` pixels por celula, com o canto do PALCO
// (nao do recorte) em (x, y). Pinta a caixa inteira do palco em todo quadro,
// usando `fundo` fora do recorte e nas celulas transparentes: quadros de
// tamanhos diferentes se sucedem, e pular o que esta fora deixaria rastro do
// anterior.
void desenharAnim(TFT_eSPI& tft, const Anim& a, int quadro,
                  int x, int y, int esc, uint16_t fundo);

// A animacao de cada estado, e o quadro dela no instante `ms`.
const Anim& animDoEstado(hb::State s);
int quadroDoEstado(hb::State s, uint32_t ms);

// O mascote do agente, seja ele qual for, com o canto superior esquerdo em
// (x, y). `esc` e a escala (4 na tela cheia, 2 na "Todos").
void desenharMascote(TFT_eSPI& tft, const hb::AgentState& a, uint32_t ms,
                     int x, int y, int esc, const hb::Tema& t);

// Tela cheia de um agente. Nao existe mais uma funcao por agente: o tema e o
// mascote saem do proprio AgentState.
void desenharAgente(TFT_eSPI& tft, const hb::AgentState& a, const hb::Tema& t,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);

// Todos os agentes empilhados, um cartao compacto cada. A altura do cartao sai
// de quantos agentes existem.
void desenharTodos(TFT_eSPI& tft, const hb::AppState& s,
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
  // `toqueX`/`toqueY` vem de hb::DetectorGesto::toqueX()/toqueY() e so sao
  // lidos quando `g` e' TOQUE: servem para os alvos de toque (hoje, o botao
  // de recalibrar da tela de diagnostico). A navegacao ignora a posicao.
  void processar(hb::Gesto g, const hb::AppState& s, int16_t toqueX, int16_t toqueY);
  void desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms);
  void definirRede(const char* ssid, const char* ip) { ssid_ = ssid; ip_ = ip; }
  uint8_t tela() const { return tela_; }

  // O Router nao roda a calibracao: ela e' bloqueante e mexe em NVS e no
  // TFT_eSPI (touchcal.h), coisas que nao cabem em quem so decide telas.
  // Ele so registra a intencao; quem executa e' o loop principal, que
  // consome o pedido (le e zera de uma vez).
  bool consumirPedidoRecalibrar() {
    const bool p = pedidoRecalibrar_;
    pedidoRecalibrar_ = false;
    return p;
  }
  // Depois de uma calibracao a tela inteira foi sobrescrita pelas miras;
  // isto forca o proximo desenho a repintar tudo em vez de so os campos.
  void repintarTudo() { precisaCompleto_ = true; }

 private:
  void ir(uint8_t destino, int direcao, const hb::AppState& s);
  void wipe(uint16_t cor, int direcao);
  void desenharPontos(uint8_t nTelas);
  void desenharBordaAlerta(const hb::AppState& s, uint32_t ms);
  // O tema da tela atual: o do agente quando a tela e de um agente, e o do
  // primeiro agente na tela "Todos" (e no caso degenerado de lista vazia).
  const hb::Tema& temaAtual(const hb::AppState& s) const;

  TFT_eSPI& tft_;
  uint8_t tela_ = 0;
  bool precisaCompleto_ = true;
  bool alertaReconhecido_ = false;
  // Rastreia se a borda de alerta foi desenhada (visivel) no quadro
  // anterior, para saber quando repintar os aneis com o fundo na borda de
  // descida (alerta acabou de ser reconhecido ou de se encerrar).
  bool bordaVisivelAnterior_ = false;
  bool diagnostico_ = false;
  bool pedidoRecalibrar_ = false;
  // Estado de cada agente no quadro anterior, para detectar a ENTRADA em
  // NEEDS_YOU. Antes so o Claude podia chamar e bastava uma variavel; agora
  // qualquer agente pode, entao e um por posicao da lista.
  hb::State anteriores_[hb::kMaxAgentes] = {};
  const char* ssid_ = "";
  const char* ip_ = "";
};

}  // namespace ui
