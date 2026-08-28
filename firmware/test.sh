#!/usr/bin/env bash
# Compila, grava e verifica os testes de logica no ESP32.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
PORT="${1:-COM13}"
LOG="$ROOT/.test_output.txt"
LOG_WIN="$(cygpath -w "$LOG")"

bash "$ROOT/build.sh" test_logic "$PORT"

powershell -NoProfile -Command "
\$p = New-Object System.IO.Ports.SerialPort '$PORT',115200,'None',8,'one'
\$p.ReadTimeout = 1000
\$p.DtrEnable = \$false; \$p.RtsEnable = \$false
\$p.Open()
Start-Sleep -Milliseconds 200
\$p.RtsEnable = \$true; Start-Sleep -Milliseconds 150; \$p.RtsEnable = \$false

\$buffer = ''
\$sw = [Diagnostics.Stopwatch]::StartNew()
while (\$sw.Elapsed.TotalSeconds -lt 30) {
  try { \$chunk = \$p.ReadExisting() } catch { \$chunk = '' }
  if (\$chunk) { \$buffer += \$chunk }
  if (\$buffer -match 'RESULT:') { break }
  Start-Sleep -Milliseconds 200
}

\$buffer | Out-File -FilePath '$LOG_WIN' -Encoding utf8
\$p.Close()
"

echo '--- saida dos testes ---'
grep -E 'FAIL|RESULT' "$LOG" || true
if grep -q 'RESULT: OK' "$LOG"; then
  echo 'TESTES PASSARAM'
else
  echo 'TESTES FALHARAM'; exit 1
fi
