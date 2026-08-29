#pragma once
#include <TFT_eSPI.h>

#include "agent_state.h"

namespace ui {

// Desenha um sprite RGB565 com mascara de 1 bit. Pixels mascarados recebem
// `fundo`, e nao sao pulados: pular deixaria rastro do frame anterior.
void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo);

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharHermes(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharDiagnostico(TFT_eSPI& tft, const char* ssid, const char* ip,
                         uint32_t uptimeSeg, bool conectado);

}  // namespace ui
