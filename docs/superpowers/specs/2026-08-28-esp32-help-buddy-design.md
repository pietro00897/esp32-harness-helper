# ESP32 Help Buddy — Design

**Data:** 2026-08-28
**Status:** aprovado, pronto para plano de implementação

## Objetivo

Um objeto físico na mesa que mostra, de relance, o que o Claude Code e o Hermes
Agent estão fazendo: trabalhando, esperando resposta do usuário, ou parados.
Cada agente tem identidade visual própria, navegável por toque.

Sucesso significa: o usuário sabe se precisa voltar ao PC sem olhar para o PC.

## Hardware

| Item | Modelo | Papel |
|---|---|---|
| Microcontrolador | ESP32 DevKit V1, 30 pinos, ESP32-WROOM-32 | Firmware, WiFi |
| Display | TFT 2.4" SPI 240x320, ILI9341 + XPT2046 (PCB vermelha, 3.3V) | Única tela do produto |
| Montagem | Protoboard MB-102, jumpers macho-macho | Desenvolvimento |

O LCD I2C 16x2 e a TFT 1.3" ficam **fora de escopo**. O LCD havia sido usado num
teste anterior, descartado.

### Pinagem

Rótulos conforme escritos nas placas. Nas placas ESP32 DevKit, `Dnn` = `GPIOnn`.
Pinos de boot (`0`, `2`, `5`, `12`, `15`) e as UARTs (`TX0/RX0`, `TX2/RX2`) foram
evitados de propósito.

| Tela (J2) | ESP32 | Observação |
|---|---|---|
| `VCC` | `3V3` | via trilha da protoboard |
| `GND` | `GND` | via trilha da protoboard |
| `CS` | `D22` | |
| `RESET` | `D27` | |
| `DC` / `RS` | `D21` | |
| `SDI(MOSI)` | `D23` | |
| `SCK` | `D18` | |
| `LED` | `3V3` → depois `D26` | ver "Riscos" |
| `SDO(MISO)` | `D19` | opcional; a lib não lê do display |
| `T_CLK` | `D18` | compartilhado com `SCK` |
| `T_CS` | `D33` | |
| `T_DIN` | `D23` | compartilhado com `MOSI` |
| `T_DO` | `D19` | necessário — retorna as coordenadas |
| `T_IRQ` | `D32` | opcional; sem ele, faz polling |

Pinos do slot SD (`SD_CS`, `SD_MOSI`, `SD_MISO`, `SD_SCK`) ficam desconectados.

Display e touch dividem o barramento VSPI, distinguidos pelo `CS`.

**Clock SPI: 40 MHz** (medido, ver "Resultados de bancada"). A montagem em
protoboard se mostrou limpa até 80 MHz, mas 40 MHz é a escolha deliberada: 80 MHz
está acima do ciclo de escrita especificado no datasheet do ILI9341 e opera sem
margem, e a velocidade extra não habilita nada que o design precise.

**Alimentação:** USB no ESP32; a tela consome ~100 mA com backlight, dentro da
folga do regulador da DevKit V1. O módulo de alimentação da protoboard não é
usado enquanto o USB do PC estiver conectado, para evitar conflito de fontes.

## Arquitetura

```
   CLAUDE (app desktop)                 PC (Windows)                    ESP32
┌────────────────┐                ┌──────────────────────┐        ┌──────────────┐
│ hooks          │──POST /event──▶│                      │        │              │
└────────────────┘   localhost    │   helpbuddy-daemon   │◀──WS──▶│  firmware    │
                                  │       (Node)         │        │              │
   api.anthropic.com              │  ┌────────────────┐  │        │ TFT 2.4"     │
┌────────────────┐   cabeçalhos   │  │ estado agregado│  │        │ + touch      │
│ /v1/messages   │◀───de rate ────│  │ Claude │Hermes │  │        └──────────────┘
└────────────────┘      limit     │  └────────────────┘  │
                                  │           ▲          │
   HERMES AGENT                   │           │          │
┌────────────────┐                │  observador Hermes   │
│ state.db       │◀───polling─────│                      │
│ gateway_state  │                └──────────────────────┘
└────────────────┘
```

**Decisão de transporte:** WebSocket com o ESP32 como cliente. O ESP32 conecta no
PC (hostname estável), não o contrário (IP variável). Push instantâneo, queda de
conexão detectável nos dois lados, e o ESP32 pede o estado completo ao conectar —
o que o recupera de reset, queda de WiFi ou restart do daemon sem lógica especial.

