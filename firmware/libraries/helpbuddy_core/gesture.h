#pragma once
#include <stdint.h>
#include <stdlib.h>

namespace hb {

enum class Gesto : uint8_t { NENHUM, TOQUE, SWIPE_ESQ, SWIPE_DIR, TOQUE_LONGO };

static const uint16_t kLimiarToque   = 600;  // medido: ruido 2-32, toque 1700+
// 40, nao 60 (1/4 da tela): 60px exigia arrastar quase um terco da largura
// pra contar como swipe, e comecando do meio da tela sobrava pouco espaco
// fisico pra isso -- o gesto ficava dificil demais na pratica. 40 ainda e
// bem mais que o ruido de um toque parado.
static const int16_t  kMinSwipePx    = 40;
static const uint32_t kMsToqueLongo  = 2000;

class DetectorGesto {
 public:
  // Coordenadas ja em pixels de tela. z abaixo do limiar significa "sem dedo".
  Gesto alimentar(int16_t x, int16_t y, uint16_t z, uint32_t ms) {
    const bool tocando = (z >= kLimiarToque);

    if (tocando && !ativo_) {          // borda de descida: dedo encostou
      ativo_ = true;
      longoDisparado_ = false;
      x0_ = x; y0_ = y; ms0_ = ms;
      xUlt_ = x; yUlt_ = y;
      return Gesto::NENHUM;
    }

    if (tocando && ativo_) {           // arrastando
      xUlt_ = x; yUlt_ = y;
      if (!longoDisparado_ && (ms - ms0_) >= kMsToqueLongo &&
          abs(x - x0_) < kMinSwipePx && abs(y - y0_) < kMinSwipePx) {
        longoDisparado_ = true;
        return Gesto::TOQUE_LONGO;
      }
      return Gesto::NENHUM;
    }

    if (!tocando && ativo_) {           // borda de subida: dedo soltou
      ativo_ = false;
      if (longoDisparado_) return Gesto::NENHUM;  // ja foi consumido pelo longo

      const int16_t dx = xUlt_ - x0_;
      const int16_t dy = yUlt_ - y0_;
      // Swipe so conta se for predominantemente horizontal.
      if (abs(dx) >= kMinSwipePx && abs(dx) > abs(dy)) {
        return (dx < 0) ? Gesto::SWIPE_ESQ : Gesto::SWIPE_DIR;
      }
      return Gesto::TOQUE;
    }

    return Gesto::NENHUM;
  }

  // Onde o dedo estava na ultima amostra em que havia dedo. Valida no quadro
  // em que alimentar() devolve TOQUE: e' a posicao imediatamente antes de
  // soltar, que e' o que um alvo de toque (ex.: o botao de recalibrar do
  // diagnostico) precisa saber. Os gestos em si nunca dependem de posicao
  // absoluta -- so de deslocamento -- entao isto existe exclusivamente para
  // quem desenha botoes.
  int16_t toqueX() const { return xUlt_; }
  int16_t toqueY() const { return yUlt_; }

 private:
  bool ativo_ = false;
  bool longoDisparado_ = false;
  int16_t x0_ = 0, y0_ = 0, xUlt_ = 0, yUlt_ = 0;
  uint32_t ms0_ = 0;
};

}  // namespace hb
