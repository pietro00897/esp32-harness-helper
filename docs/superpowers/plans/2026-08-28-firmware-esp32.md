# ESP32 Help Buddy — Firmware Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Firmware do ESP32 que exibe o estado do Claude Code e do Hermes Agent em três telas navegáveis por swipe, com mascotes animados, e que se recupera sozinho de qualquer falha de rede.

**Architecture:** Quatro camadas que não se conhecem. Uma biblioteca local de **lógica pura** (sem nenhuma dependência de Arduino) contém modelo de estado, parse do protocolo, reconhecimento de gestos, formatação e tema — e é testada por asserções que rodam no próprio ESP32. Sobre ela, a camada de **render** desenha as telas; a de **rede** mantém o WebSocket; e o `.ino` só amarra as três. O firmware nunca calcula estado: recebe um JSON pronto e desenha.

**Tech Stack:** C++14, Arduino ESP32 core 3.3.11, TFT_eSPI 2.5.43, ArduinoJson 7, arduinoWebSockets, `arduino-cli` 1.5.1 (embutido na Arduino IDE), Node.js 24 (só para converter assets).

**Spec:** `docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md`

## Global Constraints

- **Placa:** ESP32 DevKit V1, 30 pinos, FQBN `esp32:esp32:esp32`, porta `COM13`.
- **Pinos (validados em bancada, não alterar):** `TFT_MISO=19` `TFT_MOSI=23` `TFT_SCLK=18` `TFT_CS=22` `TFT_DC=21` `TFT_RST=27` `TOUCH_CS=33` `T_IRQ=32`. Backlight em `3V3` fixo até o spike 2 concluir; quando concluir, `D26`.
- **`SPI_FREQUENCY=40000000`.** Validado limpo até 80 MHz; 40 MHz é a escolha por margem. Não subir.
- **`SPI_TOUCH_FREQUENCY=2500000`.** O XPT2046 não tolera o clock do display.
- **Configuração do TFT_eSPI é passada por flags `-D` na compilação**, nunca editando `User_Setup.h` dentro da biblioteca. Ver `firmware/build.sh`.
- **Orientação:** retrato, `setRotation(0)`, 240x320.
- **Toda lógica pura vive em `firmware/libraries/helpbuddy_core/` e não pode incluir `<Arduino.h>`, `TFT_eSPI.h`, `WiFi.h` nem qualquer header de hardware.** É essa regra que permite testá-la isoladamente. Um `#include` de Arduino nesses arquivos é um bug de arquitetura, não um detalhe.
- **Limiar de toque:** `z > 600` (medido: ruído de repouso 2-32, toque 1700-3291).
- **Faixa crua do touch medida:** X 314-3731, Y 390-3646.
- **Estados:** `WORKING`, `NEEDS_YOU`, `DONE`, `IDLE`, `DISCONNECTED`. O Hermes nunca emite `NEEDS_YOU`.
- **`DONE` decai para `IDLE` após 90 s.** `DISCONNECTED` após 30 s sem mensagem do daemon.
- **Campos ausentes no JSON são legítimos, não erro.** Toda tela precisa desenhar bem com buracos.
- **Textos da interface em português**, sem acentos nas fontes de bitmap do TFT_eSPI (elas não têm glifos acentuados) — usar as fontes suaves carregadas, ou escrever sem acento. Decisão por tela na Task 9.

---

## Estrutura de arquivos

```
firmware/
  build.sh                        # compila/grava qualquer sketch com as flags certas
  test.sh                         # compila+grava o runner, le a serial, verifica PASS
  libraries/helpbuddy_core/       # LOGICA PURA - sem Arduino
    format.h                      # duracao -> "4m 12s", contagem regressiva, truncagem
    agent_state.h                 # enum State, struct AgentState, decaimento e timeouts
    protocol.h                    # JSON -> AppState
    gesture.h                     # amostras de toque -> gesto
    theme.h                       # cores por agente e por estado
  helpbuddy/
    helpbuddy.ino                 # setup/loop, amarra as camadas
    config.h                      # pinos, tempos, endpoints
    net.h / net.cpp               # WiFi + WebSocket + reconexao
    ui.h / ui.cpp                 # router de telas, transicao, auto-navegacao
    screen_claude.cpp             # render da tela do Claude
    screen_hermes.cpp             # render da tela do Hermes
    screen_both.cpp               # render da tela dupla
    screen_diag.cpp               # tela de diagnostico (toque longo)
    touchcal.h / touchcal.cpp     # calibracao + persistencia em NVS
    assets_clawd.h                # sprites RGB565 do Clawd
    assets_hermes.h               # sprites RGB565 do Hermes
  test_logic/
    test_logic.ino                # runner de asserções, roda no ESP32
  tools/
    png2rgb565.js                 # converte PNG -> array C RGB565 + mascara
```

**Por que essa divisão:** `helpbuddy_core` é a única parte com lógica de decisão, e é a única testável — isolá-la é o que torna o resto trivial. Cada `screen_*.cpp` desenha uma tela e nada mais, então mexer no layout do Claude não pode quebrar o do Hermes. `net` e `ui` não se referenciam: ambos falam com o estado, nunca um com o outro.

---

### Task 1: Esqueleto e harness de testes no alvo

Sem isso nada mais é verificável. Entrega: um teste que falha, roda no ESP32, e cuja falha eu consigo ler automaticamente.

**Files:**
- Create: `firmware/build.sh`
- Create: `firmware/test.sh`
- Create: `firmware/libraries/helpbuddy_core/format.h`
- Create: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: nada
- Produces: macros `HB_CHECK(cond, nome)` e `HB_REPORT()`; scripts `build.sh <sketch> <freq> [porta]` e `test.sh`

- [ ] **Step 1: Criar `firmware/build.sh`**

```bash
#!/usr/bin/env bash
# ./build.sh <nome_do_sketch> [porta]    ex: ./build.sh helpbuddy COM13
set -euo pipefail
SKETCH_NAME="${1:?informe o sketch: helpbuddy ou test_logic}"
PORT="${2:-}"
ROOT="$(cd "$(dirname "$0")" && pwd)"
CLI="/c/Users/pedro/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
FQBN="esp32:esp32:esp32"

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
```

- [ ] **Step 2: Criar `firmware/test.sh`**

O script grava o runner, reseta a placa com a porta já aberta (senão a saída do boot se perde) e falha se não vir `RESULT: OK`.

```bash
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
```

- [ ] **Step 3: Escrever o teste que falha**

Crie `firmware/test_logic/test_logic.ino`. As macros vivem aqui, no runner, para que `helpbuddy_core` fique livre de qualquer dependência.

```cpp
#include "format.h"

static int hb_total = 0;
static int hb_falhas = 0;

#define HB_CHECK(cond, nome)                    \
  do {                                          \
    hb_total++;                                 \
    if (!(cond)) {                              \
      hb_falhas++;                              \
      Serial.printf("FAIL  %s  (%s:%d)\n", nome, __FILE__, __LINE__); \
    }                                           \
  } while (0)

#define HB_REPORT()                                                     \
  do {                                                                  \
    Serial.printf("RESULT: %s  (%d/%d)\n",                              \
                  hb_falhas == 0 ? "OK" : "FALHOU",                     \
                  hb_total - hb_falhas, hb_total);                      \
  } while (0)

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("\n=== helpbuddy :: testes de logica ===");

  // format.h
  HB_CHECK(hb::duracaoCurta(0) == "0s", "duracao 0s");

  HB_REPORT();
}

void loop() {}
```

- [ ] **Step 4: Criar `format.h` vazio o suficiente para compilar mas falhar**

```cpp
#pragma once
#include <string>

namespace hb {

// Formata segundos como "12s", "4m 12s", "1h 20m".
std::string duracaoCurta(uint32_t segundos);

}  // namespace hb
```

- [ ] **Step 5: Rodar e confirmar que o build falha por símbolo não definido**

Run: `cd firmware && bash test.sh COM13`
Expected: FALHA na compilação — `undefined reference to 'hb::duracaoCurta'`. Isso confirma que a biblioteca local está sendo encontrada e ligada.

- [ ] **Step 6: Commit**

```bash
git add firmware/build.sh firmware/test.sh firmware/libraries firmware/test_logic
git commit -m "chore(firmware): esqueleto e harness de testes no alvo"
```

---

### Task 2: `format.h` — formatação de tempo e texto

**Files:**
- Modify: `firmware/libraries/helpbuddy_core/format.h`
- Test: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: nada
- Produces: `std::string hb::duracaoCurta(uint32_t)`, `std::string hb::contagemRegressiva(int64_t)`, `std::string hb::truncar(const std::string&, size_t)`

- [ ] **Step 1: Escrever os testes que falham**

Substitua o bloco `// format.h` no `setup()` por:

```cpp
  // format.h :: duracaoCurta
  HB_CHECK(hb::duracaoCurta(0)    == "0s",      "duracao 0s");
  HB_CHECK(hb::duracaoCurta(45)   == "45s",     "duracao 45s");
  HB_CHECK(hb::duracaoCurta(60)   == "1m 0s",   "duracao 1m exato");
  HB_CHECK(hb::duracaoCurta(252)  == "4m 12s",  "duracao 4m 12s");
  HB_CHECK(hb::duracaoCurta(3600) == "1h 0m",   "duracao 1h exato");
  HB_CHECK(hb::duracaoCurta(4800) == "1h 20m",  "duracao 1h 20m");
  HB_CHECK(hb::duracaoCurta(86400)== "24h 0m",  "duracao nao vira dias");

  // format.h :: contagemRegressiva (negativo = ja passou)
  HB_CHECK(hb::contagemRegressiva(7080) == "1h58", "regressiva 1h58");
  HB_CHECK(hb::contagemRegressiva(300)  == "5m",   "regressiva 5m");
  HB_CHECK(hb::contagemRegressiva(0)    == "agora","regressiva zero");
  HB_CHECK(hb::contagemRegressiva(-10)  == "agora","regressiva passada");

  // format.h :: truncar
  HB_CHECK(hb::truncar("Esp32", 10)            == "Esp32",      "truncar curto");
  HB_CHECK(hb::truncar("AtendimentoGabriel", 8)== "Atendim~",   "truncar longo");
  HB_CHECK(hb::truncar("", 5)                  == "",           "truncar vazio");
```

- [ ] **Step 2: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação (`contagemRegressiva` e `truncar` não declaradas).

- [ ] **Step 3: Implementar `format.h`**

Header-only para evitar um `.cpp` na biblioteca local, que o `arduino-cli` compilaria à parte sem as flags.