**Decisão de responsabilidade:** o daemon é a única fonte de verdade e o dono do
tempo. O firmware nunca calcula estado, apenas desenha. A única contagem que o
firmware faz sozinha é o cronômetro na tela, a partir do timestamp `since`.

### Componentes

**1. Adaptador do Claude — hooks, só hooks**
Os *hooks* (`SessionStart`, `UserPromptSubmit`, `PreToolUse`, `PostToolUse`,
`Notification`, `Stop`, `SessionEnd`) fazem POST em localhost.

**Não há adaptador de statusLine.** A versão anterior desta spec previa um, e
estava errada para este usuário: o `statusLine` é recurso do Claude Code **no
terminal**, e o Pedro usa o **aplicativo desktop**, que não tem barra de status
para desenhá-lo. Medido em 2026-08-31: o `statusLine` estava instalado no
`~/.claude/settings.json` havia três dias e nunca produziu o arquivo de captura;
a sessão do app se identifica como `entrypoint = claude-desktop`. Os **hooks**,
ao contrário, rodam em toda superfície — terminal, extensões de IDE, app desktop
e web (documentado, e é o que sustenta este componente).

Restrição dura: esses scripts rodam dentro do fluxo do usuário e bloqueiam o
Claude enquanto executam. Timeout ~200 ms, falha silenciosa, nunca escrevem em
stderr, nunca retornam erro. Daemon morto significa buddy desatualizado, nunca
Claude travado.

**Implementação: `curl.exe` puro, sem runtime.** Medido: iniciar o Node custa
205 ms — sozinho já estouraria o orçamento. O `curl` nativo do Windows
(`System32`, v8.18) resolve o adaptador em ~10-20 ms:

```
curl -s --max-time 0.3 --data-binary @- http://127.0.0.1:8787/event
```

O `curl` lê o JSON do hook no stdin e envia ao daemon. O adaptador inteiro é
essa linha.

**2. Observador do Hermes**
Módulo isolado que traduz o `state.db` para o mesmo formato que o Claude produz.
É a fronteira que contém toda a incerteza sobre o Hermes: se ele mudar, só esse
módulo muda.

Mecanismo (definido pelo spike 1): **polling do SQLite**, em cópia ou em modo
somente-leitura. O estado vem da última linha de `messages` da sessão
(`role` + `finish_reason` + `tool_name`); os metadados vêm de `sessions`
(`model`, `cwd`, `title`, contadores de token). Sessões contam como abertas
quando `ended_at IS NULL` **e** `last_activity_at` é recente — só o primeiro
critério não basta, pois há sessões antigas que morreram sem fechar.

O Hermes **tem** um sistema de hooks (`pre_tool_call`, `post_tool_call`,
`on_session_finalize`, `gateway_platform_event`, protocolo quase idêntico ao do
Claude Code), mas ele **não é usado na v1**: cobre apenas o que o polling já
resolve, não possui evento equivalente ao `Stop` (portanto não dispensaria o
`state.db`), e exigiria configurar consentimento numa allowlist. Um mecanismo
que resolve tudo é preferível a dois que se sobrepõem. Fica registrado como
upgrade caso a latência do polling incomode.

**3. Daemon (Node.js)**
Mantém um `AgentState` por agente, aplica a máquina de estados, o decaimento e os
timeouts, e publica o estado agregado. Toda a complexidade do sistema mora aqui,
onde é testável sem hardware.

Runtime: **Node.js** (v24 já instalado). A escolha original era Python, trocada
porque a máquina não tem um Python real — só os stubs da Microsoft Store — e
porque o Node 24 traz SQLite embutido (`node:sqlite`), que era a única razão de
preferir Python (ler o `state.db` do Hermes). O desempenho do runtime é
irrelevante aqui: é um processo de vida longa, e os adaptadores que rodam dentro
do fluxo do usuário não usam Node (ver abaixo).

**4. Firmware (ESP32)**
Camadas que não se conhecem: `rede` (WiFi + WebSocket + parse) → `estado` (struct
+ timers) → `ui` (3 telas) ← `input` (touch → gesto). Mudar um layout não encosta
na rede; corrigir reconexão não encosta no desenho.

**5. Assets**
Sprites do Clawd e do glifo do Hermes, rasterizados em RGB565 e compilados como
arrays na flash.

## Modelo de estado

