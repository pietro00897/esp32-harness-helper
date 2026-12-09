# ESP32 Help Buddy

Um mascote de mesa que mostra, numa telinha ligada a um ESP32, o que os seus
agentes de código estão fazendo no PC: trabalhando, esperando você, terminou
ou livre — além da barra da janela de 5 h de uso do Claude.

Hoje vêm três de fábrica: **Claude Code**, **Hermes Agent** e **Antigravity**.
Acrescentar outra harness é uma linha no daemon — o firmware não conhece
nenhuma delas pelo nome (veja [`daemon/README.md`](daemon/README.md)).

> **In English:** a desk companion built on an ESP32 with a 2.4" ILI9341 touch
> display. A small Node.js daemon on the PC watches AI coding agents (Claude Code,
> Hermes Agent, Antigravity) and streams their state over WiFi/WebSocket; the
> firmware draws an animated mascot per agent, shows when one is waiting for
> you, and shows the Claude 5-hour usage window.

### Destaques técnicos

- **Firmware em C++ (Arduino/ESP32):** tela TFT SPI com TFT_eSPI, touch XPT2046
  com calibração própria, gestos de deslizar e animações em sprites.
- **Lógica separada do hardware:** a biblioteca `helpbuddy_core` (estado dos
  agentes, protocolo, gestos) é testada com asserções de lógica que rodam dentro do ESP32.
- **Daemon Node.js:** recebe hooks HTTP do Claude Code, lê os bancos SQLite do
  Hermes e do Antigravity e publica tudo por WebSocket; 100+ testes com `node:test`.
- **Protótipo físico funcionando:** ESP32 DevKit V1 + display em protoboard, com a
  fiação documentada na seção 2.

```
┌──────────────┐  hooks (HTTP)   ┌──────────────────────┐  WebSocket   ┌──────────────┐
│ Claude Code  │ ──────────────▶ │                      │ ───────────▶ │              │
└──────────────┘                 │                      │   (WiFi)     │  ESP32 + TFT │
┌──────────────┐  lê state.db    │   daemon Node (PC)   │              │   (mascote)  │
│ Hermes Agent │ ──────────────▶ │                      │              └──────────────┘
└──────────────┘                 │  porta 8787          │
┌──────────────┐  lê o SQLite    │                      │
│ Antigravity  │ ──────────────▶ │                      │
└──────────────┘                 └──────────┬───────────┘
                                            │ 1 request de 1 token a cada 5 min
                                            ▼
                                 api.anthropic.com (cabeçalhos de rate limit → barra de 5 h)
```

O projeto tem duas metades que precisam estar de pé ao mesmo tempo:

| Pasta | O que é |
|---|---|
| [`firmware/`](firmware) | C++ do ESP32: desenha a tela, lê o toque, conecta no WiFi e no daemon |
| [`daemon/`](daemon) | Node.js no PC: observa Claude e Hermes e publica o estado por WebSocket |

Cada metade sozinha não faz nada útil: o ESP32 sem daemon mostra "SEM CONEXÃO",
e o daemon sem ESP32 só fica esperando alguém conectar.

---

## 1. O que você precisa

### Hardware

| Item | Detalhe |
|---|---|
| Placa | ESP32 DevKit V1, 30 pinos (ESP32-WROOM-32) |
| Tela | TFT 2.4" SPI 240×320, controlador **ILI9341** com touch **XPT2046** (a PCB vermelha comum, 3,3 V) |
| Montagem | Protoboard + jumpers macho-macho (ou solda direta) |
| Cabo | USB com dados (não só carga) do ESP32 para o PC |

### Software no PC (Windows)

- **Node.js 24 ou mais novo** (o daemon usa `node:sqlite` embutido, que só existe nas versões recentes)
- **Arduino IDE 2.x** instalada — o `firmware/build.sh` usa o `arduino-cli` que vem dentro dela
- **Git Bash** (para rodar os `.sh`)
- **Claude Code** (a versão que você já usa) e, se quiser o card do Hermes, o **Hermes Desktop**