```cpp
#pragma once
#include <stdint.h>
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
    snprintf(buf, sizeof(buf), "%dh%02d",
             (int)(segundos / 3600), (int)((segundos % 3600) / 60));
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
```

- [ ] **Step 4: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (14/14)`

- [ ] **Step 5: Commit**

```bash
git add firmware/libraries/helpbuddy_core/format.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): formatacao de duracao, contagem regressiva e truncagem"
```

---

### Task 3: `agent_state.h` — modelo de estado, decaimento e timeouts

O coração da lógica. É aqui que `DONE` vira `IDLE` sozinho e que o silêncio do daemon vira `DISCONNECTED`.

**Files:**
- Create: `firmware/libraries/helpbuddy_core/agent_state.h`
- Test: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: nada
- Produces: `enum class hb::State`, `struct hb::AgentState`, `struct hb::AppState`, `hb::State hb::estadoEfetivo(const AgentState&, uint32_t agoraEpoch)`, `hb::AppState hb::aplicarTempo(AppState, uint32_t agoraEpoch, uint32_t epochUltimaMensagem)`

- [ ] **Step 1: Escrever os testes que falham**

Adicione ao `setup()`, depois dos testes de `format.h`:

```cpp
  // agent_state.h :: decaimento de DONE
  {
    hb::AgentState a;
    a.state = hb::State::DONE;
    a.since = 1000;
    HB_CHECK(hb::estadoEfetivo(a, 1000) == hb::State::DONE,  "DONE recem-chegado");
    HB_CHECK(hb::estadoEfetivo(a, 1089) == hb::State::DONE,  "DONE aos 89s");
    HB_CHECK(hb::estadoEfetivo(a, 1090) == hb::State::IDLE,  "DONE decai aos 90s");
    HB_CHECK(hb::estadoEfetivo(a, 5000) == hb::State::IDLE,  "DONE decaido ha muito");
  }

  // Outros estados nao decaem
  {
    hb::AgentState a;
    a.state = hb::State::WORKING;
    a.since = 1000;
    HB_CHECK(hb::estadoEfetivo(a, 99999) == hb::State::WORKING, "WORKING nao decai");
    a.state = hb::State::NEEDS_YOU;
    HB_CHECK(hb::estadoEfetivo(a, 99999) == hb::State::NEEDS_YOU, "NEEDS_YOU nao decai");
  }

  // agent_state.h :: timeout do daemon derruba tudo para DISCONNECTED
  {
    hb::AppState s;
    s.claude.state = hb::State::WORKING; s.claude.since = 1000;
    s.hermes.state = hb::State::IDLE;    s.hermes.since = 1000;

    hb::AppState ok = hb::aplicarTempo(s, 1029, 1000);
    HB_CHECK(ok.claude.state == hb::State::WORKING, "29s de silencio ainda vale");

    hb::AppState morto = hb::aplicarTempo(s, 1030, 1000);
    HB_CHECK(morto.claude.state == hb::State::DISCONNECTED, "30s derruba claude");
    HB_CHECK(morto.hermes.state == hb::State::DISCONNECTED, "30s derruba hermes");
    HB_CHECK(morto.conectado == false,                      "30s marca desconectado");
  }

  // Timeout tem precedencia sobre o decaimento
  {
    hb::AppState s;
    s.claude.state = hb::State::DONE; s.claude.since = 1000;
    hb::AppState r = hb::aplicarTempo(s, 1200, 1000);
    HB_CHECK(r.claude.state == hb::State::DISCONNECTED, "timeout vence decaimento");
  }
```

- [ ] **Step 2: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação — `agent_state.h` não existe.

- [ ] **Step 3: Implementar `agent_state.h`**

```cpp
#pragma once
#include <stdint.h>
#include <string>

namespace hb {

enum class State : uint8_t {
  DISCONNECTED = 0,
  IDLE,
  DONE,
  WORKING,
  NEEDS_YOU,
};

// Segundos que DONE sobrevive antes de virar IDLE.
static const uint32_t kDecaimentoDone = 90;
// Segundos de silencio do daemon antes de assumir que nao sabemos de nada.
static const uint32_t kTimeoutDaemon = 30;

struct Usage {
  bool presente = false;
  uint8_t sessionPct = 0;
  uint8_t weekPct = 0;
  uint32_t resetsAt = 0;   // epoch
  uint32_t coletadoEm = 0; // epoch da coleta; usado para esmaecer dado velho
};

struct AgentState {
  State state = State::DISCONNECTED;
  uint32_t since = 0;        // epoch em que entrou neste estado
  std::string tool;          // vazio = sem ferramenta
  std::string project;
  std::string model;
  std::string message;       // texto da notificacao, quando NEEDS_YOU
  uint8_t sessions = 0;
  int16_t contextPct = -1;   // -1 = desconhecido
  Usage usage;
};

struct AppState {
  AgentState claude;
  AgentState hermes;
  bool conectado = false;
  uint32_t recebidoEm = 0;   // epoch da ultima mensagem do daemon
};

// Aplica apenas o decaimento de DONE. Nao conhece timeout de rede.
inline State estadoEfetivo(const AgentState& a, uint32_t agoraEpoch) {
  if (a.state == State::DONE && agoraEpoch >= a.since + kDecaimentoDone) {
    return State::IDLE;
  }
  return a.state;
}

// Aplica timeout de daemon e, se ainda conectado, o decaimento de cada agente.
// O timeout vence: sem noticias, nao afirmamos nada sobre os agentes.
inline AppState aplicarTempo(AppState s, uint32_t agoraEpoch,
                             uint32_t epochUltimaMensagem) {
  const bool vivo = (agoraEpoch < epochUltimaMensagem + kTimeoutDaemon);
  s.conectado = vivo;
  if (!vivo) {
    s.claude.state = State::DISCONNECTED;
    s.hermes.state = State::DISCONNECTED;
    return s;
  }
  s.claude.state = estadoEfetivo(s.claude, agoraEpoch);
  s.hermes.state = estadoEfetivo(s.hermes, agoraEpoch);
  return s;
}

}  // namespace hb
```

- [ ] **Step 4: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (25/25)`

- [ ] **Step 5: Commit**

```bash
git add firmware/libraries/helpbuddy_core/agent_state.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): modelo de estado com decaimento de DONE e timeout de daemon"
```

---

### Task 4: `protocol.h` — parse do JSON do daemon

O requisito difícil não é o caminho feliz: é **campos ausentes serem legítimos**. O Hermes não tem `usage`; um agente pode não ter `tool`.

**Files:**
- Create: `firmware/libraries/helpbuddy_core/protocol.h`
- Test: `firmware/test_logic/test_logic.ino`
- Modify: `firmware/test_logic/test_logic.ino` (incluir ArduinoJson)

**Interfaces:**
- Consumes: `hb::AppState`, `hb::AgentState` (Task 3)
- Produces: `bool hb::parsear(const char* json, size_t tamanho, AppState& destino)` — devolve `false` e **não modifica** `destino` se o JSON for inválido

- [ ] **Step 1: Instalar a dependência**

```bash
CLI="/c/Users/pedro/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
"$CLI" lib install "ArduinoJson"
```

- [ ] **Step 2: Escrever os testes que falham**

```cpp
  // protocol.h :: caminho completo
  {
    const char* j = "{\"t\":1756400000,\"agents\":{"
      "\"claude\":{\"state\":\"WORKING\",\"since\":1756399880,\"tool\":\"Bash\","
        "\"project\":\"Esp32\",\"sessions\":2,\"model\":\"Opus 5\",\"context_pct\":34,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1756412400,\"week_pct\":41}},"
      "\"hermes\":{\"state\":\"IDLE\",\"since\":1756398000,\"model\":\"Hermes 4 70B\","
        "\"context_pct\":12,\"sessions\":0}}}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse valido");
    HB_CHECK(s.claude.state == hb::State::WORKING, "claude WORKING");
    HB_CHECK(s.claude.tool == "Bash",              "claude tool");
    HB_CHECK(s.claude.project == "Esp32",          "claude project");
    HB_CHECK(s.claude.sessions == 2,               "claude sessions");
    HB_CHECK(s.claude.contextPct == 34,            "claude contexto");
    HB_CHECK(s.claude.usage.presente,              "claude usage presente");
    HB_CHECK(s.claude.usage.sessionPct == 62,      "claude usage 62");
    HB_CHECK(s.claude.usage.resetsAt == 1756412400,"claude resets_at");
    HB_CHECK(s.recebidoEm == 1756400000,           "timestamp da mensagem");
  }

  // Campos ausentes sao legitimos
  {
    const char* j = "{\"t\":100,\"agents\":{"
      "\"claude\":{\"state\":\"IDLE\",\"since\":50},"
      "\"hermes\":{\"state\":\"IDLE\",\"since\":50}}}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s),   "parse minimo");
    HB_CHECK(s.claude.tool.empty(),          "tool ausente vira vazio");
    HB_CHECK(s.claude.contextPct == -1,      "contexto ausente vira -1");
    HB_CHECK(s.claude.usage.presente == false, "usage ausente");
    HB_CHECK(s.hermes.usage.presente == false, "hermes nunca tem usage");
  }

  // Estado desconhecido nao derruba o parse: vira DISCONNECTED
  {
    const char* j = "{\"t\":100,\"agents\":{\"claude\":{\"state\":\"BANANA\",\"since\":1},"
                    "\"hermes\":{\"state\":\"IDLE\",\"since\":1}}}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse com estado invalido");
    HB_CHECK(s.claude.state == hb::State::DISCONNECTED, "estado invalido vira DISCONNECTED");
  }

  // JSON invalido nao modifica o destino
  {
    hb::AppState s;
    s.claude.state = hb::State::WORKING;
    s.claude.tool = "Edit";
    const char* lixo = "{isso nao e json";
    HB_CHECK(hb::parsear(lixo, strlen(lixo), s) == false, "json invalido recusado");
    HB_CHECK(s.claude.state == hb::State::WORKING, "estado anterior preservado");
    HB_CHECK(s.claude.tool == "Edit",              "tool anterior preservada");
  }
```

- [ ] **Step 3: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação — `protocol.h` não existe.

- [ ] **Step 4: Implementar `protocol.h`**

