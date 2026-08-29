#pragma once
#include <stdint.h>

#include "agent_state.h"

namespace hb {

// RGB888 -> RGB565, o formato nativo do ILI9341.
inline constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

struct Tema {
  uint16_t fundo;
  uint16_t texto;
  uint16_t textoFraco;
  uint16_t acento;   // cor da marca, usada na faixa do titulo
  const char* nome;
};

// Claude: coral sobre fundo escuro quente. A paleta da marca e coral/creme,
// mas fundo claro numa TN de 2.4" lava a imagem e incomoda a noite, entao o
// creme vira a cor do texto e o fundo herda o quase-preto da marca.
inline const Tema& temaClaude() {
  static const Tema t{
      rgb565(0x1A, 0x17, 0x14),  // fundo quase preto quente
      rgb565(0xF0, 0xEE, 0xE6),  // creme
      rgb565(0xB0, 0xA6, 0x98),  // creme apagado (clareado: 0x8A8278 sumia na TN)
      rgb565(0xD9, 0x77, 0x57),  // coral
      "CLAUDE CODE"};
  return t;
}

// Hermes: azul profundo e dourado, tirados do mascote oficial.
inline const Tema& temaHermes() {
  static const Tema t{
      rgb565(0x0B, 0x12, 0x2A),  // azul quase preto
      rgb565(0xE8, 0xEC, 0xF5),  // branco azulado
      rgb565(0x9C, 0xA8, 0xC8),  // azul acinzentado (clareado pelo mesmo motivo)
      rgb565(0xD4, 0xAF, 0x37),  // dourado
      "HERMES"};
  return t;
}

inline uint16_t corDeEstado(State s) {
  switch (s) {
    case State::WORKING:   return rgb565(0x38, 0xBD, 0xF8);  // ciano
    case State::NEEDS_YOU: return rgb565(0xF5, 0xA5, 0x24);  // ambar
    case State::DONE:      return rgb565(0x4A, 0xDE, 0x80);  // verde
    case State::IDLE:      return rgb565(0x8C, 0x9C, 0xB4);  // cinza-azulado
    default:               return rgb565(0x78, 0x78, 0x78);  // cinza morto
  }
}

inline const char* rotuloDeEstado(State s) {
  switch (s) {
    case State::WORKING:   return "TRABALHANDO";
    case State::NEEDS_YOU: return "PRECISA DE VOCE";
    case State::DONE:      return "TERMINOU";
    case State::IDLE:      return "LIVRE";
    default:               return "SEM CONEXAO";
  }
}

// Periodo do pulso em ms. 0 = estatico.
inline uint16_t pulsoDoEstado(State s) {
  switch (s) {
    case State::WORKING:   return 1600;  // respiracao lenta
    case State::NEEDS_YOU: return 600;   // insistente
    case State::DONE:      return 900;   // rapido, desacelera com a idade
    default:               return 0;
  }
}

}  // namespace hb
