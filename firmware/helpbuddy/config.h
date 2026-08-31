#pragma once
// Backlight: so mover para 26 depois que o spike 2 confirmar que o pino LED
// e entrada de controle. Ate la a tela fica no 3V3 e este valor e ignorado.
#define HB_PIN_BACKLIGHT   -1
#define HB_PIN_TOUCH_IRQ   32

#define HB_LARGURA 240
#define HB_ALTURA  320

// IPv4 do PC, medido com ipconfig. Era "helpbuddy-pc.local", que NAO resolve:
// nada no firmware chama MDNS.begin(), e nenhum daemon anuncia esse nome. Era
// a falha mais provavel no primeiro uso.
#define HB_WS_HOST "192.168.15.13"
#define HB_WS_PORT 8787
#define HB_WS_PATH "/ws"

#define HB_FPS_ANIMACAO 10

// 1 = cicla estados falsos sem WiFi nem daemon. Serve para julgar o visual
// e as animacoes sem depender de nada externo.
#define HB_MODO_DEMO 0