```cpp
#pragma once
#include <ArduinoJson.h>
#include <string.h>

#include <string>

#include "agent_state.h"

namespace hb {

inline State estadoDeTexto(const char* s) {
  if (!s) return State::DISCONNECTED;
  if (!strcmp(s, "WORKING"))      return State::WORKING;
  if (!strcmp(s, "NEEDS_YOU"))    return State::NEEDS_YOU;
  if (!strcmp(s, "DONE"))         return State::DONE;
  if (!strcmp(s, "IDLE"))         return State::IDLE;
  if (!strcmp(s, "DISCONNECTED")) return State::DISCONNECTED;
  return State::DISCONNECTED;  // desconhecido: preferimos "nao sei" a inventar
}

inline void lerAgente(JsonObjectConst o, AgentState& a, uint32_t recebidoEm) {
  a = AgentState();  // zera: campo ausente significa ausente, nao "o de antes"
  a.state      = estadoDeTexto(o["state"] | (const char*)nullptr);
  a.since      = o["since"]   | 0u;
  a.tool       = o["tool"]    | "";
  a.project    = o["project"] | "";
  a.model      = o["model"]   | "";
  a.message    = o["message"] | "";
  a.sessions   = o["sessions"] | 0;
  a.contextPct = o["context_pct"] | -1;

  JsonObjectConst u = o["usage"];
  if (!u.isNull()) {
    a.usage.presente   = true;
    a.usage.sessionPct = u["session_pct"] | 0;
    a.usage.weekPct    = u["week_pct"]    | 0;
    a.usage.resetsAt   = u["resets_at"]   | 0u;
    a.usage.coletadoEm = recebidoEm;
  }
}

// Devolve false e deixa `destino` intacto se o JSON nao for valido.
inline bool parsear(const char* json, size_t tamanho, AppState& destino) {
  JsonDocument doc;
  if (deserializeJson(doc, json, tamanho) != DeserializationError::Ok) return false;

  JsonObjectConst agents = doc["agents"];
  if (agents.isNull()) return false;

  AppState novo;
  novo.recebidoEm = doc["t"] | 0u;
  novo.conectado = true;
  lerAgente(agents["claude"], novo.claude, novo.recebidoEm);
  lerAgente(agents["hermes"], novo.hermes, novo.recebidoEm);

  destino = novo;
  return true;
}

}  // namespace hb
```

- [ ] **Step 5: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (44/44)`

- [ ] **Step 6: Commit**

```bash
git add firmware/libraries/helpbuddy_core/protocol.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): parse do protocolo com campos ausentes como caso valido"
```

---

### Task 5: `gesture.h` — swipe, toque e toque longo

Recebe amostras `(x, y, z, ms)` e devolve gestos. Sem hardware, sem `TFT_eSPI` — o que torna testável um comportamento que normalmente só se testa com o dedo.

**Files:**
- Create: `firmware/libraries/helpbuddy_core/gesture.h`
- Test: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: nada
- Produces: `enum class hb::Gesto { NENHUM, TOQUE, SWIPE_ESQ, SWIPE_DIR, TOQUE_LONGO }`, `class hb::DetectorGesto` com `Gesto alimentar(int16_t x, int16_t y, uint16_t z, uint32_t ms)`

- [ ] **Step 1: Escrever os testes que falham**

```cpp
  // gesture.h :: swipe para a esquerda (dedo vai da direita para a esquerda)
  {
    hb::DetectorGesto d;
    HB_CHECK(d.alimentar(200, 160, 1800,   0) == hb::Gesto::NENHUM, "swipe: toque inicial");
    HB_CHECK(d.alimentar(150, 160, 1800,  60) == hb::Gesto::NENHUM, "swipe: meio");
    HB_CHECK(d.alimentar( 40, 162, 1800, 120) == hb::Gesto::NENHUM, "swipe: fim do arrasto");
    HB_CHECK(d.alimentar(  0,   0,    0, 160) == hb::Gesto::SWIPE_ESQ, "swipe esquerda ao soltar");
  }

  // swipe para a direita
  {
    hb::DetectorGesto d;
    d.alimentar( 40, 160, 1800,   0);
    d.alimentar(200, 160, 1800, 120);
    HB_CHECK(d.alimentar(0, 0, 0, 160) == hb::Gesto::SWIPE_DIR, "swipe direita");
  }

  // toque simples: pouco deslocamento, solta rapido
  {
    hb::DetectorGesto d;
    d.alimentar(120, 200, 1800,   0);
    d.alimentar(123, 202, 1800,  80);
    HB_CHECK(d.alimentar(0, 0, 0, 120) == hb::Gesto::TOQUE, "toque simples");
  }

  // toque longo: parado, passa de 2000 ms, dispara SEM soltar
  {
    hb::DetectorGesto d;
    d.alimentar(120, 200, 1800,    0);
    HB_CHECK(d.alimentar(121, 201, 1800, 1999) == hb::Gesto::NENHUM,      "longo ainda nao");
    HB_CHECK(d.alimentar(121, 201, 1800, 2000) == hb::Gesto::TOQUE_LONGO, "toque longo dispara");
    HB_CHECK(d.alimentar(121, 201, 1800, 2500) == hb::Gesto::NENHUM,      "longo nao repete");
    HB_CHECK(d.alimentar(0, 0, 0, 2600)        == hb::Gesto::NENHUM,      "soltar apos longo e mudo");
  }

  // movimento vertical nao vira swipe horizontal
  {
    hb::DetectorGesto d;
    d.alimentar(120,  40, 1800,   0);
    d.alimentar(122, 280, 1800, 120);
    HB_CHECK(d.alimentar(0, 0, 0, 160) == hb::Gesto::TOQUE, "arrasto vertical vira toque");
  }

  // ruido abaixo do limiar e ignorado
  {
    hb::DetectorGesto d;
    HB_CHECK(d.alimentar(120, 200, 300, 0) == hb::Gesto::NENHUM, "z abaixo do limiar");
    HB_CHECK(d.alimentar(0, 0, 0, 50)      == hb::Gesto::NENHUM, "soltar sem toque");
  }
```

- [ ] **Step 2: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação — `gesture.h` não existe.

- [ ] **Step 3: Implementar `gesture.h`**

```cpp
#pragma once
#include <stdint.h>
#include <stdlib.h>

namespace hb {

enum class Gesto : uint8_t { NENHUM, TOQUE, SWIPE_ESQ, SWIPE_DIR, TOQUE_LONGO };

static const uint16_t kLimiarToque   = 600;  // medido: ruido 2-32, toque 1700+
static const int16_t  kMinSwipePx    = 60;   // 1/4 da largura da tela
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

 private:
  bool ativo_ = false;
  bool longoDisparado_ = false;
  int16_t x0_ = 0, y0_ = 0, xUlt_ = 0, yUlt_ = 0;
  uint32_t ms0_ = 0;
};

}  // namespace hb
```

- [ ] **Step 4: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (58/58)`

- [ ] **Step 5: Commit**

```bash
git add firmware/libraries/helpbuddy_core/gesture.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): reconhecimento de swipe, toque e toque longo"
```

---

### Task 6: `theme.h` — cores por agente e por estado

**Files:**
- Create: `firmware/libraries/helpbuddy_core/theme.h`
- Test: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: `hb::State` (Task 3)
- Produces: `struct hb::Tema`, `const hb::Tema& hb::temaClaude()`, `const hb::Tema& hb::temaHermes()`, `uint16_t hb::corDeEstado(State)`, `const char* hb::rotuloDeEstado(State)`

- [ ] **Step 1: Escrever os testes que falham**

```cpp
  // theme.h
  HB_CHECK(hb::rgb565(0xD9, 0x77, 0x57) == 0xDBAA, "rgb565 do coral do Claude");
  HB_CHECK(hb::rgb565(0x00, 0x00, 0x00) == 0x0000, "rgb565 preto");
  HB_CHECK(hb::rgb565(0xFF, 0xFF, 0xFF) == 0xFFFF, "rgb565 branco");

  HB_CHECK(std::string(hb::rotuloDeEstado(hb::State::WORKING))      == "TRABALHANDO",    "rotulo working");
  HB_CHECK(std::string(hb::rotuloDeEstado(hb::State::NEEDS_YOU))    == "PRECISA DE VOCE","rotulo needs you");
  HB_CHECK(std::string(hb::rotuloDeEstado(hb::State::DONE))         == "TERMINOU",       "rotulo done");
  HB_CHECK(std::string(hb::rotuloDeEstado(hb::State::IDLE))         == "LIVRE",          "rotulo idle");
  HB_CHECK(std::string(hb::rotuloDeEstado(hb::State::DISCONNECTED)) == "SEM CONEXAO",    "rotulo disconnected");

  HB_CHECK(hb::corDeEstado(hb::State::NEEDS_YOU) != hb::corDeEstado(hb::State::WORKING), "cores distintas");
  HB_CHECK(hb::temaClaude().fundo != hb::temaHermes().fundo, "temas com fundos distintos");
  HB_CHECK(hb::pulsoDoEstado(hb::State::IDLE) == 0, "IDLE nao pulsa");
  HB_CHECK(hb::pulsoDoEstado(hb::State::NEEDS_YOU) > 0, "NEEDS_YOU pulsa");
```

- [ ] **Step 2: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação — `theme.h` não existe.

- [ ] **Step 3: Implementar `theme.h`**

```cpp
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
      rgb565(0x8A, 0x82, 0x78),  // creme apagado
      rgb565(0xD9, 0x77, 0x57),  // coral
      "CLAUDE CODE"};
  return t;
}

// Hermes: azul profundo e dourado, tirados do mascote oficial.
inline const Tema& temaHermes() {
  static const Tema t{
      rgb565(0x0B, 0x12, 0x2A),  // azul quase preto
      rgb565(0xE8, 0xEC, 0xF5),  // branco azulado
      rgb565(0x7A, 0x86, 0xA8),  // azul acinzentado
      rgb565(0xD4, 0xAF, 0x37),  // dourado
      "HERMES"};
  return t;
}

inline uint16_t corDeEstado(State s) {
  switch (s) {
    case State::WORKING:   return rgb565(0x38, 0xBD, 0xF8);  // ciano
    case State::NEEDS_YOU: return rgb565(0xF5, 0xA5, 0x24);  // ambar
    case State::DONE:      return rgb565(0x4A, 0xDE, 0x80);  // verde
    case State::IDLE:      return rgb565(0x5B, 0x6B, 0x7F);  // cinza-azulado
    default:               return rgb565(0x44, 0x44, 0x44);  // cinza morto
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
```

