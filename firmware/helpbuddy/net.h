#pragma once
#include <stdint.h>

#include "agent_state.h"

namespace net {

// Apenas uma instancia de Cliente pode existir por vez: o socket
// (WebSocketsClient) e o ponteiro de callback usados internamente sao
// compartilhados em escopo de arquivo em net.cpp. Uma segunda instancia
// roubaria o mesmo socket e sobrescreveria o ponteiro, quebrando a primeira.
class Cliente {
 public:
  void iniciar();
  void laco();
  void aoTexto(const char* txt, size_t n);
  bool conectado() const;
  // Ponteiro valido somente ate a proxima chamada a ip() (em qualquer
  // instancia): aponta para uma String estatica de escopo de arquivo,
  // reatribuida a cada chamada. Use o valor imediatamente; nao guarde o
  // ponteiro entre frames/quadros nem entre chamadas.
  const char* ip() const;
  const char* ssid() const;
  // Retorna 0 antes de qualquer mensagem valida ter chegado (sentinel de
  // "sem horario ainda"), nao um epoch calculado. Chamadores devem checar
  // por 0 antes de fazer aritmetica (ex.: `agora - since`) com o valor,
  // senao produzem um tempo decorrido absurdo em vez de detectar a
  // ausencia de dado.
  uint32_t agoraEpoch() const;
  uint32_t epochUltimaMensagem() const { return epochUltimaMensagem_; }
  hb::AppState& estado() { return estado_; }

 private:
  hb::AppState estado_;
  uint32_t epochUltimaMensagem_ = 0;
  uint32_t recebidoMs_ = 0;
};

}  // namespace net
