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
  // Tres agentes falsos, um de cada arte: o Clawd, o cavaleiro e o
  // distintivo generico de uma harness que o firmware nao conhece. E o unico
  // jeito de julgar o visual das tres sem daemon nenhum.
  demoEstado.n = 3;
  demoEstado.conectado = true;
  demoEstado.agentes[0].id = "claude";
  demoEstado.agentes[0].nome = "CLAUDE";
  demoEstado.agentes[0].model = "Opus 5";
  demoEstado.agentes[1].id = "hermes";
  demoEstado.agentes[1].nome = "HERMES";
  demoEstado.agentes[1].model = "Hermes 4 70B";
  demoEstado.agentes[2].id = "antigravity";
  demoEstado.agentes[2].nome = "ANTIGRAVITY";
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
  // So o Claude tem NEEDS_YOU: nem o Hermes nem o Antigravity expoem
  // "esperando aprovacao" (ver hermes.js e antigravity.js no daemon), entao
  // dar o mesmo ciclo aos tres faria o demo mostrar uma borda ambar pulsando
  // por um agente que nunca produz esse estado de verdade.
  static const hb::State cicloClaude[] = {hb::State::WORKING, hb::State::NEEDS_YOU,
                                          hb::State::DONE, hb::State::IDLE,
                                          hb::State::DISCONNECTED};
  static const hb::State cicloOutros[] = {hb::State::WORKING, hb::State::DONE,
                                          hb::State::IDLE, hb::State::DISCONNECTED};
  const int i = (ms / 6000) % 5;
  const int j = (ms / 6000) % 4;
  const int k = (ms / 6000 + 2) % 4;   // defasado, para nao pulsarem juntos
  if (demoEstado.agentes[0].state != cicloClaude[i]) {
    demoEstado.agentes[0].state = cicloClaude[i];
    demoEstado.agentes[0].since = demoEpoch;
    demoEstado.agentes[0].tool = (cicloClaude[i] == hb::State::WORKING) ? "Bash" : "";
    demoEstado.agentes[0].project = "Esp32";
    demoEstado.agentes[0].sessions = 2;
    demoEstado.agentes[0].contextPct = 34;
    demoEstado.agentes[0].message = "Permitir rodar git push?";
    demoEstado.agentes[0].usage.presente = true;
    demoEstado.agentes[0].usage.sessionPct = 62;
    demoEstado.agentes[0].usage.resetsAt = demoEpoch + 7080;
    demoEstado.agentes[0].usage.coletadoEm = demoEpoch;
  }
  if (demoEstado.agentes[1].state != cicloOutros[j]) {
    demoEstado.agentes[1].state = cicloOutros[j];
    demoEstado.agentes[1].since = demoEpoch;
    demoEstado.agentes[1].sessions = 1;
    demoEstado.agentes[1].tokens = 4689993;
  }
  if (demoEstado.agentes[2].state != cicloOutros[k]) {
    demoEstado.agentes[2].state = cicloOutros[k];
    demoEstado.agentes[2].since = demoEpoch;
    demoEstado.agentes[2].sessions = 2;
    demoEstado.agentes[2].tool = "qa_specialist";
    demoEstado.agentes[2].project = "TutorIA";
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
    for (uint8_t i = 0; i < s.n; i++) s.agentes[i].state = hb::State::DISCONNECTED;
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
    const hb::Gesto g = detector.alimentar((int16_t)tx, (int16_t)ty, z, millis());
    router.processar(g, s, detector.toqueX(), detector.toqueY());
    if (i < kAmostrasPorQuadro - 1) delay(kAtrasoAmostraMs);
  }

  // Recalibracao pedida pelo botao do diagnostico. Roda aqui, fora do laco de
  // amostragem, porque bloqueia por varios segundos esperando os quatro
  // toques -- alimentar o detector no meio disso nao faria sentido.
  if (router.consumirPedidoRecalibrar()) {
    touchcal::executar(tft);
    uint16_t cal[5];
    // Aplica ja as constantes novas: sem isto o toque continuaria usando a
    // calibracao velha ate o proximo boot, e o teste logo apos calibrar
    // (justamente a hora em que o usuario quer conferir) mentiria.
    if (touchcal::carregar(cal)) tft.setTouch(cal);
    // Detector zerado: o dedo ficou encostado durante a calibracao e o
    // relogio andou segundos dentro dela. Sem isto o primeiro gesto depois
    // de calibrar sairia errado (uma soltura fantasma, ou um TOQUE_LONGO
    // disparado pelo tempo que passou dentro do calibrateTouch).
    detector = hb::DetectorGesto();
    router.repintarTudo();
  }

  router.desenhar(s, agora, ms);
}
