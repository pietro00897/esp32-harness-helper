#pragma once
#include <stdint.h>
#include <string>

#include "gesture.h"

namespace hb {

enum class State : uint8_t {
  DISCONNECTED = 0,
  IDLE,
  DONE,
  WORKING,
  NEEDS_YOU,
};

// Segundos que DONE sobrevive antes de virar IDLE.
static const uint32_t kDecaimentoDone = 90;
// Segundos de silencio do daemon antes de assumir que nao sabemos de nada.
static const uint32_t kTimeoutDaemon = 30;

struct Usage {
  bool presente = false;
  uint8_t sessionPct = 0;
  uint8_t weekPct = 0;
  uint32_t resetsAt = 0;   // epoch
  uint32_t coletadoEm = 0; // epoch da coleta; usado para esmaecer dado velho
};

struct AgentState {
  State state = State::DISCONNECTED;
  // Epoch do ultimo evento relevante do agente - NAO necessariamente "epoch
  // em que entrou neste estado". Falso para IDLE alcancado por decaimento de
  // DONE (ver estadoEfetivo abaixo): o firmware muda o estado EFETIVO para
  // IDLE sozinho, sem tocar em `since`, entao ele continua marcando o
  // instante do Stop que gerou o DONE original, nao o instante do
  // decaimento. Quem escrever o daemon deve preencher `since` com o
  // instante do evento que produziu o estado (Stop, Notification, etc.), nao
  // recalcula-lo a cada heartbeat.
  uint32_t since = 0;
  std::string tool;          // vazio = sem ferramenta
  std::string project;
  std::string model;
  std::string message;       // texto da notificacao, quando NEEDS_YOU
  uint8_t sessions = 0;
  int16_t contextPct = -1;   // -1 = desconhecido
  uint32_t tokens = 0;       // total acumulado da sessao; 0 = sem dado
  Usage usage;
};

struct AppState {
  AgentState claude;
  AgentState hermes;
  bool conectado = false;
  uint32_t recebidoEm = 0;   // epoch da ultima mensagem do daemon
};

// Aplica apenas o decaimento de DONE. Nao conhece timeout de rede.
inline State estadoEfetivo(const AgentState& a, uint32_t agoraEpoch) {
  if (a.state == State::DONE && agoraEpoch >= a.since + kDecaimentoDone) {
    return State::IDLE;
  }
  return a.state;
}

// Aplica timeout de daemon e, se ainda conectado, o decaimento de cada agente.
// O timeout vence: sem noticias, nao afirmamos nada sobre os agentes.
inline AppState aplicarTempo(AppState s, uint32_t agoraEpoch,
                             uint32_t epochUltimaMensagem) {
  const bool vivo = (agoraEpoch < epochUltimaMensagem + kTimeoutDaemon);
  s.conectado = vivo;
  if (!vivo) {
    if (s.claude.state != State::DISCONNECTED) {
      s.claude.state = State::DISCONNECTED;
      s.claude.since = agoraEpoch;
    }
    if (s.hermes.state != State::DISCONNECTED) {
      s.hermes.state = State::DISCONNECTED;
      s.hermes.since = agoraEpoch;
    }
    return s;
  }
  s.claude.state = estadoEfetivo(s.claude, agoraEpoch);
  s.hermes.state = estadoEfetivo(s.hermes, agoraEpoch);
  return s;
}

enum class Tela : uint8_t { CLAUDE = 0, HERMES = 1, AMBOS = 2 };

// Circular nos dois sentidos. SWIPE_ESQ avanca (o conteudo entra pela direita).
inline Tela proximaTela(Tela atual, Gesto g) {
  const int n = 3;
  const int i = (int)atual;
  if (g == Gesto::SWIPE_ESQ) return (Tela)((i + 1) % n);
  if (g == Gesto::SWIPE_DIR) return (Tela)((i + n - 1) % n);
  return atual;
}

// So a transicao PARA NEEDS_YOU chama o usuario. Permanecer nele nao renavega,
// senao o buddy sequestraria a tela a cada quadro enquanto voce le a pergunta.
inline bool deveAutoNavegar(State anterior, State novo) {
  return novo == State::NEEDS_YOU && anterior != State::NEEDS_YOU;
}

// Resolve a tela do proximo quadro combinando auto-navegacao e gesto: a
// auto-navegacao vence. Se o Claude acabou de entrar em NEEDS_YOU, o destino
// e sempre CLAUDE, e qualquer gesto chegado no mesmo quadro (inclusive um
// swipe que levaria para outro lugar) e ignorado para a navegacao - mostrar
// o alerta por pelo menos um quadro e o proposito da funcionalidade. Fora
// desse caso, quem decide e o gesto, via proximaTela.
inline Tela resolverTela(Tela atual, Gesto g, State claudeAnterior, State claudeNovo) {
  if (deveAutoNavegar(claudeAnterior, claudeNovo)) return Tela::CLAUDE;
  return proximaTela(atual, g);
}

}  // namespace hb