| Estado | Origem | Significado |
|---|---|---|
| `TRABALHANDO` | `UserPromptSubmit`, `PreToolUse`, `PostToolUse` | Executando algo |
| `PRECISA_DE_VOCE` | `Notification` | Pediu permissão / travado esperando resposta |
| `TERMINOU` | `Stop` | Respondeu e o usuário ainda não viu |
| `LIVRE` | decaimento de `TERMINOU` após 90 s | Sessão aberta, nada acontecendo |
| `DESCONECTADO` | timeout do daemon, `SessionEnd` | Estado desconhecido |

**O Hermes tem 4 desses estados, não 5.** Não existe sinal de "esperando
aprovação" no que ele expõe, então `PRECISA_DE_VOCE` nunca ocorre para ele e a
borda âmbar nunca pulsa na sua tela. O equivalente mais próximo é
`finish_reason=stop`, que já é o `TERMINOU`.

`TERMINOU` existe porque o instante em que o Claude termina é o mais acionável
para o usuário; colapsá-lo em `LIVRE` perderia esse sinal. `DESCONECTADO` existe
porque mostrar "não sei" é preferível a mentir "trabalhando" quando o app fechou
no meio de uma ferramenta.

**Agregação de múltiplas sessões.** O estado de um agente é a redução de N
sessões por prioridade:

```
PRECISA_DE_VOCE > TRABALHANDO > TERMINOU > LIVRE > DESCONECTADO
```

O detalhe exibido (ferramenta, projeto) vem da sessão vencedora. A tela também
mostra a contagem de sessões ativas.

## Protocolo

O daemon envia um objeto completo a cada mudança. Sem deltas.

```json
{
  "t": 1756400000,
  "agents": {
    "claude": {
      "state": "WORKING",
      "since": 1756399880,
      "tool": "Bash",
      "project": "Esp32",
      "sessions": 2,
      "model": "Opus 5",
      "context_pct": 34,
      "usage": { "session_pct": 62, "resets_at": 1756412400, "week_pct": 41, "collected_at": 1756399200 },
      "message": null
    },
    "hermes": {
      "state": "IDLE",
      "since": 1756398000,
      "model": "Hermes 4 70B",
      "context_pct": 12,
      "sessions": 0
    }
  }
}
```

- `since` e `resets_at` são timestamps absolutos: o firmware conta os
  cronômetros e a contagem regressiva sozinho, sem tráfego por segundo.
- **Campos ausentes são legítimos**, não erro. O Hermes não tem `usage`. O
  firmware precisa desenhar bem uma tela com buracos — isso é requisito.
- O ESP32 pede o objeto completo ao (re)conectar.
- **Heartbeat:** o daemon reenvia o objeto ao menos a cada **10 s**, mesmo sem
  mudança. O ESP32 declara `DESCONECTADO` após **30 s** de silêncio.

### Barra de uso da janela de 5h

O valor vem dos **cabeçalhos de rate limit de uma chamada à API**, não do app.
O daemon lê o token OAuth que o Claude Code já guarda em
`~/.claude/.credentials.json`, faz um POST mínimo em
`https://api.anthropic.com/v1/messages` e lê a resposta:

| cabeçalho | vira |
|---|---|
| `anthropic-ratelimit-unified-5h-utilization` | `usage.session_pct` (fração 0..1, x100) |
| `anthropic-ratelimit-unified-5h-reset` | `usage.resets_at` |
| `anthropic-ratelimit-unified-7d-utilization` | `usage.week_pct` |

O limite é da **conta**, não da sessão: a chamada do daemon enxerga a mesma
janela que o app desktop está consumindo. Corpo da chamada: Haiku 4.5,
`max_tokens: 1`, mensagem `"hi"` — o menor request que ainda devolve os
cabeçalhos.

**Isso gasta cota para medir cota**, e não há como não gastar: os cabeçalhos só
vêm numa resposta de verdade. Por isso o intervalo é de **5 minutos**, não de
60 s — 288 chamadas de 1 token por dia em vez de 1.440, sem perda prática de
utilidade, já que a janela é de 5 h.

O daemon **nunca renova o token**: quem renova é o Claude Code. Um 401/403
significa token expirado, e a resposta certa é parar de mandar `usage` até o
Claude Code re-semear o arquivo — não tentar renovar por conta própria.

