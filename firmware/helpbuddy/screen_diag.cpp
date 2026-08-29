#include "ui.h"

#include "config.h"

namespace ui {

// Stub minimo: a tela real (rede, uptime, estado de conexao) e do Task 14.
// Existe aqui so para o Router ter algo para desenhar quando o toque longo
// alterna o modo diagnostico - sem isso a build linka mas nunca resolve o
// simbolo, porque ui.h ja declara a funcao desde este task.
void desenharDiagnostico(TFT_eSPI& tft, const char* /*ssid*/, const char* /*ip*/,
                         uint32_t /*uptimeSeg*/, bool /*conectado*/) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("DIAGNOSTICO", HB_LARGURA / 2, HB_ALTURA / 2, 4);
  tft.setTextDatum(TL_DATUM);
}

}  // namespace ui
