#!/usr/bin/env bash
# Compila e (opcionalmente) grava o teste de bancada do display.
#   ./build.sh <freq_hz> [porta]     ex: ./build.sh 27000000 COM13
# Sem porta, so compila.
set -euo pipefail

FREQ="${1:-27000000}"
PORT="${2:-}"
CLI="/c/Users/pedro/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
SKETCH="$(cd "$(dirname "$0")" && pwd)/display_smoke"
FQBN="esp32:esp32:esp32"

# Config do TFT_eSPI por flags de compilacao, para nao editar arquivos dentro
# da biblioteca (User_Setup.h). Assim a configuracao mora no repositorio.
FLAGS="-DUSER_SETUP_LOADED=1 -DILI9341_DRIVER=1"
FLAGS="$FLAGS -DTFT_MISO=19 -DTFT_MOSI=23 -DTFT_SCLK=18"
FLAGS="$FLAGS -DTFT_CS=22 -DTFT_DC=21 -DTFT_RST=27"
FLAGS="$FLAGS -DTOUCH_CS=33"
FLAGS="$FLAGS -DLOAD_GLCD=1 -DLOAD_FONT2=1 -DLOAD_FONT4=1 -DLOAD_GFXFF=1"
FLAGS="$FLAGS -DSPI_FREQUENCY=$FREQ"
FLAGS="$FLAGS -DSPI_READ_FREQUENCY=20000000"
FLAGS="$FLAGS -DSPI_TOUCH_FREQUENCY=2500000"

echo ">>> compilando a $((FREQ/1000000)) MHz"
"$CLI" compile --fqbn "$FQBN" \
  --build-property "compiler.cpp.extra_flags=$FLAGS" \
  --build-property "compiler.c.extra_flags=$FLAGS" \
  "$SKETCH"

if [ -n "$PORT" ]; then
  echo ">>> gravando em $PORT"
  "$CLI" upload -p "$PORT" --fqbn "$FQBN" "$SKETCH"
fi
