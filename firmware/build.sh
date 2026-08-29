#!/usr/bin/env bash
# ./build.sh <nome_do_sketch> [porta]    ex: ./build.sh helpbuddy COM13
set -euo pipefail
SKETCH_NAME="${1:?informe o sketch: helpbuddy ou test_logic}"
PORT="${2:-}"
ROOT="$(cd "$(dirname "$0")" && pwd)"
CLI="/c/Users/pedro/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
# PartitionScheme=huge_app (3MB app / no OTA / 1MB SPIFFS): o build real do
# helpbuddy passou de ~57% para ~112% do app padrao de 1.2MB assim que a
# Task 14 liga net::Cliente de verdade (WiFi + WebSocketsClient + ArduinoJson
# arrastam bastante codigo que antes nunca era referenciado por nenhum
# sketch completo). O app padrao nao cabe mais; huge_app cabe com folga e
# nao afeta test_logic, que e bem menor.
FQBN="esp32:esp32:esp32:PartitionScheme=huge_app"

FLAGS="-DUSER_SETUP_LOADED=1 -DILI9341_DRIVER=1"
FLAGS="$FLAGS -DTFT_MISO=19 -DTFT_MOSI=23 -DTFT_SCLK=18"
FLAGS="$FLAGS -DTFT_CS=22 -DTFT_DC=21 -DTFT_RST=27 -DTOUCH_CS=33"
FLAGS="$FLAGS -DLOAD_GLCD=1 -DLOAD_FONT2=1 -DLOAD_FONT4=1 -DLOAD_FONT6=1 -DLOAD_GFXFF=1 -DSMOOTH_FONT=1"
FLAGS="$FLAGS -DSPI_FREQUENCY=40000000 -DSPI_READ_FREQUENCY=20000000 -DSPI_TOUCH_FREQUENCY=2500000"

"$CLI" compile --fqbn "$FQBN" \
  --libraries "$ROOT/libraries" \
  --build-property "compiler.cpp.extra_flags=$FLAGS" \
  --build-property "compiler.c.extra_flags=$FLAGS" \
  "$ROOT/$SKETCH_NAME"

if [ -n "$PORT" ]; then
  "$CLI" upload -p "$PORT" --fqbn "$FQBN" "$ROOT/$SKETCH_NAME"
fi
