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

// Teto de agentes que cabem no fio e na tela. O daemon corta na mesma altura
// (MAX_AGENTES em protocolo.js), entao os dois lados falham igual em vez de um
// mandar o que o outro descarta calado. 4 e' generoso: com 4 agentes a tela
// "Todos" ja da' 4 cartoes de 80 px.
static const uint8_t kMaxAgentes = 4;

struct Usage {
  bool presente = false;
  uint8_t sessionPct = 0;
  uint8_t weekPct = 0;
  uint32_t resetsAt = 0;   // epoch
  uint32_t coletadoEm = 0; // epoch da coleta; usado para esmaecer dado velho
};

struct AgentState {
  // `id` e a chave estavel: tema e mascote saem dela (ver theme.h e
  // ui::arteDoAgente). `nome` e so o rotulo desenhado. Separados de proposito,
  // para que renomear o que aparece na tela nao troque a identidade visual.
  std::string id;
  std::string nome;
  State state = State::DISCONNECTED;
  // Epoch do ultimo evento relevante do agente - NAO necessariamente "epoch
  // em que entrou neste estado". Falso para IDLE alcancado por decaimento de
  // DONE (ver estadoEfetivo abaixo): o firmware muda o estado EFETIVO para
  // IDLE sozinho, sem tocar em `since`, entao ele continua marcando o
  // instante do Stop que gerou o DONE original, nao o instante do
  // decaimento. Quem escreve o daemon deve preencher `since` com o instante
  // do evento que produziu o estado, nao recalcula-lo a cada heartbeat.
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

// Os agentes vem numa LISTA, nao em campos fixos: o daemon decide quais e
// quantos existem (Claude Code, Hermes, Antigravity, ...) e em que ordem. O
// firmware so desenha o que chegar, e nao conhece nenhum deles pelo nome --
// com a unica excecao de tema e mascote, que sao escolhidos por `id` e caem
// num padrao generico quando o id e' desconhecido.
struct AppState {
  AgentState agentes[kMaxAgentes];
  uint8_t n = 0;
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
// O timeout vence: sem noticias, nao afirmamos nada sobre agente nenhum.
inline AppState aplicarTempo(AppState s, uint32_t agoraEpoch,
                             uint32_t epochUltimaMensagem) {
  const bool vivo = (agoraEpoch < epochUltimaMensagem + kTimeoutDaemon);
  s.conectado = vivo;
  for (uint8_t i = 0; i < s.n; i++) {
    if (!vivo) {
      if (s.agentes[i].state != State::DISCONNECTED) {
        s.agentes[i].state = State::DISCONNECTED;
        s.agentes[i].since = agoraEpoch;
      }
    } else {
      s.agentes[i].state = estadoEfetivo(s.agentes[i], agoraEpoch);
    }
  }
  return s;
}

// As telas sao indices: 0..n-1 mostram um agente cada, e a ultima (indice n)
// e a "Todos", com os cartoes empilhados.
//
// Com 0 ou 1 agente nao existe tela "Todos": ela mostraria um cartao unico, o
// mesmo da tela individual, e gastaria um ponto do rodape para nada.
inline uint8_t totalDeTelas(uint8_t nAgentes) {
  return (nAgentes <= 1) ? 1 : (uint8_t)(nAgentes + 1);
}

inline bool telaEhTodos(uint8_t tela, uint8_t nAgentes) {
  return nAgentes > 1 && tela == nAgentes;
}

// Circular nos dois sentidos. SWIPE_ESQ avanca (o conteudo entra pela direita).
inline uint8_t proximaTela(uint8_t atual, Gesto g, uint8_t nTelas) {
  if (nTelas == 0) return 0;
  if (g == Gesto::SWIPE_ESQ) return (uint8_t)((atual + 1) % nTelas);
  if (g == Gesto::SWIPE_DIR) return (uint8_t)((atual + nTelas - 1) % nTelas);
  return atual;
}

// So a transicao PARA NEEDS_YOU chama o usuario. Permanecer nele nao renavega,
// senao o buddy sequestraria a tela a cada quadro enquanto voce le a pergunta.
inline bool deveAutoNavegar(State anterior, State novo) {
  return novo == State::NEEDS_YOU && anterior != State::NEEDS_YOU;
}

// Indice do primeiro agente que ACABOU de entrar em NEEDS_YOU, ou -1.
// `anteriores` e o estado de cada agente no quadro passado, na mesma ordem.
// Antes so o Claude podia chamar; agora qualquer agente pode, e quem chamar
// ganha a tela.
inline int agenteChamando(const AppState& s, const State* anteriores,
                          uint8_t nAnteriores) {
  const uint8_t n = (s.n < nAnteriores) ? s.n : nAnteriores;
  for (uint8_t i = 0; i < n; i++) {
    if (deveAutoNavegar(anteriores[i], s.agentes[i].state)) return (int)i;
  }
  return -1;
}

// Resolve a tela do proximo quadro combinando auto-navegacao e gesto: a
// auto-navegacao vence. Se alguem acabou de entrar em NEEDS_YOU, o destino e a
// tela DELE, e qualquer gesto chegado no mesmo quadro (inclusive um swipe que
// levaria para outro lugar) e ignorado - mostrar o alerta por pelo menos um
// quadro e o proposito da funcionalidade. `chamando` vem de agenteChamando().
inline uint8_t resolverTela(uint8_t atual, Gesto g, int chamando, uint8_t nTelas) {
  if (chamando >= 0) return (uint8_t)chamando;
  return proximaTela(atual, g, nTelas);
}

}  // namespace hb
