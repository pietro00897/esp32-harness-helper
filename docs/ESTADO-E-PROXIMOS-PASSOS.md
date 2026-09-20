# ESP32 Help Buddy — estado do firmware e do daemon

> **Comece pelo [`README.md`](../README.md) da raiz:** ele tem a ligação dos
> pinos, a instalação passo a passo e o roteiro de diagnóstico. Este documento
> é o registro de estado do projeto, não o manual.

**Data:** 2026-09-20
**Branch:** `main`
**Spec:** [`docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md`](superpowers/specs/2026-08-28-esp32-help-buddy-design.md)
**Plano do firmware:** [`docs/superpowers/plans/2026-08-28-firmware-esp32.md`](superpowers/plans/2026-08-28-firmware-esp32.md)
**Plano do daemon:** [`.superpowers/sdd/2026-08-31-daemon-node/`](../.superpowers/sdd/2026-08-31-daemon-node/)

## O que existe

Os dois lados do sistema estão completos: o firmware do ESP32 e o daemon Node
que fala com ele e com as harness de código do PC.

**Os agentes são uma lista, não campos fixos.** O daemon decide quais e
quantos existem (hoje Claude Code, Hermes e Antigravity, teto de 4) e em que
ordem; o firmware desenha o que chegar e só conhece `id` para escolher tema e
mascote — id desconhecido ganha um distintivo genérico com a inicial. Somar
outra harness é uma linha no vetor `AGENTES` de `daemon/src/principal.js` mais
um módulo de fonte, sem tocar no firmware.

### Firmware

- **asserções de lógica pura** rodando **no próprio ESP32**, verificadas por
  `firmware/test.sh` (inclui o parse da lista de agentes, a navegação sobre N
  telas e o alvo do botão de recalibrar)
- Animações oficiais do Clawd, todas as quatro poses
- Botão **RECALIBRAR TOQUE** na tela de diagnóstico: refaz a calibração pelo
  próprio aparelho, sem PC e sem reiniciar
- **Build real: 45% da flash, 15% da RAM** (medido nesta rodada:
  1.419.167 de 3.145.728 bytes de flash; 49.784 de 327.680 bytes de RAM)

```bash
cd firmware
bash build.sh helpbuddy COM13   # compila e grava
bash test.sh COM13              # roda a suite de logica no ESP32
```

`test.sh` grava um binário diferente na placa — regrave `helpbuddy` depois.

### Daemon

- **135 testes, todos passando** (`cd daemon && npm test`), cobrindo a
  máquina de estados, a tradução de eventos de hook, a coleta de uso da API,
  a leitura do Hermes e do Antigravity, o protocolo e o instalador de hooks
- Módulos: máquina de estados com decaimento e timeout, agregação entre
  sessões, tradução de eventos do Claude Code, leitura do `state.db` do
  Hermes, leitura do `conversation_summaries.db` do Antigravity, coleta da
  barra de 5h/7d, janela das 4h, protocolo do WebSocket, servidor, pausa e
  o instalador de hooks (`instalar.js`)

Duas descobertas do banco do Antigravity que viraram código (ambas medidas,
não deduzidas — veja os comentários em `src/antigravity.js`): o `status`
oscila `RUNNING`/`IDLE` várias vezes por minuto dentro de **uma** tarefa,
então quem manda é `not_fully_idle`; e conversas nascem com o `DateTime` zero
do .NET (`0001-01-01`), que o `Date.parse` aceita — aceitá-lo daria um
cronômetro de meio milhão de horas na tela.

```bash
cd daemon && npm start
```

O endereço do PC (`HB_WS_HOST` em `firmware/helpbuddy/config.h`) já foi
corrigido para o IPv4 medido nesta máquina (`192.168.15.13`), no lugar de
`helpbuddy-pc.local`, que não resolvia: nada no firmware chama
`MDNS.begin()`, e nenhum daemon anuncia esse nome. Essa era a falha mais
provável no primeiro uso.

## O que falta você fazer

Nesta ordem:

### 1. Preencher as credenciais de WiFi

`firmware/helpbuddy/secrets.h` está no `.gitignore` e contém apenas
exemplos. Coloque o SSID e a senha reais.

**A rede precisa ser 2.4 GHz.** O ESP32 não enxerga 5 GHz, e o sintoma de
uma rede 5 GHz é idêntico ao de senha errada: o IP fica em `0.0.0.0`.

### 2. Gravar o firmware real

```bash
cd firmware && bash build.sh helpbuddy COM13
```

Confirme que `HB_MODO_DEMO`, em `firmware/helpbuddy/config.h`, vale `0` —
o firmware real, não o demo.

### 3. Calibrar o toque

No primeiro boot com NVS vazia a placa mostra quatro miras magenta e
espera. Toque no centro de cada uma, veja "Calibrado e salvo", e
**resete de novo**: a calibração não pode reaparecer. Se reaparecer, a
persistência falhou e isso é um defeito a reportar.

Depois disso, refazer não precisa mais de PC: toque longo (2 s) abre o
diagnóstico, que tem um botão **RECALIBRAR TOQUE**. O botão é grande de
propósito, mas não é infalível — se a calibração inverter os eixos, nenhum
alvo parado resolve e aí é `esptool erase-region 0x9000 0x5000`.

### 4. Instalar os hooks do Claude Code

```bash
cd daemon && node instalar.js
```

Faz backup do `settings.json` antes de mexer, preserva as outras chaves
que já estiverem lá, e é idempotente — rodar duas vezes não duplica hook.
`node instalar.js --remover` desfaz a instalação.

### 5. Subir o daemon e observar a tela

```bash
cd daemon && npm start
```

## Como verificar que funcionou

- os estados aparecem na tela conforme o Claude trabalha: `TRABALHANDO`,
  `PRECISA DE VOCE` com a borda âmbar pulsando, `TERMINOU`, decaindo para
  `LIVRE`
- matar o daemon (Ctrl+C) com o buddy ligado: em até 30 s a tela mostra
  `SEM CONEXAO`
- subir o daemon de novo: o ESP32 reconecta sozinho, sem reset

## O que a barra de 5 h custa

A coleta de uso chama a API do Claude a cada 5 minutos com um request de
1 token, só para ler os cabeçalhos de rate limit da resposta. Isso gasta um
pouquinho da própria cota de 5 h para medir a cota — não existe forma de
medir sem gastar.

## Spikes ainda abertos

- **Spike 2 — brilho por PWM.** O pino `LED` da tela segue no `3V3` fixo.
  O teste seguro é `LED` → resistor de 220 Ω → `3V3`. Se o brilho não cair,
  o pino é entrada de controle e aceita PWM no `D26`. Sem isso o buddy fica
  com brilho fixo, e o "toque acorda o backlight" não faz nada.

## Limitação conhecida

O `ctx %` do Claude fica em `-1` (o firmware esconde a linha quando isso
acontece) porque o payload de hook do Claude Code não carrega o contexto
usado, e não existe outra fonte para esse dado. O contexto do Hermes
aparece normalmente, porque vem do `state.db` do Hermes, não de um hook.
