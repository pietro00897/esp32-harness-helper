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

// 1 = cicla estados falsos sem WiFi nem daemon. Serve para julgar o visual
// e as animacoes sem depender de nada externo.
#define HB_MODO_DEMO 1