> Os scripts assumem o caminho padrão da Arduino IDE
> (`C:\Users\<você>\AppData\Local\Programs\Arduino IDE\...`). Se a sua estiver
> em outro lugar, ajuste a variável `CLI` no topo de `firmware/build.sh`.

### Rede

- PC e ESP32 na **mesma rede**, e ela precisa ser **2,4 GHz**. O ESP32 não enxerga 5 GHz — e o sintoma é idêntico ao de senha errada (IP `0.0.0.0`). Roteador com as duas bandas na mesma rede costuma funcionar; se não, use o SSID só-2,4.
- O PC deve ter **IP fixo** (ou reserva de DHCP no roteador), porque o endereço dele fica gravado no firmware.

---

## 2. Ligações (fiação)

A tela e o touch dividem o mesmo barramento SPI (VSPI); o que os distingue é o
pino `CS` de cada um. Rótulos como escritos nas placas — no DevKit, `Dnn` = `GPIOnn`.

| Pino da tela | Liga em (ESP32) | Observação |
|---|---|---|
| `VCC` | `3V3` | **3,3 V**, não 5 V |
| `GND` | `GND` | |
| `CS` | `D22` | chip-select do display |
| `RESET` | `D27` | |
| `DC` / `RS` | `D21` | |
| `SDI (MOSI)` | `D23` | |
| `SCK` | `D18` | |
| `LED` | `3V3` | backlight, fixo ligado (ver "Limitações") |
| `SDO (MISO)` | `D19` | |
| `T_CLK` | `D18` | **compartilhado** com `SCK` (mesmo fio) |
| `T_CS` | `D33` | chip-select do touch |
| `T_DIN` | `D23` | **compartilhado** com `MOSI` |
| `T_DO` | `D19` | **compartilhado** com `MISO` — necessário, é por onde volta a coordenada |
| `T_IRQ` | `D32` | opcional; sem ele o firmware faz polling |

Os pinos do slot SD (`SD_CS`, `SD_MOSI`, `SD_MISO`, `SD_SCK`) ficam **desconectados**.

Evitamos de propósito os pinos de boot (`0`, `2`, `5`, `12`, `15`) e as UARTs
(`TX0/RX0`, `TX2/RX2`).

```
   Tela (J2)                    ESP32 DevKit V1
  ┌─────────┐
  │ VCC     ├───────────────────  3V3
  │ GND     ├───────────────────  GND
  │ CS      ├───────────────────  D22
  │ RESET   ├───────────────────  D27
  │ DC/RS   ├───────────────────  D21
  │ SDI     ├──────┬────────────  D23  (MOSI)
  │ T_DIN   ├──────┘
  │ SCK     ├──────┬────────────  D18  (SCK)
  │ T_CLK   ├──────┘
  │ SDO     ├──────┬────────────  D19  (MISO)
  │ T_DO    ├──────┘
  │ LED     ├───────────────────  3V3
  │ T_CS    ├───────────────────  D33
  │ T_IRQ   ├───────────────────  D32  (opcional)
  └─────────┘
```

**Alimentação:** só o USB do PC. A tela consome ~100 mA com backlight, dentro da
folga do regulador da placa. Se usar o módulo de alimentação da protoboard,
**não** ligue ele e o USB ao mesmo tempo.

> Os números dos pinos não estão no código do sketch: entram como flags `-D` do
> compilador em [`firmware/build.sh`](firmware/build.sh) (`TFT_CS=22`,
> `TFT_DC=21`, `TFT_RST=27`, `TOUCH_CS=33` etc.). Se mudar a fiação, mude lá —
> não edite o `User_Setup.h` da biblioteca.

---

## 3. Instalando o firmware

### 3.1 Núcleo ESP32 e bibliotecas

Na Arduino IDE (ou pelo `arduino-cli`), instale:

