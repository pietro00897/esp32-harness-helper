#include <TFT_eSPI.h>

#include "agent_state.h"
#include "config.h"
#include "gesture.h"
#include "net.h"
#include "touchcal.h"
#include "ui.h"

TFT_eSPI tft = TFT_eSPI();
ui::Router router(tft);
hb::DetectorGesto detector;

#if HB_MODO_DEMO
static hb::AppState demoEstado;
static uint32_t demoEpoch = 100000;
#else
static net::Cliente cliente;
#endif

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

#if HB_MODO_DEMO
  demoEstado.conectado = true;
  demoEstado.claude.model = "Opus 5";
  demoEstado.hermes.model = "Hermes 4 70B";
  router.definirRede("MODO DEMO", "-");
#else
  cliente.iniciar();
#endif
}

void loop() {
  const uint32_t ms = millis();

#if HB_MODO_DEMO
  // Cicla os estados a cada 6 s para julgar o visual sem daemon. Isola por
  // completo do caminho real: nada aqui roda quando HB_MODO_DEMO e 0.
  //
  // Claude e Hermes tem ciclos DIFERENTES: o protocolo nao tem sinal
  // equivalente a NEEDS_YOU para o Hermes (ele nao expoe "esperando
  // aprovacao" - ver "Modelo de estado" no spec), entao usar o mesmo ciclo
  // de 5 estados para os dois faria o demo mostrar um Hermes chamando o
  // usuario e pulsando a borda ambar - um estado que o produto real nunca
  // produz para ele. O ciclo do Hermes tem 4 estados, sem NEEDS_YOU.
  static const hb::State cicloClaude[] = {hb::State::WORKING, hb::State::NEEDS_YOU,
                                          hb::State::DONE, hb::State::IDLE,
                                          hb::State::DISCONNECTED};
  static const hb::State cicloHermes[] = {hb::State::WORKING, hb::State::DONE,
                                          hb::State::IDLE, hb::State::DISCONNECTED};
  const int i = (ms / 6000) % 5;
  const int j = (ms / 6000) % 4;
  if (demoEstado.claude.state != cicloClaude[i]) {
    demoEstado.claude.state = cicloClaude[i];
    demoEstado.claude.since = demoEpoch;
    demoEstado.claude.tool = (cicloClaude[i] == hb::State::WORKING) ? "Bash" : "";
    demoEstado.claude.project = "Esp32";
    demoEstado.claude.sessions = 2;
    demoEstado.claude.contextPct = 34;
    demoEstado.claude.message = "Permitir rodar git push?";
    demoEstado.claude.usage.presente = true;
    demoEstado.claude.usage.sessionPct = 62;
    demoEstado.claude.usage.resetsAt = demoEpoch + 7080;
    demoEstado.claude.usage.coletadoEm = demoEpoch;
  }
  if (demoEstado.hermes.state != cicloHermes[j]) {
    demoEstado.hermes.state = cicloHermes[j];
    demoEstado.hermes.since = demoEpoch;
    demoEstado.hermes.contextPct = 12;
    demoEstado.hermes.sessions = 1;
  }
  demoEpoch = 100000 + ms / 1000;
  hb::AppState& s = demoEstado;
  const uint32_t agora = demoEpoch;
#else
  cliente.laco();
  // net::Cliente::agoraEpoch() volta 0 antes da primeira mensagem valida
  // (sentinel de "nao sei que horas sao ainda", nao um epoch calculado). Sem
  // essa checagem, hb::aplicarTempo compararia 0 < (0 + kTimeoutDaemon) e
  // concluiria "vivo" no boot, mesmo sem nunca termos ouvido o daemon -
  // exatamente o falso-positivo que o header de net.h avisa. DISCONNECTED
  // e a resposta honesta: o dispositivo genuinamente nao sabe ainda.
  const uint32_t agoraReal = cliente.agoraEpoch();
  hb::AppState s;
  uint32_t agora;
  if (agoraReal == 0) {
    s = cliente.estado();
    s.conectado = false;
    s.claude.state = hb::State::DISCONNECTED;
    s.hermes.state = hb::State::DISCONNECTED;
    agora = 0;
  } else {
    s = hb::aplicarTempo(cliente.estado(), agoraReal, cliente.epochUltimaMensagem());
    agora = agoraReal;
  }
  // ip() reatribui um buffer estatico compartilhado a cada chamada: por isso
  // buscamos ssid/ip de novo a cada quadro, bem antes de desenhar, e nunca
  // guardamos o ponteiro entre quadros. ssid() e uma constante de compilacao
  // e nao tem essa restricao.
  router.definirRede(cliente.ssid(), cliente.ip());
#endif

  // O toque precisa ser amostrado bem mais rapido que o desenho. Um swipe
  // brisk dura ~200 ms; amostrando so na cadencia do desenho (100 ms, a
  // cadencia antiga) um swipe assim produzia 1-2 amostras e a ultima, ainda
  // perto da origem, fazia DetectorGesto concluir TOQUE em vez de SWIPE - o
  // unico jeito de navegar entre telas ficava quebrado. Aqui amostramos a
  // cada kAtrasoAmostraMs (~20 ms) e so desenhamos a cada kAmostrasPorQuadro
  // amostras, preservando exatamente o periodo de HB_FPS_ANIMACAO no total
  // (kAmostrasPorQuadro * kAtrasoAmostraMs == 1000 / HB_FPS_ANIMACAO).
  const int kAmostrasPorQuadro = 5;
  const int kAtrasoAmostraMs = (1000 / HB_FPS_ANIMACAO) / kAmostrasPorQuadro;
  for (int i = 0; i < kAmostrasPorQuadro; i++) {
    uint16_t tx = 0, ty = 0;
    const uint16_t z = tft.getTouchRawZ();
    if (z >= hb::kLimiarToque) tft.getTouch(&tx, &ty);
    // O detector precisa ser alimentado toda amostra, inclusive sem toque:
    // ele e' orientado a borda e depende das amostras "sem dedo" para
    // reconhecer a soltura. Alimentar so quando ha toque quebraria todo
    // gesto.
    router.processar(detector.alimentar((int16_t)tx, (int16_t)ty, z, millis()), s);
    if (i < kAmostrasPorQuadro - 1) delay(kAtrasoAmostraMs);
  }

  router.desenhar(s, agora, ms);
}
