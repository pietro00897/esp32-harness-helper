#!/usr/bin/env bash
# Compila, grava e verifica os testes de logica no ESP32.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
PORT="${1:-COM13}"
LOG="$ROOT/.test_output.txt"

bash "$ROOT/build.sh" test_logic "$PORT"

powershell -NoProfile -Command "
\$p = New-Object System.IO.Ports.SerialPort '$PORT',115200,'None',8,'one'
\$p.ReadTimeout = 1000
\$p.DtrEnable = \$false; \$p.RtsEnable = \$false
\$p.Open()
Start-Sleep -Milliseconds 200
\$p.RtsEnable = \$true; Start-Sleep -Milliseconds 150; \$p.RtsEnable = \$false
Start-Sleep -Seconds 6
\$p.ReadExisting() | Out-File -FilePath '$LOG' -Encoding utf8
\$p.Close()
"

echo '--- saida dos testes ---'
grep -E 'FAIL|RESULT' "$LOG" || true
if grep -q 'RESULT: OK' "$LOG"; then
  echo 'TESTES PASSARAM'
else
  echo 'TESTES FALHARAM'; exit 1
fi
