# ESP32 Help Buddy — estado do firmware e próximos passos

**Data:** 2026-08-29
**Branch:** `firmware-v1` (30 commits a partir de `main`)
**Spec:** [`docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md`](superpowers/specs/2026-08-28-esp32-help-buddy-design.md)
**Plano:** [`docs/superpowers/plans/2026-08-28-firmware-esp32.md`](superpowers/plans/2026-08-28-firmware-esp32.md)

## O que existe

O firmware está completo e revisado. As 14 tarefas do plano foram implementadas,
cada uma com revisão de conformidade e de qualidade, seguidas de uma revisão do
branch inteiro e de uma onda final de correção.

- **93 asserções** de lógica pura, rodando **no próprio ESP32** e verificadas por
  `firmware/test.sh`
- **Build real:** 49% da flash, 15% da RAM · **Build demo:** 26% e 9%
- **Hardware validado em bancada:** SPI limpo até 80 MHz (roda a 40 por margem),
  touch com faixa X 314-3731 e Y 390-3646, `fillScreen` em 31 ms a 40 MHz

### Como compilar e gravar

```bash
cd firmware
bash build.sh helpbuddy COM13   # compila e grava
bash test.sh COM13              # roda a suíte de lógica no ESP32
```

`test.sh` grava um binário diferente na placa — regrave `helpbuddy` depois.

`HB_MODO_DEMO` em `firmware/helpbuddy/config.h` vale `0` no repositório (produto
real). Trocar para `1` compila um firmware que cicla todos os estados sem WiFi e
sem daemon, para julgar o visual.

## O que falta você fazer

### 1. Calibrar o toque

Ainda não foi feito. No primeiro boot com NVS vazia a placa mostra quatro miras
magenta e **espera**. Toque no centro de cada uma, veja "Calibrado e salvo", e
**resete de novo**: a calibração não pode reaparecer. Se reaparecer, a persistência
falhou e isso é um defeito a reportar.

### 2. Preencher as credenciais de WiFi

`firmware/helpbuddy/secrets.h` está no `.gitignore` e contém apenas exemplos.
Coloque o SSID e a senha reais.

**A rede precisa ser 2.4 GHz.** O ESP32 não enxerga 5 GHz, e o sintoma de uma
rede 5 GHz é idêntico ao de senha errada: o IP fica em `0.0.0.0`.

### 3. Corrigir o endereço do servidor

`HB_WS_HOST` em `config.h` está como `helpbuddy-pc.local`, mas **nada no firmware
chama `MDNS.begin()`** e o daemon ainda não existe para anunciar esse nome. Esse
endereço não resolve. Troque pelo IPv4 do PC (`ipconfig`).

Esta é a falha mais provável no primeiro uso.

### 4. Exercitar a rede sem daemon

O caminho de rede nunca foi testado ponta a ponta. O `ws` já está instalado em
`firmware/tools/node_modules`, e o servidor de mentira está no plano, na Task 13,
Step 4. Vale cinco minutos:

- suba o servidor e confirme que a tela mostra os dados dele
- **mate o servidor** e confirme `SEM CONEXAO` após 30 segundos
- **suba de novo** e confirme que o ESP32 reconecta sozinho, sem reset

Reconexão e degradação foram raciocinadas e revisadas, nunca observadas.

### 5. Verificar o que só o dedo e o olho verificam

- swipe nos dois sentidos navegando entre as três telas, de forma circular
- toque reconhecendo um alerta: a borda âmbar para de pulsar **e some**
- toque longo de 2 s abrindo e fechando o diagnóstico
- o Clawd na tela dupla mostrando a pose certa para cada estado
- o modelo ("Opus 5") não encostando nos pontinhos de página

## Decisões pendentes, que são suas

### A linguagem visual dos dois mascotes

