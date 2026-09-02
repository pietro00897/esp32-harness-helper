# ESP32 Help Buddy — estado do firmware e do daemon

**Data:** 2026-08-31
**Branch:** `daemon-v1`
**Spec:** [`docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md`](superpowers/specs/2026-08-28-esp32-help-buddy-design.md)
**Plano do firmware:** [`docs/superpowers/plans/2026-08-28-firmware-esp32.md`](superpowers/plans/2026-08-28-firmware-esp32.md)
**Plano do daemon:** [`.superpowers/sdd/2026-08-31-daemon-node/`](../.superpowers/sdd/2026-08-31-daemon-node/)

## O que existe

Os dois lados do sistema estão completos: o firmware do ESP32 e o daemon Node
que fala com ele e com o Claude Code.

### Firmware

- **93 asserções** de lógica pura, rodando **no próprio ESP32** e verificadas
  por `firmware/test.sh`
- Animações oficiais do Clawd, todas as quatro poses
- **Build real: 45% da flash, 15% da RAM** (medido nesta rodada:
  1.419.167 de 3.145.728 bytes de flash; 49.784 de 327.680 bytes de RAM)

```bash
cd firmware
bash build.sh helpbuddy COM13   # compila e grava
bash test.sh COM13              # roda a suite de logica no ESP32
```

`test.sh` grava um binário diferente na placa — regrave `helpbuddy` depois.

### Daemon

- **65 testes, todos passando** (`cd daemon && npm test`), cobrindo a
  máquina de estados, a tradução de eventos de hook, a coleta de uso da API,
  a leitura do Hermes e o instalador de hooks
- **8 módulos**: máquina de estados com decaimento e timeout, agregação
  entre sessões, tradução de eventos do Claude Code, leitura do `state.db`
  do Hermes, coleta da barra de 5h/7d, protocolo do WebSocket, servidor, e
  o instalador de hooks (`instalar.js`)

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
