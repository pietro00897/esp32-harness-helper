#pragma once
#include <stdint.h>

#include "agent_state.h"

namespace net {

class Cliente {
 public:
  void iniciar();
  void laco();
  void aoTexto(const char* txt, size_t n);
  bool conectado() const;
  const char* ip() const;
  const char* ssid() const;
  uint32_t agoraEpoch() const;
  uint32_t epochUltimaMensagem() const { return epochUltimaMensagem_; }
  hb::AppState& estado() { return estado_; }

 private:
  hb::AppState estado_;
  uint32_t epochUltimaMensagem_ = 0;
  uint32_t recebidoMs_ = 0;
};

}  // namespace net
