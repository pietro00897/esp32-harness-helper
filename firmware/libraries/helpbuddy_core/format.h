#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>

namespace hb {

// "12s" / "4m 12s" / "1h 20m". Nunca vira dias: o buddy mostra sessoes,
// e "27h" e uma informacao mais util que "1d 3h" para quem esqueceu algo rodando.
inline std::string duracaoCurta(uint32_t segundos) {
  char buf[24];
  if (segundos < 60) {
    snprintf(buf, sizeof(buf), "%us", (unsigned)segundos);
  } else if (segundos < 3600) {
    snprintf(buf, sizeof(buf), "%um %us",
             (unsigned)(segundos / 60), (unsigned)(segundos % 60));
  } else {
    snprintf(buf, sizeof(buf), "%uh %um",
             (unsigned)(segundos / 3600), (unsigned)((segundos % 3600) / 60));
  }
  return std::string(buf);
}

// "1h58" / "5m" / "agora". Usado para o reset da janela de 5h.
inline std::string contagemRegressiva(int64_t segundos) {
  if (segundos <= 0) return "agora";
  char buf[24];
  if (segundos < 3600) {
    snprintf(buf, sizeof(buf), "%dm", (int)(segundos / 60));
  } else {
    snprintf(buf, sizeof(buf), "%lldh%02d",
             (long long)(segundos / 3600), (int)((segundos % 3600) / 60));
  }
  return std::string(buf);
}

// Trava um percentual em [0,100] no momento de desenhar. O daemon ainda nao
// existe; o primeiro valor invalido acima de 100 (bug, corrupcao, ou so um
// campo mal calculado) pintaria uma barra mais larga que o proprio contorno,
// por cima do rotulo vizinho. Usado em sessionPct, weekPct e contextPct em
// todas as telas que desenham barra.
inline uint8_t clampPct(int valor) {
  if (valor < 0) return 0;
  if (valor > 100) return 100;
  return (uint8_t)valor;
}

// "847" / "12.3k" / "1.4M". Contagem de tokens acumulada de uma sessao pode
// passar de um milhao com facilidade (cache_read soma a cada turno) -- o
// numero cru ficaria ilegivel no espaco de um cartao.
inline std::string tokensCurto(uint32_t total) {
  char buf[16];
  if (total < 1000) {
    snprintf(buf, sizeof(buf), "%u", (unsigned)total);
  } else if (total < 1000000) {
    snprintf(buf, sizeof(buf), "%.1fk", total / 1000.0);
  } else {
    snprintf(buf, sizeof(buf), "%.1fM", total / 1000000.0);
  }
  return std::string(buf);
}

// Corta com til no fim. O til ocupa um dos caracteres do limite.
inline std::string truncar(const std::string& s, size_t maximo) {
  if (maximo == 0) return "";
  if (s.size() <= maximo) return s;
  return s.substr(0, maximo - 1) + "~";
}

}  // namespace hb