- Placa **esp32 by Espressif**, versão **3.3.x** (testado na 3.3.11)
- Bibliotecas: **TFT_eSPI** (2.5.x), **ArduinoJson** (**v7**, não a 6), **WebSockets** (Markus Sattler / Links2004)

```bash
CLI="/c/Users/$USER/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
"$CLI" core install esp32:esp32
"$CLI" lib install "TFT_eSPI" "ArduinoJson" "WebSockets"
```

A lógica pura (máquina de estados, protocolo, gestos, formatação) mora em
`firmware/libraries/helpbuddy_core/` e já vem no repositório — o `build.sh`
aponta pra ela sozinho.

### 3.2 Suas credenciais de WiFi — `secrets.h`

O arquivo `firmware/helpbuddy/secrets.h` **não vai pro GitHub** (está no
`.gitignore`). Crie-o com o conteúdo:

```cpp
#pragma once
#define HB_WIFI_SSID  "nome-da-sua-rede-2.4GHz"
#define HB_WIFI_SENHA "senha-da-rede"
```

### 3.3 O IP do seu PC — `config.h`

Abra [`firmware/helpbuddy/config.h`](firmware/helpbuddy/config.h) e ponha o IPv4
do PC em `HB_WS_HOST`. Descubra com `ipconfig` (o "Endereço IPv4" do adaptador
Wi-Fi/Ethernet da mesma rede do ESP32):

```cpp
#define HB_WS_HOST "192.168.15.13"   // <- o SEU IP
#define HB_WS_PORT 8787
```

> Não use nome tipo `meupc.local`: o firmware não faz mDNS, então nome não resolve.
> Confirme também que `HB_MODO_DEMO` vale `0` (o `1` cicla estados falsos, só pra
> ver o visual sem WiFi nem daemon).

### 3.4 Compilar e gravar

Descubra a porta COM da placa (Gerenciador de Dispositivos → Portas) e rode:

```bash
cd firmware
bash build.sh helpbuddy COM13      # troque COM13 pela sua porta
```

Se a gravação não conectar, segure o botão **BOOT** da placa enquanto aparece
"Connecting....", e solte quando começar a gravar.

### 3.5 Calibrar o toque (primeiro boot)

Com a memória NVS vazia, a placa mostra **quatro miras magenta** nos cantos.
Toque no **centro de cada uma**, com o dedo (ou a ponta de uma caneta
capacitiva/plástico), sem pressa. Aparece "Calibrado e salvo". Resete a placa
uma vez para confirmar que a calibração **não** reaparece.

Quer refazer (toque impreciso)? O caminho normal é pelo próprio aparelho:
**toque longo (2 s) → botão "RECALIBRAR TOQUE"**. Não precisa de PC nem
reiniciar.

Se a calibração estiver tão ruim que você não consegue nem acertar o botão
(eixos invertidos, por exemplo), apague a partição de calibração pelo PC e
reinicie:

```bash
python -m esptool --chip esp32 --port COM13 erase-region 0x9000 0x5000
```

(ou o `esptool.exe` que vem no núcleo esp32 da Arduino IDE). Não precisa regravar o firmware.

---

## 4. Instalando o daemon (no PC)

```bash
cd daemon
npm install
```

### 4.1 Hooks do Claude Code

O Claude Code avisa o daemon de cada evento (começou a usar uma ferramenta,
terminou, pediu permissão...) através de *hooks*. Registre-os uma vez:

```bash
node instalar.js
```

Isso edita `~/.claude/settings.json` — **faz backup antes** (`settings.json.helpbuddy-bak`),
preserva tudo que já estava lá e é idempotente. Se o JSON estiver inválido ele
aborta sem tocar em nada. Para desfazer: `node instalar.js --remover`.

> Hooks só valem para sessões do Claude Code abertas **depois** da instalação.
> Abra uma sessão nova.