Por que não pelo app: o `statusLine`, que entrega
`rate_limits.five_hour.used_percentage` pronto, **não roda no app desktop** (ver
"Adaptador do Claude"). O que o app grava em disco é só `quotaLimits`, e só no
instante em que o limite é atingido — traz `resetsAt` e `rateLimitType`, nunca o
percentual. Medido no transcrito real: 4 ocorrências em 2.577 linhas, todas com
`status: "rejected"`, nenhuma com percentual.

Como o valor só existe depois de uma coleta bem-sucedida, o daemon **guarda o
último valor conhecido com a hora de coleta** e o firmware o exibe esmaecido
quando envelhecido, em vez de sumir com a barra.

`usage.collected_at` (epoch, opcional) carrega essa hora de coleta. **Não pode
ser o `t` do topo da mensagem**: o daemon reenvia o objeto inteiro a cada
heartbeat (10 s) mesmo sem mudança, então se o firmware usasse `t` como hora
de coleta o teste de envelhecimento (`agora > collected_at + 300`) nunca
seria verdadeiro — um valor de horas atrás sempre pareceria ter acabado de
chegar, e a barra jamais esmaeceria. `collected_at` é o instante em que o
daemon *leu* o valor da API, não o instante em que reenviou o objeto
que o carrega. Campo ausente (daemon antigo, ou nunca houve sessão ativa)
cai no `t` da mensagem — degrada para o comportamento anterior, não quebra.

## Design visual

**Orientação:** retrato, 240x320.

**Regra:** o *tema* é dono da tela (fundo, tipografia, mascote); o *estado* é
dono de um acento (faixa, borda, palavra). Identidade e estado legíveis numa
olhada, sem competir.

**Temas.** Contraste deliberado entre os dois:

- **Claude** — quente e orgânico: coral `#D97757`, creme `#F0EEE6`, pixel art
  8-bit, o caranguejo **Clawd** (mascote do Claude Code).
- **Hermes** — frio e nobre: **azul profundo e dourado**, tirados do próprio
  mascote oficial (um cavaleiro de elmo alado com caduceu, em ilustração
  desenhada — ver "Origem dos assets"). Azul
  frio contra o coral quente do Claude é o contraste máximo possível entre as
  duas telas.

**As três telas**, navegáveis por swipe, circulares:

```
   TELA 1 — CLAUDE            TELA 2 — HERMES           TELA 3 — OS DOIS
┌──────────────────┐      ┌──────────────────┐      ┌──────────────────┐
│▓▓ CLAUDE CODE  ●●│      │██ HERMES         │      │▓▓ CLAUDE      ●● │
│      (Clawd)     │      │   (glifo alado)  │      │  Clawd  TRABALH. │
│                  │      │                  │      │      4m 12s      │
│  TRABALHANDO     │      │  LIVRE           │      │      Bash·Esp32  │
│  4m 12s          │      │  1h 20m          │      │  ▓▓▓▓▓▓▓░░░ 62%  │
│  Bash · Esp32    │      │  Hermes 4 70B    │      ├──────────────────┤
│  2 sessões       │      │  contexto 12%    │      │██ HERMES         │
│ 5h ▓▓▓▓▓▓▓░░░ 62%│      │  última: 21:04   │      │  glifo    LIVRE  │
│ reseta em 1h58   │      │                  │      │      1h 20m      │
│ ctx ▓▓▓░░░░ 34%  │      │                  │      │      Hermes 4    │
│ Opus 5           │      │                  │      │                  │
│      ● ○ ○       │      │      ○ ● ○       │      │      ○ ○ ●       │
└──────────────────┘      └──────────────────┘      └──────────────────┘
```

**Cores e comportamento de estado** (acento sobre o tema):

| Estado | Cor | Movimento |
|---|---|---|
| `TRABALHANDO` | ciano/azul | pulso lento contínuo na faixa |
| `PRECISA_DE_VOCE` | âmbar | borda inteira pulsando |
| `TERMINOU` | verde | pulso rápido desacelerando ao longo dos 90 s |
| `LIVRE` | cinza-azulado | estático |
| `DESCONECTADO` | cinza morto | tudo dessaturado, mascote parado |

**Animações do Clawd** — 4 a 6 frames, ~96x96, 8-10 fps:
trabalhando (andando/martelando) · precisa de você (acenando) · terminou (garra
erguida) · livre (respirando, piscada ocasional) · desconectado (parado, cinza).