- [ ] **Step 4: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (70/70)`

- [ ] **Step 5: Commit**

```bash
git add firmware/libraries/helpbuddy_core/theme.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): temas do Claude e do Hermes e cores de estado"
```

---

### Task 7: Pipeline de assets e sprites do Hermes

Converte os 8 PNG oficiais em arrays RGB565 com máscara de transparência.

**Files:**
- Create: `firmware/tools/png2rgb565.js`
- Create: `firmware/helpbuddy/assets_hermes.h` (gerado)

**Interfaces:**
- Consumes: nada
- Produces: `hermes::kFrames[8]` (ponteiros para `const uint16_t[]`), `hermes::kMascaras[8]`, `hermes::kLargura`, `hermes::kAltura`

- [ ] **Step 1: Confirmar a hipótese do 5x**

A spec supõe que a arte nativa é 112x100 ampliada 5x. Se for verdade, reduzir por 5 devolve o pixel art exato. Verifique antes de escrever o conversor:

```bash
node -e '
const fs=require("fs"),z=require("zlib");
const b=fs.readFileSync(process.argv[1]);
// Le o IDAT, descomprime e checa se cada bloco 5x5 tem cor uniforme.
let o=8,idat=[];
while(o<b.length){const len=b.readUInt32BE(o),tipo=b.toString("ascii",o+4,o+8);
  if(tipo==="IDAT")idat.push(b.slice(o+8,o+8+len)); o+=12+len;}
const raw=z.inflateSync(Buffer.concat(idat));
const W=560,bpp=4,stride=W*bpp+1;
let uniforme=true;
for(let y=0;y<5&&uniforme;y++)for(let x=0;x<560&&uniforme;x+=5){
  const base=y*stride+1+x*bpp;
  for(let k=1;k<5;k++) if(raw[base]!==raw[base+k*bpp]) uniforme=false;
}
console.log(uniforme?"5x CONFIRMADO: reduzir por 5 e exato":"NAO e 5x: usar reducao com media");
' "C:/Users/pedro/AppData/Local/hermes/hermes-agent/apps/desktop/public/hermes-frames/hermes-frame-0.png"
```

Expected: uma das duas mensagens. Se disser "NAO e 5x", o conversor do Step 2 usa média ponderada pelo alfa em vez de amostragem — o código abaixo já cobre os dois casos via a flag `--media`.

- [ ] **Step 2: Escrever o conversor**

`png2rgb565.js` usa só `zlib` do Node (sem dependências): decodifica PNG RGBA de 8 bits, aplica os filtros de linha, reduz por um fator inteiro, e emite arrays C.

```js
// firmware/tools/png2rgb565.js
// uso: node png2rgb565.js <entrada.png...> --saida arquivo.h --ns hermes --fator 5 [--media]
const fs = require('fs');
const zlib = require('zlib');

function lerPNG(caminho) {
  const b = fs.readFileSync(caminho);
  let o = 8, idat = [], W = 0, H = 0, tipoCor = 0, prof = 0;
  while (o < b.length) {
    const len = b.readUInt32BE(o);
    const tipo = b.toString('ascii', o + 4, o + 8);
    if (tipo === 'IHDR') {
      W = b.readUInt32BE(o + 8); H = b.readUInt32BE(o + 12);
      prof = b[o + 16]; tipoCor = b[o + 17];
    } else if (tipo === 'IDAT') {
      idat.push(b.slice(o + 8, o + 8 + len));
    }
    o += 12 + len;
  }
  if (prof !== 8 || tipoCor !== 6) {
    throw new Error(`${caminho}: esperado RGBA 8 bits (color=6 depth=8), veio color=${tipoCor} depth=${prof}`);
  }
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const bpp = 4, stride = W * bpp;
  const px = Buffer.alloc(H * stride);
  let p = 0;
  for (let y = 0; y < H; y++) {
    const filtro = raw[p++];
    const linha = raw.slice(p, p + stride); p += stride;
    const dst = px.slice(y * stride, (y + 1) * stride);
    const ant = y > 0 ? px.slice((y - 1) * stride, y * stride) : Buffer.alloc(stride);
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? dst[x - bpp] : 0;
      const c = x >= bpp ? ant[x - bpp] : 0;
      let v = linha[x];
      if (filtro === 1) v += a;
      else if (filtro === 2) v += ant[x];
      else if (filtro === 3) v += (a + ant[x]) >> 1;
      else if (filtro === 4) {
        const pa = Math.abs(ant[x] - c), pb = Math.abs(a - c);
        const pc = Math.abs(a + ant[x] - 2 * c);
        v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? ant[x] : c);
      }
      dst[x] = v & 0xff;
    }
  }
  return { W, H, px };
}

const args = process.argv.slice(2);
const entradas = args.filter((a) => a.endsWith('.png'));
const opt = (n, d) => { const i = args.indexOf('--' + n); return i < 0 ? d : args[i + 1]; };
const media = args.includes('--media');
const fator = parseInt(opt('fator', '5'), 10);
const ns = opt('ns', 'sprite');
const saida = opt('saida', 'assets.h');

let out = `// GERADO por tools/png2rgb565.js - nao editar a mao\n#pragma once\n#include <stdint.h>\n\nnamespace ${ns} {\n\n`;
let W2 = 0, H2 = 0;

