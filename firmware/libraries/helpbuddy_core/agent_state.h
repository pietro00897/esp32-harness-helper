#pragma once
#include <stdint.h>
#include <string>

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
  uint32_t since = 0;        // epoch em que entrou neste estado
  std::string tool;          // vazio = sem ferramenta
  std::string project;
  std::string model;
  std::string message;       // texto da notificacao, quando NEEDS_YOU
  uint8_t sessions = 0;
  int16_t contextPct = -1;   // -1 = desconhecido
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

}  // namespace hb
