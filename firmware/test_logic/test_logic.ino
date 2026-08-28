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

  // format.h
  HB_CHECK(hb::duracaoCurta(0) == "0s", "duracao 0s");

  HB_REPORT();
}

void loop() {}