Medido: a arte do Hermes **não** é pixel art ampliada, é ilustração nativa em alta
resolução reduzida com filtro de área. O Clawd é pixel art de verdade. As duas
telas vão ter texturas diferentes — bordas suaves de um lado, pixels duros do
outro.

Isso pode passar como identidade própria de cada agente ou parecer incoerente. Só
dá para decidir com a tela acesa. As saídas são redesenhar o Hermes como pixel art
ou aceitar a divergência.

### A pose "trabalhando" do Clawd

É a mais fraca das quatro, e é a que você vai olhar mais que todas as outras
somadas. Falta a inclinação para frente. É um arquivo e um comando para regerar:

```bash
cd firmware && node tools/make_clawd.js && node tools/png2rgb565.js \
  assets_src/clawd/clawd-*.png --ns clawd --fator 1 --saida helpbuddy/assets_clawd.h
```

### Dois requisitos da spec que não foram construídos

O plano os perdeu, e eu preferi te contar a construí-los sem você ver:

- o pulso do `TERMINOU` deveria **desacelerar** ao longo dos 90 segundos; hoje tem
  período fixo de 900 ms
- o `DESCONECTADO` deveria **dessaturar a tela inteira**; hoje só a palavra do
  estado fica cinza

### "SEM CONEXAO" significa duas coisas

Hoje o mesmo rótulo cobre "o daemon calou" e "o Claude foi fechado", que a spec
trata como distintos. O campo `conectado` existe e é calculado corretamente, mas
só aparece na tela de diagnóstico. Uma saída seria "SEM DADOS" no agente mais uma
faixa global de conexão.

## Contrato para quem escrever o daemon

- **`t` deve ser epoch inteiro em segundos, nunca `0` nem ausente.** O firmware
  usa `0` como sentinela de "ainda não recebi nada" e mostraria um `SEM CONEXAO`
  permanente e convincente enquanto as mensagens chegam perfeitamente.
- **`usage.collected_at`** é o epoch em que o valor de uso foi *coletado*, não o
  da mensagem. Sem ele a barra de 5 h nunca esmaece e mostra dado velho como se
  fosse atual.
- **`since`** é o epoch do último evento relevante do agente — não necessariamente
  o instante em que ele entrou no estado atual (`LIVRE` por decaimento mantém o
  `since` do `TERMINOU` que o originou, de propósito: "livre há 5 min" é a leitura
  útil).
- **Frames de ping precisam ser respondidos**, senão o cliente derruba a conexão a
  cada ~26 s. O `ws` do Node faz isso por padrão.
- O firmware pede `{"cmd":"full"}` ao conectar; responda com o objeto completo.

## Spikes ainda abertos

- **Spike 2 — brilho por PWM.** O pino `LED` da tela segue no `3V3` fixo. O teste
  seguro está descrito no histórico: `LED` → resistor de 220 Ω → `3V3`. Se o
  brilho não cair, o pino é entrada de controle e aceita PWM no `D26`. Sem isso o
  buddy fica com brilho fixo, e o "toque acorda o backlight" não faz nada.
- **Spike 3 — barra de 5 h.** O `statusLine` de teste ainda está instalado no seu
  `~/.claude/settings.json`; o backup original está em `bench/settings.json.bak`.
  Abra uma sessão nova do Claude Code e veja a linha `[spike]` na barra de status.

## Defeitos conhecidos, avaliados e deixados

Quinze itens menores foram triados na revisão final como "deixar". Os que mais
merecem seu conhecimento:

- o limiar duro de alfa ≥ 128 deixa o contorno do Hermes mais duro que a arte
  original — consequência inevitável da máscara de 1 bit
- `IDLE` e `DESCONECTADO` compartilham a mesma pose do Clawd (só existem quatro);
  distinguem-se pela palavra e pela cor
- o wipe de transição para a tela dupla usa o coral do Claude
- `net::Cliente::conectado()` não é chamado por ninguém: a conexão é inferida pelo
  timeout de 30 s, então a queda de WiFi fica invisível por até 30 segundos