O cavaleiro do Hermes usa os 8 frames oficiais como base da animação de
`TRABALHANDO`; `LIVRE` e `TERMINOU` são derivados (ciclo mais lento, pose
parada). Ele não tem `PRECISA_DE_VOCE` — ver "Modelo de estado".

**Origem dos assets:**

- **Hermes** — 8 frames PNG de 560x500 com transparência, mais uma spritesheet,
  em `AppData\Local\hermes\hermes-agent\apps\desktop\public\`. **Medido em
  2026-08-28: não é pixel art ampliada.** A suposição de que seria uma arte de
  112x100 escalada 5x foi testada e rejeitada — 80,5% dos blocos 5x5 são
  uniformes, mas os blocos de borda têm gradientes de anti-aliasing pixel a
  pixel, incompatíveis com nearest-neighbor. É ilustração nativa em alta
  resolução. A redução para 112x100 usa **média ponderada por alfa** (filtro de
  área), não amostragem.

  Consequência de design, a julgar com a tela acesa: o Hermes renderiza como
  ilustração suave reduzida, enquanto o Clawd renderiza como pixel art 8-bit
  nítida. As duas telas terão linguagens visuais diferentes. Isso pode passar
  como identidade própria de cada agente ou parecer incoerente — a decisão
  precisa do hardware ligado, e as saídas são redesenhar o Hermes como pixel
  art ou aceitar a divergência.
- **Clawd** — **desenhado do zero em pixel art**, no estilo 8-bit laranja do
  original. Não existe spritesheet oficial publicada pela Anthropic.

Ambos são de uso pessoal, num dispositivo local, sem redistribuição.

**Orçamento de renderização** (medido em bancada, não estimado). A 40 MHz, uma
tela cheia de 240x320 custa **31,2 ms** — 32 fps. Portanto:

- animar só o sprite (96x96, redesenho parcial): **~2,5 ms** → os 10 fps do
  design consomem ~2,5% do tempo de CPU disponível para desenho
- trocar de tela: **31 ms** → imperceptível como latência; o wipe direcional é
  escolha estética, não imposição do hardware

O orçamento é folgado. A decisão de não fazer arraste contínuo com o dedo se
mantém, mas por simplicidade de implementação, não por limite de banda.

**Backlight por PWM:** escurece após inatividade, acende quando algo pede
atenção.

## Interação

| Gesto | Efeito |
|---|---|
| Swipe ← / → | Navega entre as 3 telas, circular nos dois sentidos |
| Toque | Acorda o backlight; se houver alerta ativo, **reconhece** (para o pulso da borda, mantém o estado) |
| Toque longo (2 s) | Tela de diagnóstico: SSID, IP, latência do daemon, uptime, versão |

**Auto-navegação:** ao entrar em `PRECISA_DE_VOCE`, o buddy pula sozinho para a
tela do agente que chamou. Ele **não** volta sozinho — depois de chamar, o
usuário fica no comando.

O "reconhecer" é o que torna o alerta tolerável: pulsa até ser visto, então para.

## Tratamento de erros

Princípio: **nada disso pode atrapalhar o trabalho do usuário.**

| Falha | Comportamento |
|---|---|
| WiFi cai | Último estado esmaecido + faixa "sem conexão"; reconexão com backoff |
| Daemon morre | Idem, detectado pelo silêncio do heartbeat |
| Claude fecha no meio de uma tool | Sem evento de hook por **60 s** → daemon marca `DESCONECTADO` |
| Hermes ilegível | Card do Hermes mostra "sem dados"; tela do Claude intocada |
| JSON malformado | Descarta a mensagem, mantém o estado anterior |
| ESP32 reinicia | Reconecta e pede o estado completo |

Cada camada degrada; nenhuma quebra.

## Estratégia de teste

1. **Lógica do daemon — testes automatizados.** Máquina de estados, agregação de
   sessões, decaimento do `TERMINOU`, timeouts: funções puras sobre eventos,
   testáveis sem ESP32 e sem Claude. É onde mora a complexidade e onde os testes
   pagam.
2. **Simulador de agente.** Script que injeta sequências de eventos no daemon
   ("trabalha 30 s, pede permissão, é respondido, termina, esfria"), permitindo
   testar o sistema inteiro sem depender do estado real do Claude.
3. **Modo demo no firmware.** Cicla por todos os estados dos dois agentes com
   dados falsos, sem WiFi e sem daemon. É o que torna iterar em design visual
   viável.
4. **Calibração do touch.** Rotina executada uma vez, constantes gravadas na NVS.
   O XPT2046 é resistivo e vem sem calibração de fábrica.

## Resultados de bancada (2026-08-28)

Validado com um sketch descartável em `bench/display_smoke`, compilado pelo
`arduino-cli` embutido na Arduino IDE (v1.5.1), core `esp32:esp32` 3.3.11,
TFT_eSPI 2.5.43, ESP32 em `COM13`.

| Verificação | Resultado |
|---|---|
| Fiação SPI (`SCK`, `MOSI`, `CS`, `DC`, `RESET`) | OK — display inicializa e reporta 240x320 |
| Ordem de cores | OK — sem inversão RGB/BGR |
| Área endereçável | OK — moldura visível nos 4 lados, sem offset |
| Integridade a 27 / 40 / 80 MHz | Xadrez de 1px limpo nos três, redesenhado em loop |
| Touch (`T_CS`, `T_DIN`, `T_DO`) | OK — `z` de 2-32 em repouso, até 3291 sob o dedo |
| Faixa crua do touch | X: 314-3731 · Y: 390-3646 (escala quase total, sem zona morta) |

**`fillScreen` medido:** 46,6 ms a 27 MHz · **31,2 ms a 40 MHz** · 15,8 ms a
80 MHz. Escala linearmente com o clock, portanto não há gargalo de software.

**Limiar de toque:** `z > 600` dá quase duas ordens de grandeza de margem sobre
o ruído de repouso.

A configuração do TFT_eSPI é passada por flags `-D` na compilação
(`bench/build.sh`), e não editando `User_Setup.h` dentro da biblioteca — assim
ela mora no repositório e sobrevive a reinstalações da lib.

Pendente de bancada: o pino `LED` (spike 2), ainda ligado ao `3V3` fixo.

## Spikes obrigatórios (antes de qualquer código de produto)

Cada um pode mudar uma decisão, e todos são baratos agora e caros depois.

1. ~~**Hermes:** hooks e conteúdo do `state.db`~~ — **RESOLVIDO (2026-08-28).**
   Hooks existem mas não serão usados na v1; o `state.db` entrega estado,
   ferramenta, projeto, modelo e tokens. Mascote oficial encontrado. Ver
   "Observador do Hermes" e "Origem dos assets".
2. **Backlight:** o pino `LED` da placa aceita PWM de um GPIO, ou puxa corrente
   do backlight direto? Verificar antes de sair do `3V3` fixo.
3. ~~**`rate_limits`:** o campo realmente aparece no statusLine JSON desta conta
   e versão do Claude Code?~~ — **RESOLVIDO (2026-08-31), com a pergunta
   trocada.** A pergunta original pressupunha o Claude Code no terminal. O
   usuário usa o **app desktop**, onde o statusLine não roda, então a resposta
   seria irrelevante mesmo se fosse sim. A pergunta certa era "de onde vem o
   percentual da janela de 5 h para quem usa o app?", e a resposta são os
   cabeçalhos de rate limit de uma chamada à API — ver "Barra de uso da janela
   de 5h" e "Adaptador do Claude". O nome do campo no statusLine também estava
   errado aqui: é `rate_limits.five_hour.used_percentage`, não
   `rate_limits.session.used_percentage`.

## Fora de escopo

- LCD I2C 16x2 e TFT 1.3" 240x240
- Qualquer agente além de Claude Code e Hermes
- Controlar os agentes a partir do dispositivo (é um mostrador, não um teclado)
- Histórico persistente, gráficos ao longo do tempo
- Alerta sonoro (buzzer não está no hardware disponível)
- Caixa/gabinete e versão soldada — depois do firmware validado

## Riscos conhecidos

| Risco | Mitigação |
|---|---|
| ~~Hermes pode não expor estado suficiente~~ | **Descartado** — o `state.db` expõe estado, ferramenta, projeto, modelo e tokens (spike 1) |
| ~~SPI instável em protoboard~~ | **Descartado** — validado limpo até 80 MHz; produto roda a 40 MHz com margem |
| `rate_limits` pode não estar disponível | Spike 3 antes de projetar em cima; fallback é somar os `usage` dos transcripts JSONL |
| Hooks lentos travando o Claude | Timeout de 200 ms e falha silenciosa como requisito, não como otimização |
| Flash insuficiente para os sprites | ~18 KB por frame de 96x96 RGB565; orçamento cabe, mas medir cedo |
