#include <TFT_eSPI.h>

#include "agent_state.h"
#include "config.h"
#include "touchcal.h"
#include "ui.h"

TFT_eSPI tft = TFT_eSPI();
hb::AppState estado;

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(0);

  // Calibracao do touch: le a NVS; se nao houver dado valido, roda a
  // calibracao interativa e persiste o resultado. tft.setTouch() precisa
  // ser chamado com as constantes carregadas, senao o touch nao funciona
  // mesmo com a calibracao salva.
  uint16_t cal[5];
  if (touchcal::carregar(cal)) {
    tft.setTouch(cal);
  } else {
    touchcal::executar(tft);
    if (touchcal::carregar(cal)) tft.setTouch(cal);
  }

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

  estado.hermes.state = hb::State::IDLE;
  estado.hermes.since = 1000;
  estado.hermes.model = "Hermes 4 70B";
  estado.hermes.contextPct = 12;
  estado.hermes.sessions = 1;

  ui::desenharClaude(tft, estado, 1252, millis(), true);
}

// Ciclo de telas: Claude, Hermes, dupla, a cada 5s.
enum class Tela { CLAUDE, HERMES, AMBOS };
static Tela telaAtual = Tela::CLAUDE;

void loop() {
  // Alterna contextPct entre um valor real e "desconhecido" (-1) a cada 2s,
  // para exercitar na tela o caminho que limpa a barra de contexto quando o
  // dado some (fix de regressao do Task 9, achado 1).
  const bool contextoConhecido = (millis() / 2000) % 2 == 0;
  estado.claude.contextPct = contextoConhecido ? 34 : -1;

  const Tela nova = static_cast<Tela>((millis() / 5000) % 3);
  const bool completo = (nova != telaAtual);
  telaAtual = nova;

  switch (telaAtual) {
    case Tela::CLAUDE:
      ui::desenharClaude(tft, estado, 1252, millis(), completo);
      break;
    case Tela::HERMES:
      ui::desenharHermes(tft, estado, 1252, millis(), completo);
      break;
    case Tela::AMBOS:
      ui::desenharAmbos(tft, estado, 1252, millis(), completo);
      break;
  }
  delay(1000 / HB_FPS_ANIMACAO);
}
