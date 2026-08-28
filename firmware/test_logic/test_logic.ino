#include "format.h"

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

  HB_REPORT();
}

void loop() {}
