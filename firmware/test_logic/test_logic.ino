#include "format.h"
#include "agent_state.h"

static int hb_total = 0;
static int hb_falhas = 0;

#define HB_CHECK(cond, nome)                    \
  do {                                          \
    hb_total++;                                 \
    if (!(cond)) {                              \
      hb_falhas++;                              \
      Serial.printf("FAIL  %s  (%s:%d)\n", nome, __FILE__, __LINE__); \
    }                                           \
  } while (0)

#define HB_REPORT()                                                     \
  do {                                                                  \
    Serial.printf("RESULT: %s  (%d/%d)\n",                              \
                  hb_falhas == 0 ? "OK" : "FALHOU",                     \
                  hb_total - hb_falhas, hb_total);                      \
  } while (0)

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("\n=== helpbuddy :: testes de logica ===");

  // format.h :: duracaoCurta
  HB_CHECK(hb::duracaoCurta(0)    == "0s",      "duracao 0s");
  HB_CHECK(hb::duracaoCurta(45)   == "45s",     "duracao 45s");
  HB_CHECK(hb::duracaoCurta(60)   == "1m 0s",   "duracao 1m exato");
  HB_CHECK(hb::duracaoCurta(252)  == "4m 12s",  "duracao 4m 12s");
  HB_CHECK(hb::duracaoCurta(3600) == "1h 0m",   "duracao 1h exato");
  HB_CHECK(hb::duracaoCurta(4800) == "1h 20m",  "duracao 1h 20m");
  HB_CHECK(hb::duracaoCurta(86400)== "24h 0m",  "duracao nao vira dias");

  // format.h :: contagemRegressiva (negativo = ja passou)
  HB_CHECK(hb::contagemRegressiva(7080) == "1h58", "regressiva 1h58");
  HB_CHECK(hb::contagemRegressiva(300)  == "5m",   "regressiva 5m");
  HB_CHECK(hb::contagemRegressiva(0)    == "agora","regressiva zero");
  HB_CHECK(hb::contagemRegressiva(-10)  == "agora","regressiva passada");
  // 3000000000 h alem do limite de int32 (~2147483647): a truncagem antiga
  // para (int) faria isso dar overflow. 3000000000*3600 + 1800s => "3000000000h30".
  HB_CHECK(hb::contagemRegressiva(10800000001800LL) == "3000000000h30", "regressiva alem de int32");

  // format.h :: truncar
  HB_CHECK(hb::truncar("Esp32", 10)            == "Esp32",      "truncar curto");
  HB_CHECK(hb::truncar("AtendimentoGabriel", 8)== "Atendim~",   "truncar longo");
  HB_CHECK(hb::truncar("", 5)                  == "",           "truncar vazio");

  // agent_state.h :: decaimento de DONE
  {
    hb::AgentState a;
    a.state = hb::State::DONE;
    a.since = 1000;
    HB_CHECK(hb::estadoEfetivo(a, 1000) == hb::State::DONE,  "DONE recem-chegado");
    HB_CHECK(hb::estadoEfetivo(a, 1089) == hb::State::DONE,  "DONE aos 89s");
    HB_CHECK(hb::estadoEfetivo(a, 1090) == hb::State::IDLE,  "DONE decai aos 90s");
    HB_CHECK(hb::estadoEfetivo(a, 5000) == hb::State::IDLE,  "DONE decaido ha muito");
  }

  // Outros estados nao decaem
  {
    hb::AgentState a;
    a.state = hb::State::WORKING;
    a.since = 1000;
    HB_CHECK(hb::estadoEfetivo(a, 99999) == hb::State::WORKING, "WORKING nao decai");
    a.state = hb::State::NEEDS_YOU;
    HB_CHECK(hb::estadoEfetivo(a, 99999) == hb::State::NEEDS_YOU, "NEEDS_YOU nao decai");
  }

  // agent_state.h :: timeout do daemon derruba tudo para DISCONNECTED
  {
    hb::AppState s;
    s.claude.state = hb::State::WORKING; s.claude.since = 1000;
    s.hermes.state = hb::State::IDLE;    s.hermes.since = 1000;

    hb::AppState ok = hb::aplicarTempo(s, 1029, 1000);
    HB_CHECK(ok.claude.state == hb::State::WORKING, "29s de silencio ainda vale");

    hb::AppState morto = hb::aplicarTempo(s, 1030, 1000);
    HB_CHECK(morto.claude.state == hb::State::DISCONNECTED, "30s derruba claude");
    HB_CHECK(morto.hermes.state == hb::State::DISCONNECTED, "30s derruba hermes");
    HB_CHECK(morto.conectado == false,                      "30s marca desconectado");
  }

  // Timeout tem precedencia sobre o decaimento, e "since" marca a transicao
  // para DISCONNECTED (nao o instante de um estado anterior, nem e resetado
  // a cada chamada subsequente enquanto ja desconectado).
  {
    hb::AppState s;
    s.claude.state = hb::State::DONE; s.claude.since = 1000;
    hb::AppState r = hb::aplicarTempo(s, 1200, 1000);
    HB_CHECK(r.claude.state == hb::State::DISCONNECTED, "timeout vence decaimento");
    HB_CHECK(r.claude.since == 1200, "since marca o instante da transicao para DISCONNECTED");

    hb::AppState r2 = hb::aplicarTempo(r, 1500, 1000);
    HB_CHECK(r2.claude.state == hb::State::DISCONNECTED, "continua desconectado");
    HB_CHECK(r2.claude.since == 1200, "since nao reseta a cada frame ja desconectado");
  }

  HB_REPORT();
}

void loop() {}
