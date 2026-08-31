// GERADO por tools/gif2grid.js a partir de Clawd-Still.png.
// Nao editar na mao -- rode o conversor de novo.
//
// Uma celula = um pixel de arte. O firmware amplia na hora de desenhar;
// guardar o quadro ja ampliado em RGB565, como antes, custava 34x mais.
#pragma once
#include <stdint.h>

namespace clawd_parado {
static const uint8_t kLargura = 24;
static const uint8_t kAltura = 16;
// Origem do recorte no palco de 55x37 celulas que todas as
// animacoes oficiais compartilham. Desenhar pelo palco, e nao pelo recorte,
// e o que mantem o personagem do mesmo tamanho e no mesmo lugar quando o
// estado muda -- cada animacao tem um recorte de tamanho diferente.
static const uint8_t kOrigemX = 15;
static const uint8_t kOrigemY = 21;
static const uint8_t kNumQuadros = 1;
static const uint16_t kMsPorQuadro = 1000;
static const uint8_t kNumPaleta = 3;
// Indice 0 = transparente.
static const uint16_t kPaleta[3] = {
    0x0000, 0xdbaa, 0x0000
};
static const uint8_t kCelulas[1 * 24 * 16] = {
    // quadro 0
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,2,2,1,1,1,1,1,1,1,1,2,2,1,1,0,0,0,0,
    0,0,0,0,1,1,2,2,1,1,1,1,1,1,1,1,2,2,1,1,0,0,0,0,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,
    0,0,0,0,1,1,0,0,1,1,0,0,0,0,1,1,0,0,1,1,0,0,0,0,
    0,0,0,0,1,1,0,0,1,1,0,0,0,0,1,1,0,0,1,1,0,0,0,0,
    0,0,0,0,1,1,0,0,1,1,0,0,0,0,1,1,0,0,1,1,0,0,0,0,
    0,0,0,0,1,1,0,0,1,1,0,0,0,0,1,1,0,0,1,1,0,0,0,0,
};
}  // namespace clawd_parado