### 4.2 A barra de 5 h — token do Claude (`daemon/.env`)

A barra de uso lê os cabeçalhos de rate limit da API. Para isso o daemon precisa
de um token OAuth da sua assinatura. Há dois casos:

- **Conta pessoal comum:** o daemon lê sozinho de `~/.claude/.credentials.json`. Não precisa fazer nada.
- **Conta gerida por SSO/organização** (o arquivo acima não tem token utilizável): gere um token de longa duração:

  ```bash
  claude setup-token
  ```

  Ele abre o navegador pra você autorizar e imprime um token `sk-ant-oat01-...`.
  Copie `daemon/.env.example` para `daemon/.env` e cole lá:

  ```
  ANTHROPIC_API_KEY=sk-ant-oat01-...seu-token...
  ```

  O `.env` é gitignorado. **Nunca** cole o token no código, no chat ou num commit.
  (Se o `claude` não estiver no PATH, o executável fica em
  `%APPDATA%\Claude\claude-code\<versão>\claude.exe`.)

Sem token nenhum, tudo funciona **menos** a barra de 5 h (a tela mostra "uso indisponível").

> ⚠️ A coleta custa um pouquinho da sua própria cota: 1 request de 1 token a cada
> 5 minutos. Não dá pra medir a cota sem gastá-la. `npm run pausar-uso` desliga;
> `npm run retomar-uso` religa — sem reiniciar o daemon.

### 4.3 Liberar a porta no firewall do Windows

O ESP32 conecta no PC pela rede, então o Windows precisa deixar a porta **8787**
entrar. Na primeira execução o Windows pergunta — marque **Rede privada**. Ou, num
PowerShell **como administrador**:

```powershell
New-NetFirewallRule -DisplayName "Help Buddy daemon" -Direction Inbound -Protocol TCP -LocalPort 8787 -Action Allow -Profile Private
```

Sintoma de firewall bloqueando: a tela do ESP32 mostra o IP certo, mas fica
"SEM CONEXÃO". (E confirme que a rede do Windows está como **Privada**, não Pública.)

### 4.4 Rodar

**Para testar** (fica preso no terminal):

```bash
npm start
```

**Para uso de verdade** — escondido, com ícone na bandeja do sistema e subindo
sozinho quando o Windows liga:

```bash
node iniciar-com-windows.js
```

Isso coloca um atalho invisível na pasta Inicializar. A partir do próximo login
(ou já, com o comando `wscript.exe "<caminho impresso>"`) sobe o ícone de bandeja
que liga o daemon sem janela nenhuma. Botão direito no ícone: pausar/retomar a
coleta de uso, abrir o log, sair. Se o daemon cair, o ícone religa em até 30 s.
Logs em `daemon/daemon.out.log` e `daemon/daemon.err.log`. Desfazer:
`node iniciar-com-windows.js --remover`.

> Depois de mudar `.env` ou o código do daemon, reinicie-o: "Sair" no ícone da
> bandeja e abra de novo, ou encerre o `node.exe` e o vigia sobe outro.

---

## 5. Como usar

### As telas (deslize o dedo para os lados)

Uma tela cheia por agente, mais uma **"Todos"** no fim com todos empilhados em
cartões compactos. Com os três de fábrica são 4 telas; os pontinhos no rodapé
indicam onde você está.

| Tela | Mostra |
|---|---|
| **Claude** | Clawd animado, estado, cronômetro, ferramenta, projeto, nº de sessões e a **barra de 5 h** com o horário de reset |
| **Hermes** | o cavaleiro, estado, cronômetro, modelo e tokens acumulados da sessão |
| **Antigravity** | distintivo com a inicial, estado, cronômetro, sub-agente em uso (`qa_specialist`…) e projeto |
| **Todos** | um cartão compacto por agente; a altura de cada um se ajusta a quantos existem |

Cada agente tem cor própria (coral, dourado, violeta). Uma harness que o
firmware não conheça ganha um distintivo com a inicial e uma cor neutra — não
empresta o mascote de outro.

