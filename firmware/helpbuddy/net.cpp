#include "net.h"

#include <WiFi.h>
#include <WebSocketsClient.h>

#include "config.h"
#include "protocol.h"
#include "secrets.h"

namespace net {

static WebSocketsClient ws;
static Cliente* instancia = nullptr;

static void aoEvento(WStype_t tipo, uint8_t* carga, size_t tamanho) {
  if (!instancia) return;
  switch (tipo) {
    case WStype_CONNECTED:
      // Pedir o estado completo: isso e o que recupera de reset, queda de WiFi
      // e restart do daemon sem nenhuma logica especial.
      ws.sendTXT("{\"cmd\":\"full\"}");
      break;
    case WStype_TEXT:
      instancia->aoTexto((const char*)carga, tamanho);
      break;
    default:
      break;
  }
}

void Cliente::iniciar() {
  instancia = this;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(HB_WIFI_SSID, HB_WIFI_SENHA);
  ws.begin(HB_WS_HOST, HB_WS_PORT, HB_WS_PATH);
  ws.onEvent(aoEvento);
  ws.setReconnectInterval(3000);   // backoff simples e suficiente
  ws.enableHeartbeat(10000, 3000, 2);
}

void Cliente::aoTexto(const char* txt, size_t n) {
  // JSON invalido mantem o estado anterior: parsear devolve false sem tocar
  // em `estado_`. E por isso que o parse recebe o destino por referencia.
  if (hb::parsear(txt, n, estado_)) {
    epochUltimaMensagem_ = estado_.recebidoEm;
    recebidoMs_ = millis();
  }
}

void Cliente::laco() { ws.loop(); }

bool Cliente::conectado() const { return ws.isConnected() && WiFi.isConnected(); }

const char* Cliente::ip() const {
  static String s;
  s = WiFi.localIP().toString();
  return s.c_str();
}

const char* Cliente::ssid() const { return HB_WIFI_SSID; }

// Epoch estimado: o do daemon mais o tempo local decorrido desde a chegada.
// Evita depender de NTP so para tocar cronometros.
uint32_t Cliente::agoraEpoch() const {
  if (epochUltimaMensagem_ == 0) return 0;
  return epochUltimaMensagem_ + (millis() - recebidoMs_) / 1000;
}

}  // namespace net