entradas.forEach((arq, idx) => {
  const { W, H, px } = lerPNG(arq);
  W2 = Math.floor(W / fator); H2 = Math.floor(H / fator);
  const cores = [], alfas = [];
  for (let y = 0; y < H2; y++) {
    for (let x = 0; x < W2; x++) {
      let r = 0, g = 0, b = 0, a = 0, n = 0;
      if (media) {
        for (let dy = 0; dy < fator; dy++) for (let dx = 0; dx < fator; dx++) {
          const i = ((y * fator + dy) * W + (x * fator + dx)) * 4;
          const av = px[i + 3];
          r += px[i] * av; g += px[i + 1] * av; b += px[i + 2] * av; a += av; n++;
        }
        if (a > 0) { r = r / a; g = g / a; b = b / a; }
        a = a / n;
      } else {
        const i = ((y * fator) * W + (x * fator)) * 4;
        r = px[i]; g = px[i + 1]; b = px[i + 2]; a = px[i + 3];
      }
      cores.push((((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)) & 0xffff);
      alfas.push(a >= 128 ? 1 : 0);
    }
  }
  const hex = (v) => '0x' + v.toString(16).padStart(4, '0');
  out += `static const uint16_t kFrame${idx}[] = {\n  ${cores.map(hex).join(', ').replace(/((?:[^,]+, ){11}[^,]+, )/g, '$1\n  ')}\n};\n`;
  // Mascara: 1 bit por pixel, empacotada em bytes.
  const mask = [];
  for (let i = 0; i < alfas.length; i += 8) {
    let byte = 0;
    for (let k = 0; k < 8; k++) if (alfas[i + k]) byte |= (1 << (7 - k));
    mask.push(byte);
  }
  out += `static const uint8_t kMascara${idx}[] = {\n  ${mask.map((v) => '0x' + v.toString(16).padStart(2, '0')).join(', ')}\n};\n\n`;
});

out += `static const int kLargura = ${W2};\nstatic const int kAltura = ${H2};\n`;
out += `static const int kNumFrames = ${entradas.length};\n`;
out += `static const uint16_t* const kFrames[] = {${entradas.map((_, i) => 'kFrame' + i).join(', ')}};\n`;
out += `static const uint8_t* const kMascaras[] = {${entradas.map((_, i) => 'kMascara' + i).join(', ')}};\n`;
out += `\n}  // namespace ${ns}\n`;

fs.writeFileSync(saida, out);
console.error(`${saida}: ${entradas.length} frames de ${W2}x${H2}, ${(out.length / 1024).toFixed(0)} KB de fonte`);
```

- [ ] **Step 3: Gerar os sprites do Hermes**

```bash
cd firmware
D="C:/Users/pedro/AppData/Local/hermes/hermes-agent/apps/desktop/public/hermes-frames"
node tools/png2rgb565.js $D/hermes-frame-{0,1,2,3,4,5,6,7}.png \
  --ns hermes --fator 5 --saida helpbuddy/assets_hermes.h
```

Expected: `helpbuddy/assets_hermes.h: 8 frames de 112x100`

- [ ] **Step 4: Verificar o orçamento de flash**

```bash
node -e 'const s=require("fs").statSync("helpbuddy/assets_hermes.h").size; console.log((s/1024).toFixed(0)+" KB de fonte; binario ~"+((112*100*2*8 + 112*100/8*8)/1024).toFixed(0)+" KB")'
```

Expected: ~186 KB de binário para os 8 frames. O sketch de bancada usava 22% de 1310720 bytes; há folga, mas se passar de ~400 KB no total com o Clawd, reduza o fator para 6 (93x83) na Task 8.

- [ ] **Step 5: Commit**

```bash
git add firmware/tools/png2rgb565.js firmware/helpbuddy/assets_hermes.h
git commit -m "feat(firmware): conversor de PNG para RGB565 e sprites do Hermes"
```

---

### Task 8: Sprites do Clawd

O Clawd não tem spritesheet oficial. Desenhe-o em pixel art, no estilo 8-bit laranja, em 4 poses.

**Files:**
- Create: `firmware/assets_src/clawd/clawd-<pose>.png` (4 arquivos, 112x100)
- Create: `firmware/helpbuddy/assets_clawd.h` (gerado)

**Interfaces:**
- Consumes: `tools/png2rgb565.js` (Task 7)
- Produces: `clawd::kFrames[]`, `clawd::kMascaras[]`, `clawd::kLargura`, `clawd::kAltura`, `clawd::kNumFrames`

- [ ] **Step 1: Desenhar as poses**

Quatro PNGs RGBA de 112x100, fundo transparente, paleta do Claude (coral `#D97757` como corpo, creme `#F0EEE6` para brilhos, `#8A4A32` para sombra):

| Arquivo | Pose | Uso |
|---|---|---|
| `clawd-trabalhando.png` | garras erguidas, como se martelasse | `WORKING` |
| `clawd-acenando.png` | uma garra levantada, olhando de frente | `NEEDS_YOU` |
| `clawd-pronto.png` | as duas garras erguidas em comemoracao | `DONE` |
| `clawd-dormindo.png` | agachado, olhos fechados | `IDLE` |

A animação de cada estado vem de deslocar o sprite verticalmente 1-2 px em senoide (Task 9), não de frames extras. Isso mantém a flash sob controle e dá vida suficiente a 10 fps.

- [ ] **Step 2: Gerar o header**

```bash
cd firmware
node tools/png2rgb565.js \
  assets_src/clawd/clawd-trabalhando.png \
  assets_src/clawd/clawd-acenando.png \
  assets_src/clawd/clawd-pronto.png \
  assets_src/clawd/clawd-dormindo.png \
  --ns clawd --fator 1 --saida helpbuddy/assets_clawd.h
```

Expected: `helpbuddy/assets_clawd.h: 4 frames de 112x100`

- [ ] **Step 3: Verificar o total de flash**

```bash
cd firmware && bash build.sh helpbuddy
```

Expected: compila, e `Sketch uses ...` fica abaixo de 80% de 1310720 bytes. Se passar, reduza `--fator` para 2 nas artes do Clawd e regenere.

- [ ] **Step 4: Commit**

```bash
git add firmware/assets_src firmware/helpbuddy/assets_clawd.h
git commit -m "feat(firmware): sprites do Clawd em quatro poses"
```

---

### Task 9: Tela do Claude

**Files:**
- Create: `firmware/helpbuddy/config.h`
- Create: `firmware/helpbuddy/ui.h`
- Create: `firmware/helpbuddy/screen_claude.cpp`
- Modify: `firmware/helpbuddy/helpbuddy.ino`

**Interfaces:**
- Consumes: `hb::AppState`, `hb::Tema`, `hb::corDeEstado`, `hb::rotuloDeEstado`, `hb::duracaoCurta`, `hb::contagemRegressiva`, `clawd::kFrames`
- Produces: `void ui::desenharClaude(TFT_eSPI&, const hb::AppState&, uint32_t agoraEpoch, uint32_t ms, bool completo)`, `void ui::desenharSprite(TFT_eSPI&, const uint16_t* px, const uint8_t* mascara, int w, int h, int x, int y, uint16_t fundo)`

O parâmetro `completo` separa o redesenho total (ao entrar na tela) do parcial (a cada frame). É o que mantém a animação em ~2,5 ms.

- [ ] **Step 1: Escrever `config.h`**

```cpp
#pragma once
// Backlight: so mover para 26 depois que o spike 2 confirmar que o pino LED
// e entrada de controle. Ate la a tela fica no 3V3 e este valor e ignorado.
#define HB_PIN_BACKLIGHT   -1
#define HB_PIN_TOUCH_IRQ   32

#define HB_LARGURA 240
#define HB_ALTURA  320

#define HB_WS_HOST "helpbuddy-pc.local"
#define HB_WS_PORT 8787
#define HB_WS_PATH "/ws"

#define HB_FPS_ANIMACAO 10
```

- [ ] **Step 2: Escrever `ui.h`**

```cpp
#pragma once
#include <TFT_eSPI.h>

#include "agent_state.h"

namespace ui {

// Desenha um sprite RGB565 com mascara de 1 bit. Pixels mascarados recebem
// `fundo`, e nao sao pulados: pular deixaria rastro do frame anterior.
void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo);

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharHermes(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo);
void desenharDiagnostico(TFT_eSPI& tft, const char* ssid, const char* ip,
                         uint32_t uptimeSeg, bool conectado);

}  // namespace ui
```

- [ ] **Step 3: Implementar `screen_claude.cpp`**

```cpp
#include "ui.h"

#include "assets_clawd.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

void desenharSprite(TFT_eSPI& tft, const uint16_t* px, const uint8_t* mascara,
                    int w, int h, int x, int y, uint16_t fundo) {
  static uint16_t linha[HB_LARGURA];
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) {
      const int idx = j * w + i;
      const bool visivel = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = visivel ? px[idx] : fundo;
    }
    tft.pushImage(x, y + j, w, 1, linha);
  }
}

// Indice do sprite do Clawd conforme o estado.
static int poseDoEstado(hb::State s) {
  switch (s) {
    case hb::State::WORKING:   return 0;
    case hb::State::NEEDS_YOU: return 1;
    case hb::State::DONE:      return 2;
    default:                   return 3;
  }
}

void desenharClaude(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const hb::Tema& t = hb::temaClaude();
  const hb::AgentState& a = s.claude;
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 8, 5, 2);
  }

  // Mascote: oscila 2 px em senoide enquanto o estado tem pulso.
  const uint16_t periodo = hb::pulsoDoEstado(a.state);
  const int desloc = periodo ? (int)(2.0f * sinf(6.2831f * (ms % periodo) / periodo)) : 0;
  const int sx = (HB_LARGURA - clawd::kLargura) / 2;
  desenharSprite(tft, clawd::kFrames[poseDoEstado(a.state)],
                 clawd::kMascaras[poseDoEstado(a.state)],
                 clawd::kLargura, clawd::kAltura, sx, 40 + desloc, t.fundo);

  // Estado e cronometro.
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);
  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 152, 4);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);

  // Detalhe: ferramenta e projeto, ou a mensagem quando ele te chama.
  std::string detalhe;
  if (a.state == hb::State::NEEDS_YOU && !a.message.empty()) {
    detalhe = hb::truncar(a.message, 32);
  } else if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 208, 2);

  char sess[24];
  snprintf(sess, sizeof(sess), "%u sessao%s", (unsigned)a.sessions,
           a.sessions == 1 ? "" : "es");
  tft.drawString(a.sessions ? sess : "", 8, 226, 2);

  // Barra da janela de 5h. Esmaece quando o dado esta velho (>5 min).
  if (a.usage.presente) {
    const bool velho = (agoraEpoch > a.usage.coletadoEm + 300);
    const uint16_t corBarra = velho ? t.textoFraco : t.acento;
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.drawString("5h", 8, 250, 2);
    tft.drawRect(30, 250, 160, 12, t.textoFraco);
    tft.fillRect(31, 251, 158, 10, t.fundo);
    tft.fillRect(31, 251, (158 * a.usage.sessionPct) / 100, 10, corBarra);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)a.usage.sessionPct);
    tft.drawString(pct, 196, 250, 2);

    const int64_t faltam = (int64_t)a.usage.resetsAt - (int64_t)agoraEpoch;
    tft.drawString(("reseta em " + hb::contagemRegressiva(faltam)).c_str(), 8, 266, 2);
  } else {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("uso indisponivel", 8, 250, 2);
    tft.drawString("", 8, 266, 2);
  }

  // Contexto e modelo.
  if (a.contextPct >= 0) {
    tft.setTextColor(t.textoFraco, t.fundo);
    tft.drawString("ctx", 8, 284, 2);
    tft.drawRect(30, 284, 100, 8, t.textoFraco);
    tft.fillRect(31, 285, 98, 6, t.fundo);
    tft.fillRect(31, 285, (98 * a.contextPct) / 100, 6, t.texto);
  }
  tft.setTextPadding(HB_LARGURA - 16);
  tft.drawString(a.model.c_str(), 8, 298, 2);
  tft.setTextPadding(0);
}

}  // namespace ui
```

- [ ] **Step 4: Ver na tela com dados falsos**

Substitua `helpbuddy.ino` por um arranjo mínimo que monta um `AppState` fixo e desenha:

```cpp
#include <TFT_eSPI.h>

#include "agent_state.h"
#include "config.h"
#include "ui.h"

TFT_eSPI tft = TFT_eSPI();
hb::AppState estado;

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(0);

  estado.conectado = true;
  estado.claude.state = hb::State::WORKING;
  estado.claude.since = 1000;
  estado.claude.tool = "Bash";
  estado.claude.project = "Esp32";
  estado.claude.sessions = 2;
  estado.claude.model = "Opus 5";
  estado.claude.contextPct = 34;
  estado.claude.usage.presente = true;
  estado.claude.usage.sessionPct = 62;
  estado.claude.usage.resetsAt = 1000 + 7080;
  estado.claude.usage.coletadoEm = 1000;

  ui::desenharClaude(tft, estado, 1252, millis(), true);
}

void loop() {
  ui::desenharClaude(tft, estado, 1252, millis(), false);
  delay(1000 / HB_FPS_ANIMACAO);
}
```

Run: `cd firmware && bash build.sh helpbuddy COM13`
Expected na tela: faixa coral com "CLAUDE CODE", Clawd oscilando de leve, "TRABALHANDO" em ciano, "4m 12s", "Bash . Esp32", "2 sessoes", barra de 5h em 62% com "reseta em 1h58", barra de contexto em 34%, "Opus 5". Nenhuma cintilação.

- [ ] **Step 5: Commit**

```bash
git add firmware/helpbuddy
git commit -m "feat(firmware): tela do Claude com mascote, cronometro e barra de 5h"
```

---

### Task 10: Telas do Hermes e dupla

**Files:**
- Create: `firmware/helpbuddy/screen_hermes.cpp`
- Create: `firmware/helpbuddy/screen_both.cpp`

**Interfaces:**
- Consumes: mesmas da Task 9, mais `hermes::kFrames`
- Produces: `ui::desenharHermes(...)`, `ui::desenharAmbos(...)` (assinaturas já declaradas em `ui.h`)

- [ ] **Step 1: Implementar `screen_hermes.cpp`**

Mesma estrutura da tela do Claude, com três diferenças que importam: o mascote tem 8 frames reais (então a animação é troca de frame, não oscilação), não existe barra de 5h, e o espaço liberado recebe modelo, contexto e hora da última sessão.

```cpp
#include "ui.h"

#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

void desenharHermes(TFT_eSPI& tft, const hb::AppState& s,
                    uint32_t agoraEpoch, uint32_t ms, bool completo) {
  const hb::Tema& t = hb::temaHermes();
  const hb::AgentState& a = s.hermes;
  const uint16_t corEstado = hb::corDeEstado(a.state);

  if (completo) {
    tft.fillScreen(t.fundo);
    tft.fillRect(0, 0, HB_LARGURA, 26, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 8, 5, 2);
  }

  // O cavaleiro anima trocando de frame. Parado quando LIVRE ou sem conexao.
  const uint16_t periodo = hb::pulsoDoEstado(a.state);
  const int frame = periodo
      ? (int)((ms / (periodo / hermes::kNumFrames)) % hermes::kNumFrames)
      : 0;
  const int sx = (HB_LARGURA - hermes::kLargura) / 2;
  desenharSprite(tft, hermes::kFrames[frame], hermes::kMascaras[frame],
                 hermes::kLargura, hermes::kAltura, sx, 40, t.fundo);

  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - 16);
  tft.setTextColor(corEstado, t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), 8, 152, 4);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), 8, 180, 4);

  std::string detalhe;
  if (!a.tool.empty()) {
    detalhe = a.tool + (a.project.empty() ? "" : " . " + hb::truncar(a.project, 14));
  }
  tft.setTextColor(t.textoFraco, t.fundo);
  tft.drawString(detalhe.c_str(), 8, 208, 2);

  tft.drawString(a.model.empty() ? "sem dados" : hb::truncar(a.model, 26).c_str(), 8, 236, 2);

  if (a.contextPct >= 0) {
    tft.drawString("contexto", 8, 258, 2);
    tft.drawRect(80, 258, 110, 10, t.textoFraco);
    tft.fillRect(81, 259, 108, 8, t.fundo);
    tft.fillRect(81, 259, (108 * a.contextPct) / 100, 8, t.acento);
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", (int)a.contextPct);
    tft.drawString(pct, 196, 258, 2);
  } else {
    tft.setTextPadding(HB_LARGURA - 16);
    tft.drawString("contexto indisponivel", 8, 258, 2);
  }

  char sess[24];
  snprintf(sess, sizeof(sess), "%u sessao%s", (unsigned)a.sessions,
           a.sessions == 1 ? "" : "es");
  tft.setTextPadding(HB_LARGURA - 16);
  tft.drawString(sess, 8, 280, 2);
  tft.setTextPadding(0);
}

}  // namespace ui
```

- [ ] **Step 2: Implementar `screen_both.cpp`**

Dois cartões de 240x147, empilhados, separados por uma linha. Versão condensada: mascote pequeno à esquerda, estado e cronômetro à direita.

```cpp
#include "ui.h"

#include "assets_clawd.h"
#include "assets_hermes.h"
#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

static void cartao(TFT_eSPI& tft, const hb::Tema& t, const hb::AgentState& a,
                   const uint16_t* sprite, const uint8_t* mascara, int sw, int sh,
                   int y0, uint32_t agoraEpoch, bool completo) {
  const int altura = 147;
  if (completo) {
    tft.fillRect(0, y0, HB_LARGURA, altura, t.fundo);
    tft.fillRect(0, y0, HB_LARGURA, 20, t.acento);
    tft.setTextColor(t.fundo, t.acento);
    tft.drawString(t.nome, 6, y0 + 2, 2);
  }

  // Mascote reduzido pela metade, por amostragem simples.
  static uint16_t linha[HB_LARGURA];
  const int w2 = sw / 2, h2 = sh / 2;
  for (int j = 0; j < h2; j++) {
    for (int i = 0; i < w2; i++) {
      const int idx = (j * 2) * sw + (i * 2);
      const bool vis = (mascara[idx >> 3] >> (7 - (idx & 7))) & 1;
      linha[i] = vis ? sprite[idx] : t.fundo;
    }
    tft.pushImage(6, y0 + 26 + j, w2, 1, linha);
  }

  const int tx = 6 + w2 + 8;
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(HB_LARGURA - tx - 6);
  tft.setTextColor(hb::corDeEstado(a.state), t.fundo);
  tft.drawString(hb::rotuloDeEstado(a.state), tx, y0 + 34, 2);

  const uint32_t decorrido = (agoraEpoch > a.since) ? (agoraEpoch - a.since) : 0;
  tft.setTextColor(t.texto, t.fundo);
  tft.drawString(hb::duracaoCurta(decorrido).c_str(), tx, y0 + 56, 4);

  tft.setTextColor(t.textoFraco, t.fundo);
  std::string det = a.tool.empty() ? hb::truncar(a.model, 18)
                                   : hb::truncar(a.tool + " . " + a.project, 18);
  tft.drawString(det.c_str(), tx, y0 + 86, 2);

  if (a.usage.presente) {
    tft.drawRect(tx, y0 + 108, 120, 10, t.textoFraco);
    tft.fillRect(tx + 1, y0 + 109, 118, 8, t.fundo);
    tft.fillRect(tx + 1, y0 + 109, (118 * a.usage.sessionPct) / 100, 8, t.acento);
  }
  tft.setTextPadding(0);
}

void desenharAmbos(TFT_eSPI& tft, const hb::AppState& s,
                   uint32_t agoraEpoch, uint32_t ms, bool completo) {
  (void)ms;
  cartao(tft, hb::temaClaude(), s.claude, clawd::kFrames[0], clawd::kMascaras[0],
         clawd::kLargura, clawd::kAltura, 0, agoraEpoch, completo);
  if (completo) tft.drawFastHLine(0, 147, HB_LARGURA, hb::temaHermes().acento);
  cartao(tft, hb::temaHermes(), s.hermes, hermes::kFrames[0], hermes::kMascaras[0],
         hermes::kLargura, hermes::kAltura, 148, agoraEpoch, completo);
}

}  // namespace ui
```

- [ ] **Step 3: Ver as três telas na sequência**

Altere o `loop()` do `helpbuddy.ino` para ciclar entre as três a cada 5 segundos, com `completo=true` na troca, e preencha também `estado.hermes` com dados falsos (`state=IDLE`, `since=1000`, `model="Hermes 4 70B"`, `contextPct=12`, `sessions=1`).

Run: `cd firmware && bash build.sh helpbuddy COM13`
Expected: as três telas alternando; a do Hermes em azul e dourado com o cavaleiro animando; a dupla com os dois cartões legíveis e sem sobreposição de texto.

- [ ] **Step 4: Commit**

```bash
git add firmware/helpbuddy
git commit -m "feat(firmware): telas do Hermes e dupla"
```

---

### Task 11: Router de telas, swipe e auto-navegação

**Files:**
- Create: `firmware/helpbuddy/ui.cpp`
- Modify: `firmware/helpbuddy/ui.h`
- Modify: `firmware/libraries/helpbuddy_core/agent_state.h` (adicionar `hb::proximaTela`)
- Test: `firmware/test_logic/test_logic.ino`

**Interfaces:**
- Consumes: `hb::Gesto` (Task 5), `hb::AppState` (Task 3)
- Produces: `enum class hb::Tela { CLAUDE, HERMES, AMBOS }`, `hb::Tela hb::proximaTela(Tela atual, Gesto g)`, `bool hb::deveAutoNavegar(State anterior, State novo)`, `class ui::Router`

- [ ] **Step 1: Escrever os testes que falham**

```cpp
  // navegacao circular
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_ESQ) == hb::Tela::HERMES, "claude -> hermes");
  HB_CHECK(hb::proximaTela(hb::Tela::HERMES, hb::Gesto::SWIPE_ESQ) == hb::Tela::AMBOS,  "hermes -> ambos");
  HB_CHECK(hb::proximaTela(hb::Tela::AMBOS,  hb::Gesto::SWIPE_ESQ) == hb::Tela::CLAUDE, "ambos -> claude (circular)");
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_DIR) == hb::Tela::AMBOS,  "claude -> ambos (para tras)");
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::TOQUE)     == hb::Tela::CLAUDE, "toque nao navega");

  // auto-navegacao: so na transicao PARA NEEDS_YOU
  HB_CHECK(hb::deveAutoNavegar(hb::State::WORKING,   hb::State::NEEDS_YOU), "entrou em needs you");
  HB_CHECK(hb::deveAutoNavegar(hb::State::IDLE,      hb::State::NEEDS_YOU), "de livre para needs you");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::NEEDS_YOU), "continuar em needs you nao renavega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::WORKING),   "sair de needs you nao navega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::WORKING,   hb::State::DONE),      "done nao auto-navega");
```

- [ ] **Step 2: Rodar e confirmar que falha**

Run: `cd firmware && bash test.sh COM13`
Expected: erro de compilação — `hb::Tela` não existe.

- [ ] **Step 3: Adicionar ao fim de `agent_state.h`, antes do fecha-namespace**

```cpp
enum class Tela : uint8_t { CLAUDE = 0, HERMES = 1, AMBOS = 2 };

// Circular nos dois sentidos. SWIPE_ESQ avanca (o conteudo entra pela direita).
inline Tela proximaTela(Tela atual, Gesto g) {
  const int n = 3;
  const int i = (int)atual;
  if (g == Gesto::SWIPE_ESQ) return (Tela)((i + 1) % n);
  if (g == Gesto::SWIPE_DIR) return (Tela)((i + n - 1) % n);
  return atual;
}

// So a transicao PARA NEEDS_YOU chama o usuario. Permanecer nele nao renavega,
// senao o buddy sequestraria a tela a cada quadro enquanto voce le a pergunta.
inline bool deveAutoNavegar(State anterior, State novo) {
  return novo == State::NEEDS_YOU && anterior != State::NEEDS_YOU;
}
```

Adicione `#include "gesture.h"` ao topo de `agent_state.h`.

- [ ] **Step 4: Rodar e confirmar que passa**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (80/80)`

- [ ] **Step 5: Implementar `ui.cpp` com o Router e a transição**

```cpp
#include "ui.h"

#include "config.h"
#include "theme.h"

namespace ui {

void Router::ir(hb::Tela destino, int direcao) {
  if (destino == tela_) return;
  wipe(direcao);
  tela_ = destino;
  precisaCompleto_ = true;
}

// Wipe direcional: uma barra da cor de acento varre a tela. Custa ~31 ms,
// suficiente para a troca parecer intencional em vez de um piscar.
void Router::wipe(int direcao) {
  const uint16_t cor = hb::temaClaude().acento;
  const int passo = 16;
  if (direcao >= 0) {
    for (int x = 0; x < HB_LARGURA; x += passo)
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
  } else {
    for (int x = HB_LARGURA - passo; x >= 0; x -= passo)
      tft_.fillRect(x, 0, passo, HB_ALTURA, cor);
  }
}

void Router::processar(hb::Gesto g, const hb::AppState& s) {
  // Auto-navegacao vence o gesto: se um agente chama, o buddy vai ate ele.
  if (hb::deveAutoNavegar(claudeAnterior_, s.claude.state)) {
    ir(hb::Tela::CLAUDE, +1);
    alertaReconhecido_ = false;
  }
  claudeAnterior_ = s.claude.state;
  hermesAnterior_ = s.hermes.state;

  if (g == hb::Gesto::SWIPE_ESQ) ir(hb::proximaTela(tela_, g), +1);
  else if (g == hb::Gesto::SWIPE_DIR) ir(hb::proximaTela(tela_, g), -1);
  else if (g == hb::Gesto::TOQUE) alertaReconhecido_ = true;
  else if (g == hb::Gesto::TOQUE_LONGO) diagnostico_ = !diagnostico_, precisaCompleto_ = true;
}

void Router::desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms) {
  const bool completo = precisaCompleto_;
  precisaCompleto_ = false;
  if (diagnostico_) { desenharDiagnostico(tft_, ssid_, ip_, ms / 1000, s.conectado); return; }
  switch (tela_) {
    case hb::Tela::CLAUDE: desenharClaude(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::HERMES: desenharHermes(tft_, s, agoraEpoch, ms, completo); break;
    case hb::Tela::AMBOS:  desenharAmbos(tft_, s, agoraEpoch, ms, completo);  break;
  }
  desenharPontos();
  if (!alertaReconhecido_) desenharBordaAlerta(s, ms);
}

void Router::desenharPontos() {
  const int y = HB_ALTURA - 8;
  for (int i = 0; i < 3; i++) {
    const int x = HB_LARGURA / 2 - 16 + i * 16;
    tft_.fillCircle(x, y, 3, (i == (int)tela_) ? TFT_WHITE : hb::rgb565(0x44, 0x44, 0x44));
  }
}

// Borda ambar pulsante enquanto algum agente precisa de voce e o alerta nao
// foi reconhecido com um toque.
void Router::desenharBordaAlerta(const hb::AppState& s, uint32_t ms) {
  const bool chamando = (s.claude.state == hb::State::NEEDS_YOU) ||
                        (s.hermes.state == hb::State::NEEDS_YOU);
  if (!chamando) return;
  const uint16_t periodo = hb::pulsoDoEstado(hb::State::NEEDS_YOU);
  const bool aceso = ((ms % periodo) < periodo / 2);
  const uint16_t cor = aceso ? hb::corDeEstado(hb::State::NEEDS_YOU) : hb::rgb565(0x1A, 0x17, 0x14);
  for (int i = 0; i < 3; i++)
    tft_.drawRect(i, i, HB_LARGURA - 2 * i, HB_ALTURA - 2 * i, cor);
}

}  // namespace ui
```

E adicione a declaração da classe ao `ui.h`, dentro de `namespace ui`:

```cpp
class Router {
 public:
  explicit Router(TFT_eSPI& tft) : tft_(tft) {}
  void processar(hb::Gesto g, const hb::AppState& s);
  void desenhar(const hb::AppState& s, uint32_t agoraEpoch, uint32_t ms);
  void definirRede(const char* ssid, const char* ip) { ssid_ = ssid; ip_ = ip; }
  hb::Tela tela() const { return tela_; }

 private:
  void ir(hb::Tela destino, int direcao);
  void wipe(int direcao);
  void desenharPontos();
  void desenharBordaAlerta(const hb::AppState& s, uint32_t ms);

  TFT_eSPI& tft_;
  hb::Tela tela_ = hb::Tela::CLAUDE;
  bool precisaCompleto_ = true;
  bool alertaReconhecido_ = false;
  bool diagnostico_ = false;
  hb::State claudeAnterior_ = hb::State::DISCONNECTED;
  hb::State hermesAnterior_ = hb::State::DISCONNECTED;
  const char* ssid_ = "";
  const char* ip_ = "";
};
```

- [ ] **Step 6: Commit**

```bash
git add firmware/helpbuddy firmware/libraries/helpbuddy_core/agent_state.h firmware/test_logic/test_logic.ino
git commit -m "feat(firmware): router de telas com swipe, auto-navegacao e alerta"
```

---

### Task 12: Calibração do touch e persistência em NVS

Sem isso o swipe chega torto. As constantes são gravadas na NVS para calibrar uma vez só.

**Files:**
- Create: `firmware/helpbuddy/touchcal.h`
- Create: `firmware/helpbuddy/touchcal.cpp`
- Modify: `firmware/helpbuddy/helpbuddy.ino`

**Interfaces:**
- Consumes: nada de `helpbuddy_core`
- Produces: `bool touchcal::carregar(uint16_t dados[5])`, `void touchcal::salvar(const uint16_t dados[5])`, `void touchcal::executar(TFT_eSPI&)`, `void touchcal::limpar()`

- [ ] **Step 1: Implementar `touchcal.cpp`**

O TFT_eSPI já traz `calibrateTouch()`; o trabalho aqui é só persistir o resultado.

```cpp
#include "touchcal.h"

#include <Preferences.h>

namespace touchcal {

static const char* kNamespace = "helpbuddy";
static const char* kChave = "touchcal";

bool carregar(uint16_t dados[5]) {
  Preferences p;
  if (!p.begin(kNamespace, true)) return false;
  const size_t n = p.getBytesLength(kChave);
  bool ok = false;
  if (n == 10) { p.getBytes(kChave, dados, 10); ok = true; }
  p.end();
  return ok;
}

void salvar(const uint16_t dados[5]) {
  Preferences p;
  if (!p.begin(kNamespace, false)) return;
  p.putBytes(kChave, dados, 10);
  p.end();
}

void limpar() {
  Preferences p;
  if (!p.begin(kNamespace, false)) return;
  p.remove(kChave);
  p.end();
}

void executar(TFT_eSPI& tft) {
  uint16_t dados[5];
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Calibracao do toque", 12, 40, 2);
  tft.drawString("Toque as setas dos cantos", 12, 60, 2);
  tft.calibrateTouch(dados, TFT_MAGENTA, TFT_BLACK, 15);
  salvar(dados);
  tft.fillScreen(TFT_BLACK);
  tft.drawString("Calibrado e salvo", 12, 40, 2);
  delay(1200);
}

}  // namespace touchcal
```

E `touchcal.h`:

```cpp
#pragma once
#include <TFT_eSPI.h>
#include <stdint.h>

namespace touchcal {
bool carregar(uint16_t dados[5]);
void salvar(const uint16_t dados[5]);
void limpar();
void executar(TFT_eSPI& tft);
}  // namespace touchcal
```

- [ ] **Step 2: Usar no `setup()`**

```cpp
  uint16_t cal[5];
  if (touchcal::carregar(cal)) {
    tft.setTouch(cal);
  } else {
    touchcal::executar(tft);
    if (touchcal::carregar(cal)) tft.setTouch(cal);
  }
```

- [ ] **Step 3: Verificar no hardware**

Run: `cd firmware && bash build.sh helpbuddy COM13`
Expected: na primeira gravação aparece a calibração (toque as 4 setas). Depois de resetar a placa, ela **não** volta a aparecer — prova de que a NVS persistiu.

- [ ] **Step 4: Verificar que o swipe acerta o lado**

Deslize o dedo da direita para a esquerda. Expected: a tela avança de Claude para Hermes. Se avançar para o lado errado, inverta os eixos no `setTouch` reordenando `cal`, ou refaça a calibração — **não** troque o sinal em `gesture.h`, que está testado.

- [ ] **Step 5: Commit**

```bash
git add firmware/helpbuddy/touchcal.h firmware/helpbuddy/touchcal.cpp firmware/helpbuddy/helpbuddy.ino
git commit -m "feat(firmware): calibracao do toque persistida em NVS"
```

---

### Task 13: Rede — WiFi, WebSocket e reconexão

**Files:**
- Create: `firmware/helpbuddy/net.h`
- Create: `firmware/helpbuddy/net.cpp`
- Create: `firmware/helpbuddy/secrets.h` (não versionado)
- Create: `firmware/.gitignore`

**Interfaces:**
- Consumes: `hb::parsear` (Task 4), `hb::AppState` (Task 3)
- Produces: `class net::Cliente` com `void iniciar()`, `void laco()`, `bool conectado() const`, `const char* ip() const`, `uint32_t epochUltimaMensagem() const`, e o estado em `hb::AppState& estado()`

- [ ] **Step 1: Instalar a dependência**

```bash
CLI="/c/Users/pedro/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
"$CLI" lib install "WebSockets"
```

- [ ] **Step 2: Criar `.gitignore` e `secrets.h`**

`firmware/.gitignore`:

```
helpbuddy/secrets.h
.test_output.txt
```

`firmware/helpbuddy/secrets.h`:

```cpp
#pragma once
#define HB_WIFI_SSID  "sua-rede"
#define HB_WIFI_SENHA "sua-senha"
```

- [ ] **Step 3: Implementar `net.cpp`**

```cpp
#include "net.h"

#include <WiFi.h>
#include <WebSocketsClient.h>

#include "config.h"
#include "protocol.h"
#include "secrets.h"

namespace net {

static WebSocketsClient ws;
static Cliente* instancia = nullptr;

static void aoEvento(WStype_t tipo, uint8_t* carga, size_t tamanho) {
  if (!instancia) return;
  switch (tipo) {
    case WStype_CONNECTED:
      // Pedir o estado completo: isso e o que recupera de reset, queda de WiFi
      // e restart do daemon sem nenhuma logica especial.
      ws.sendTXT("{\"cmd\":\"full\"}");
      break;
    case WStype_TEXT:
      instancia->aoTexto((const char*)carga, tamanho);
      break;
    default:
      break;
  }
}

void Cliente::iniciar() {
  instancia = this;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(HB_WIFI_SSID, HB_WIFI_SENHA);
  ws.begin(HB_WS_HOST, HB_WS_PORT, HB_WS_PATH);
  ws.onEvent(aoEvento);
  ws.setReconnectInterval(3000);   // backoff simples e suficiente
  ws.enableHeartbeat(10000, 3000, 2);
}

void Cliente::aoTexto(const char* txt, size_t n) {
  // JSON invalido mantem o estado anterior: parsear devolve false sem tocar
  // em `estado_`. E por isso que o parse recebe o destino por referencia.
  if (hb::parsear(txt, n, estado_)) {
    epochUltimaMensagem_ = estado_.recebidoEm;
    recebidoMs_ = millis();
  }
}

void Cliente::laco() { ws.loop(); }

bool Cliente::conectado() const { return ws.isConnected() && WiFi.isConnected(); }

const char* Cliente::ip() const {
  static String s;
  s = WiFi.localIP().toString();
  return s.c_str();
}

const char* Cliente::ssid() const { return HB_WIFI_SSID; }

// Epoch estimado: o do daemon mais o tempo local decorrido desde a chegada.
// Evita depender de NTP so para tocar cronometros.
uint32_t Cliente::agoraEpoch() const {
  if (epochUltimaMensagem_ == 0) return 0;
  return epochUltimaMensagem_ + (millis() - recebidoMs_) / 1000;
}

}  // namespace net
```

`net.h`:

```cpp
#pragma once
#include <stdint.h>

#include "agent_state.h"

namespace net {

class Cliente {
 public:
  void iniciar();
  void laco();
  void aoTexto(const char* txt, size_t n);
  bool conectado() const;
  const char* ip() const;
  const char* ssid() const;
  uint32_t agoraEpoch() const;
  uint32_t epochUltimaMensagem() const { return epochUltimaMensagem_; }
  hb::AppState& estado() { return estado_; }

 private:
  hb::AppState estado_;
  uint32_t epochUltimaMensagem_ = 0;
  uint32_t recebidoMs_ = 0;
};

}  // namespace net
```

- [ ] **Step 4: Verificar contra um servidor de mentira**

Antes do daemon existir, teste com um WebSocket mínimo em Node no PC:

```bash
cd firmware && node -e '
const {WebSocketServer}=require("ws");
const wss=new WebSocketServer({port:8787,path:"/ws"});
let t=Math.floor(Date.now()/1000);
wss.on("connection",(s)=>{ console.log("esp conectou");
  setInterval(()=>{ t=Math.floor(Date.now()/1000);
    s.send(JSON.stringify({t,agents:{
      claude:{state:"WORKING",since:t-252,tool:"Bash",project:"Esp32",sessions:2,
              model:"Opus 5",context_pct:34,
              usage:{session_pct:62,resets_at:t+7080,week_pct:41}},
      hermes:{state:"IDLE",since:t-4800,model:"Hermes 4 70B",context_pct:12,sessions:1}}}));
  },2000);
});
console.log("servidor de mentira em ws://0.0.0.0:8787/ws");'
```

Ajuste `HB_WS_HOST` em `config.h` para o IP do PC na rede (`ipconfig`) enquanto o mDNS não estiver configurado no daemon.

Expected na serial do ESP32: `esp conectou` no servidor, e a tela do Claude mostrando os dados que o servidor manda, com o cronômetro correndo.

- [ ] **Step 5: Verificar a degradação**

Mate o servidor com Ctrl+C. Expected: após 30 segundos a tela vira `SEM CONEXAO` com os dados esmaecidos, e o mascote para. Reinicie o servidor: o ESP32 reconecta sozinho e volta ao estado correto, sem reset manual.

- [ ] **Step 6: Commit**

```bash
git add firmware/.gitignore firmware/helpbuddy/net.h firmware/helpbuddy/net.cpp
git commit -m "feat(firmware): cliente WebSocket com reconexao e recuperacao de estado"
```

---

### Task 14: Modo demo, tela de diagnóstico e integração final

**Files:**
- Create: `firmware/helpbuddy/screen_diag.cpp`
- Modify: `firmware/helpbuddy/helpbuddy.ino`
- Modify: `firmware/helpbuddy/config.h`

**Interfaces:**
- Consumes: tudo das tarefas anteriores
- Produces: firmware completo; `#define HB_MODO_DEMO 1` compila sem rede

- [ ] **Step 1: Implementar `screen_diag.cpp`**

```cpp
#include "ui.h"

#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

void desenharDiagnostico(TFT_eSPI& tft, const char* ssid, const char* ip,
                         uint32_t uptimeSeg, bool conectado) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("DIAGNOSTICO", 10, 10, 4);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String("SSID: ") + ssid, 10, 50, 2);
  tft.drawString(String("IP:   ") + ip, 10, 72, 2);
  tft.drawString(String("Servidor: ") + HB_WS_HOST + ":" + String(HB_WS_PORT), 10, 94, 2);

  tft.setTextColor(conectado ? TFT_GREEN : TFT_RED, TFT_BLACK);
  tft.drawString(conectado ? "daemon: conectado" : "daemon: SEM CONEXAO", 10, 122, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String("uptime: ") + hb::duracaoCurta(uptimeSeg).c_str(), 10, 150, 2);
  tft.drawString(String("SPI: ") + String(SPI_FREQUENCY / 1000000) + " MHz", 10, 172, 2);

  tft.setTextColor(hb::rgb565(0x88, 0x88, 0x88), TFT_BLACK);
  tft.drawString("toque longo para voltar", 10, 290, 2);
}

}  // namespace ui
```

- [ ] **Step 2: Adicionar o modo demo ao `config.h`**

```cpp
// 1 = cicla estados falsos sem WiFi nem daemon. Serve para julgar o visual
// e as animacoes sem depender de nada externo.
#define HB_MODO_DEMO 0
```

- [ ] **Step 3: Escrever o `helpbuddy.ino` final**

```cpp
#include <TFT_eSPI.h>

#include "agent_state.h"
#include "config.h"
#include "gesture.h"
#include "net.h"
#include "touchcal.h"
#include "ui.h"

TFT_eSPI tft = TFT_eSPI();
ui::Router router(tft);
hb::DetectorGesto detector;

#if HB_MODO_DEMO
static hb::AppState demoEstado;
static uint32_t demoEpoch = 100000;
#else
static net::Cliente cliente;
#endif

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(0);

  uint16_t cal[5];
  if (touchcal::carregar(cal)) {
    tft.setTouch(cal);
  } else {
    touchcal::executar(tft);
    if (touchcal::carregar(cal)) tft.setTouch(cal);
  }

#if HB_MODO_DEMO
  demoEstado.conectado = true;
  demoEstado.claude.model = "Opus 5";
  demoEstado.hermes.model = "Hermes 4 70B";
#else
  cliente.iniciar();
  router.definirRede(cliente.ssid(), cliente.ip());
#endif
}

void loop() {
  const uint32_t ms = millis();

#if HB_MODO_DEMO
  // Cicla os estados a cada 6 s para julgar o visual sem daemon.
  static const hb::State ciclo[] = {hb::State::WORKING, hb::State::NEEDS_YOU,
                                    hb::State::DONE, hb::State::IDLE,
                                    hb::State::DISCONNECTED};
  const int i = (ms / 6000) % 5;
  if (demoEstado.claude.state != ciclo[i]) {
    demoEstado.claude.state = ciclo[i];
    demoEstado.claude.since = demoEpoch;
    demoEstado.claude.tool = (ciclo[i] == hb::State::WORKING) ? "Bash" : "";
    demoEstado.claude.project = "Esp32";
    demoEstado.claude.sessions = 2;
    demoEstado.claude.contextPct = 34;
    demoEstado.claude.message = "Permitir rodar git push?";
    demoEstado.claude.usage.presente = true;
    demoEstado.claude.usage.sessionPct = 62;
    demoEstado.claude.usage.resetsAt = demoEpoch + 7080;
    demoEstado.claude.usage.coletadoEm = demoEpoch;
    demoEstado.hermes.state = ciclo[(i + 2) % 5];
    demoEstado.hermes.since = demoEpoch;
    demoEstado.hermes.contextPct = 12;
    demoEstado.hermes.sessions = 1;
  }
  demoEpoch = 100000 + ms / 1000;
  hb::AppState& s = demoEstado;
  const uint32_t agora = demoEpoch;
#else
  cliente.laco();
  hb::AppState s = hb::aplicarTempo(cliente.estado(), cliente.agoraEpoch(),
                                    cliente.epochUltimaMensagem());
  const uint32_t agora = cliente.agoraEpoch();
#endif

  uint16_t tx = 0, ty = 0;
  const uint16_t z = tft.getTouchRawZ();
  if (z >= hb::kLimiarToque) tft.getTouch(&tx, &ty);
  router.processar(detector.alimentar((int16_t)tx, (int16_t)ty, z, ms), s);

  router.desenhar(s, agora, ms);
  delay(1000 / HB_FPS_ANIMACAO);
}
```

- [ ] **Step 4: Verificar o modo demo**

Ponha `HB_MODO_DEMO 1` e grave.

Run: `cd firmware && bash build.sh helpbuddy COM13`
Expected: as cinco fases ciclando nas três telas; a borda âmbar pulsa em `PRECISA_DE_VOCE` e para quando você toca; o swipe navega; o toque longo abre o diagnóstico e o segundo toque longo volta.

- [ ] **Step 5: Verificar o modo real**

Ponha `HB_MODO_DEMO 0`, suba o servidor de mentira do Step 4 da Task 13, e grave.

Run: `cd firmware && bash build.sh helpbuddy COM13`
Expected: dados do servidor na tela, cronômetro correndo, reconexão automática ao matar e reviver o servidor.

- [ ] **Step 6: Rodar a suíte inteira uma última vez**

Run: `cd firmware && bash test.sh COM13`
Expected: `RESULT: OK  (80/80)`

Depois regrave o firmware: `bash build.sh helpbuddy COM13`

- [ ] **Step 7: Commit**

```bash
git add firmware/helpbuddy
git commit -m "feat(firmware): modo demo, tela de diagnostico e integracao final"
```

---

## Auto-revisão do plano

**Cobertura da spec.** Percorrendo as seções do design:

| Requisito da spec | Tarefa |
|---|---|
| Pinagem e clock de 40 MHz | Global Constraints, Task 1 |
| 5 estados + decaimento de `DONE` + timeout | Task 3 |
| Hermes com 4 estados | Task 3 (`DISCONNECTED` como padrão) e Task 10 (sem barra de 5h) |
| Protocolo JSON, campos ausentes legítimos | Task 4 |
| Barra da janela de 5h, esmaecida quando velha | Task 9 |
| Modelo e contexto do Hermes | Task 10 |
| Três telas e navegação circular | Tasks 9, 10, 11 |
| Temas Claude (coral/creme) e Hermes (azul/dourado) | Task 6 |
| Mascotes animados | Tasks 7, 8, 9, 10 |
| Swipe, toque para reconhecer, toque longo | Tasks 5, 11 |
| Auto-navegação em `PRECISA_DE_VOCE` | Task 11 |
| Degradação em queda de rede / daemon | Tasks 3, 13 |
| Recuperação após reset (pedir estado completo) | Task 13 |
| Modo demo | Task 14 |
| Tela de diagnóstico | Task 14 |
| Calibração do touch | Task 12 |
| Backlight por PWM | **Fora deste plano** — depende do spike 2; `HB_PIN_BACKLIGHT` já existe em `config.h` como ponto de entrada |

**Lacuna consciente:** o controle de brilho não tem tarefa porque o spike 2 ainda não rodou. Quando rodar, é uma tarefa de dois passos (`ledcAttach` no `D26` + escurecer após inatividade) que entra sem tocar em nada existente.

**Consistência de tipos:** `hb::AppState` é produzido na Task 3 e consumido nas Tasks 4, 9, 10, 11, 13, 14 com a mesma forma. `hb::Gesto` é produzido na Task 5 e consumido na 11. `desenharSprite` é definida em `screen_claude.cpp` e usada em `screen_hermes.cpp` — declarada em `ui.h`, sem duplicação.

---

## Ordem recomendada

Tasks 1-6 não precisam do hardware ligado além de gravar (lógica pura). Tasks 7-12 exigem olhar a tela. Task 13 exige a rede e o servidor de mentira. Task 14 fecha.

O primeiro momento em que aparece algo bonito na tela é o **fim da Task 9**. Se você quiser esse retorno mais cedo, é possível inverter 7-9 antes de 5-6, ao custo de desenhar telas cuja lógica de estado ainda não está testada.