### Os estados

| Tela mostra | Significa |
|---|---|
| `TRABALHANDO` | o agente está rodando uma ferramenta / respondendo |
| `PRECISA DE VOCÊ` | Claude pediu permissão ou fez uma pergunta — a **borda âmbar pulsa** e a tela pula sozinha pro Claude. **Toque** para reconhecer |
| `TERMINOU` | acabou de concluir; vira `LIVRE` após ~90 s |
| `LIVRE` | ocioso |
| `SEM CONEXÃO` | o daemon não responde há mais de 30 s, ou não há sessão conhecida |

### Gestos

- **Deslizar** esquerda/direita — troca de tela (uns 40 px já bastam, de qualquer ponto da tela)
- **Toque** — reconhece o alerta "precisa de você"
- **Toque longo (2 s)** — abre/fecha a **tela de diagnóstico** (SSID, IP, uptime, conectado ou não). É a primeira coisa a olhar quando algo não conecta.
- **Botão "RECALIBRAR TOQUE"** — dentro do diagnóstico. Refaz a calibração das quatro miras na hora e já aplica, sem reiniciar e sem PC.

### A janela de 5 h sempre começa às 4 h

Por pedido de uso, o daemon **não faz nenhuma chamada de uso entre 00:30 e 04:00**
(hora local) — para a própria coleta não abrir a janela de 5 h de madrugada — e
**às 04:00 em ponto força uma coleta**, abrindo a janela sempre no mesmo horário.
Detalhes em [`daemon/src/janela4h.js`](daemon/src/janela4h.js). Para mudar os
horários, edite as constantes no topo desse arquivo. Vale junto com a pausa manual
(que sempre vence).

---

## 6. Algo não funciona? Roteiro de diagnóstico

Comece **sempre** pela tela de diagnóstico (toque longo de 2 s).

| Sintoma | Causa provável | O que fazer |
|---|---|---|
| IP `0.0.0.0` / não pega WiFi | rede 5 GHz ou senha errada em `secrets.h` | use rede 2,4 GHz; confira SSID/senha; regrave |
| IP ok, mas "SEM CONEXÃO" | daemon não está rodando, IP em `HB_WS_HOST` errado, ou firewall | confira `netstat -ano \| findstr 8787`; refaça `ipconfig`; libere a porta (4.3) |
| Diagnóstico diz conectado, mas a tela do Claude fica vazia | hooks não instalados / sessão antiga | `node instalar.js` e abra uma sessão **nova** do Claude Code |
| Barra de 5 h em "uso indisponível" | sem token, token expirado, ou dentro da janela 00:30–04:00 | veja 4.2; `daemon/daemon.err.log` mostra "credencial invalida ou expirada" |
| Barra de 5 h "travada" num valor velho | (versões antigas) token expirou | atualize o daemon; gere novo token com `claude setup-token` |
| Card do Hermes em "sem conexão" | o app não está aberto, ou o caminho do banco mudou | o daemon lê `%LOCALAPPDATA%\hermes\state.db`; se estiver em outro lugar, defina a variável `HB_HERMES_DB` |
| Card do Antigravity em "sem conexão" | nada rodou nele nas últimas 48 h, ou o caminho mudou | o daemon lê `~/.gemini/antigravity/conversation_summaries.db`; senão, `HB_ANTIGRAVITY_DB` |
| Toque impreciso / precisa apertar forte | calibração ruim | toque longo → botão "RECALIBRAR TOQUE" (3.5) |
| Tela em branco / cores estranhas | fiação ou `SPI_FREQUENCY` alto demais | confira a tabela da seção 2 |

### Variáveis de ambiente do daemon

Podem vir do ambiente ou de `daemon/.env` (o ambiente vence).

