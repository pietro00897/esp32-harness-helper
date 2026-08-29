#pragma once
#include <TFT_eSPI.h>
#include <stdint.h>

// Calibracao do touch resistivo (XPT2046) persistida na NVS, para que o
// usuario calibre uma unica vez. Nada aqui entra em helpbuddy_core: usa
// TFT_eSPI e Preferences diretamente.
namespace touchcal {

// Le as 5 constantes gravadas anteriormente em `dados`. Retorna false (e nao
// mexe em `dados`) se a NVS estiver vazia, o namespace nao abrir, ou o
// numero de bytes gravados nao bater com sizeof(dados) — nunca aplique
// `dados` quando isto retornar false.
bool carregar(uint16_t dados[5]);

// Grava as 5 constantes na NVS, sobrescrevendo qualquer valor anterior.
void salvar(const uint16_t dados[5]);

// Remove a calibracao gravada, forcando uma nova calibracao no proximo boot.
void limpar();

// Roda a rotina bloqueante de calibracao do TFT_eSPI (o usuario toca os 4
// cantos), desenha as instrucoes na tela e salva o resultado na NVS.
void executar(TFT_eSPI& tft);

}  // namespace touchcal
