#include "touchcal.h"

#include <Preferences.h>
#include <string.h>

namespace touchcal {

static const char* kNamespace = "helpbuddy";
static const char* kChave = "touchcal";

bool carregar(uint16_t dados[5]) {
  Preferences p;
  if (!p.begin(kNamespace, true)) return false;

  const size_t esperado = 5 * sizeof(uint16_t);
  const size_t n = p.getBytesLength(kChave);
  bool ok = false;
  if (n == esperado) {
    uint16_t tmp[5];
    const size_t lidos = p.getBytes(kChave, tmp, sizeof(tmp));
    if (lidos == sizeof(tmp)) {
      memcpy(dados, tmp, sizeof(tmp));
      ok = true;
    }
  }
  p.end();
  return ok;
}

void salvar(const uint16_t dados[5]) {
  Preferences p;
  if (!p.begin(kNamespace, false)) return;
  p.putBytes(kChave, dados, 5 * sizeof(uint16_t));
  p.end();
}

void limpar() {
  Preferences p;
  if (!p.begin(kNamespace, false)) return;
  p.remove(kChave);
  p.end();
}

void executar(TFT_eSPI& tft) {
  uint16_t dados[5];
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Calibracao do toque", 12, 40, 2);
  tft.drawString("Toque no centro de cada", 12, 60, 2);
  tft.drawString("mira, um canto de cada vez", 12, 78, 2);
  tft.calibrateTouch(dados, TFT_MAGENTA, TFT_BLACK, 15);
  salvar(dados);
  tft.fillScreen(TFT_BLACK);
  tft.drawString("Calibrado e salvo", 12, 40, 2);
  delay(1200);
}

}  // namespace touchcal
