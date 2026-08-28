#pragma once
#include <stdint.h>
#include <string>

namespace hb {

// Formata segundos como "12s", "4m 12s", "1h 20m".
std::string duracaoCurta(uint32_t segundos);

}  // namespace hb
