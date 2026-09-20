#pragma once
#include <stdint.h>

namespace hb {

// Alvos de toque desenhados nas telas. Ficam aqui, e nao em ui.h, porque o
// teste de acerto e' logica pura e precisa rodar em test_logic -- que roda no
// ESP32 sem TFT_eSPI, e ui.h arrasta o display inteiro junto. Mesma regra que
// ja vale para kMinSwipePx em gesture.h: constante em pixels pode viver no
// core, desde que nada de hardware venha junto.
struct Retangulo {
  int16_t x, y, w, h;
};

inline bool dentroDoRetangulo(const Retangulo& r, int16_t x, int16_t y) {
  return x >= r.x && x < (r.x + r.w) && y >= r.y && y < (r.y + r.h);
}

// Botao "RECALIBRAR TOQUE" da tela de diagnostico (240x320, ver config.h).
// Ocupa 220x58 de proposito: quem aperta este botao esta com o toque mal
// calibrado -- e' exatamente por isso que quer recalibrar -- entao o alvo
// precisa tolerar erro de coordenada. Mesmo assim nao e' infalivel: se a
// calibracao estiver com os eixos invertidos, nenhum alvo parado resolve, e
// resta apagar a NVS pelo PC (ver README).
//
// Vertical: o texto do diagnostico termina em ~188 (linha do SPI, fonte 2) e
// a dica de "toque longo para voltar" comeca em 290. 206..264 cabe no vao sem
// encostar em nenhum dos dois.
static const Retangulo kBotaoRecalibrar = {10, 206, 220, 58};

}  // namespace hb
