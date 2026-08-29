#include <TFT_eSPI.h>

#include "agent_state.h"
#include "config.h"
#include "ui.h"

TFT_eSPI tft = TFT_eSPI();
hb::AppState estado;

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(0);

  estado.conectado = true;
  estado.claude.state = hb::State::WORKING;
  estado.claude.since = 1000;
  estado.claude.tool = "Bash";
  estado.claude.project = "Esp32";
  estado.claude.sessions = 2;
  estado.claude.model = "Opus 5";
  estado.claude.contextPct = 34;
  estado.claude.usage.presente = true;
  estado.claude.usage.sessionPct = 62;
  estado.claude.usage.resetsAt = 1000 + 7080;
  estado.claude.usage.coletadoEm = 1000;

  ui::desenharClaude(tft, estado, 1252, millis(), true);
}

void loop() {
  // Alterna contextPct entre um valor real e "desconhecido" (-1) a cada 2s,
  // para exercitar na tela o caminho que limpa a barra de contexto quando o
  // dado some (fix de regressao do Task 9, achado 1).
  const bool contextoConhecido = (millis() / 2000) % 2 == 0;
  estado.claude.contextPct = contextoConhecido ? 34 : -1;

  ui::desenharClaude(tft, estado, 1252, millis(), false);
  delay(1000 / HB_FPS_ANIMACAO);
}