| Variável | Para quê |
|---|---|
| `ANTHROPIC_API_KEY` | token OAuth (`sk-ant-oat01-…`) ou chave de API da barra de uso |
| `HB_HERMES_DB` | caminho do `state.db` do Hermes, se não for o padrão |
| `HB_SEM_USO=1` | sobe já com a coleta de uso pausada |
| `HB_SETTINGS` | outro `settings.json` para o `instalar.js` editar (útil pra testar) |

---

## 7. Testes

```bash
# daemon (Node) — 100+ testes de lógica, sem hardware nem rede
cd daemon && npm test

# firmware — ~90 asserções de lógica pura, rodando DENTRO do ESP32
cd firmware && bash test.sh COM13
bash build.sh helpbuddy COM13      # regrave o firmware real depois!
```

`test.sh` grava um binário de teste na placa; ela só volta a funcionar como buddy
depois de você regravar o `helpbuddy`.

---

## 8. Estrutura do repositório

```
firmware/
  helpbuddy/            sketch principal
    arte.cpp              mascotes: sprites, animações e o distintivo genérico
    screen_agente.cpp     tela cheia de UM agente (serve para todos)
    screen_todos.cpp      todos empilhados em cartões compactos
    screen_diag.cpp       diagnóstico + botão de recalibrar
    ui.cpp                Router: navegação, wipe, borda de alerta
    net.cpp · touchcal.cpp  WiFi/WebSocket e calibração do toque
  libraries/helpbuddy_core/   lógica pura e testável, sem nada de hardware
    agent_state.h         lista de agentes, decaimento, timeout, navegação
    protocol.h            parse do JSON do daemon
    theme.h · format.h · gesture.h · botoes.h
  test_logic/           suíte de lógica que roda no ESP32
  tools/                conversores de assets (GIF/Lottie → grade de pixels)
  build.sh · test.sh    compilar/gravar e testar
daemon/
  src/                  estado, claude, hermes, antigravity, uso, protocolo,
                        servidor, janela4h…
  test/                 testes (node:test)
  instalar.js           instala/remove os hooks do Claude Code
  bandeja.ps1           ícone de bandeja + vigia do daemon
  iniciar-com-windows.js  autostart invisível
docs/                   spec de design, planos e estado do projeto
bench/                  testes de bancada do display
```

Leitura adicional: [`daemon/README.md`](daemon/README.md) (detalhes do daemon),
[`docs/ESTADO-E-PROXIMOS-PASSOS.md`](docs/ESTADO-E-PROXIMOS-PASSOS.md) e a
[spec de design](docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md).

## 9. Limitações conhecidas

- **Contexto (`ctx %`) do Claude não aparece:** o payload dos hooks não traz o contexto usado. O Hermes mostra tokens acumulados da sessão (o banco dele também não guarda a janela de contexto).
- **Só o Claude Code mostra "PRECISA DE VOCÊ":** nem o Hermes nem o Antigravity expõem um estado de "esperando aprovação" nos dados que dá para ler, então a borda âmbar nunca pulsa por eles. Não é uma escolha de design: é o que existe na fonte.
- **O Antigravity não mostra modelo nem tokens:** o resumo de conversa dele não guarda nenhum dos dois.
- **Backlight sem controle:** o pino `LED` da tela está fixo no `3V3`. Controlar o brilho por PWM (`D26`) depende de um teste de bancada ainda não feito.
- **Rede local sem autenticação:** o daemon escuta em todas as interfaces na porta 8787 e aceita conexões de qualquer dispositivo da sua rede local. Use só em rede de casa/confiável.
- **Windows-only:** o instalador de autostart, a bandeja e os caminhos do Hermes assumem Windows.

## Créditos da arte

As animações do mascote do Claude foram convertidas a partir da arte oficial do
Clawd, da Anthropic, e o ícone do Hermes vem da arte do Hermes Agent. Essas
artes pertencem aos seus donos e estão aqui só para uso pessoal neste
protótipo. O código do projeto é de autoria própria.
