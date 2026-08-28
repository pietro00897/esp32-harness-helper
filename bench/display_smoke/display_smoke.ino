// BANCADA / DESCARTAVEL - nao faz parte do firmware do produto.
// Teste de teto de clock SPI: xadrez de 1px (denuncia corrupcao) + medicao
// de fillScreen. A frequencia compilada aparece na propria tela.
// Config de pinos vem por -D na linha de compilacao (ver build.sh).

#include <TFT_eSPI.h>

TFT_eSPI tft = TFT_eSPI();

static float mediaFillScreen() {
  const int N = 20;
  uint32_t t0 = micros();
  for (int i = 0; i < N; i++) tft.fillScreen((i & 1) ? TFT_BLACK : TFT_NAVY);
  return ((micros() - t0) / 1000.0f) / N;
}

// Xadrez de 1px em area grande: qualquer bit perdido no barramento vira
// listra ou faixa de lixo, visivel a olho nu.
static void xadrez1px(int y0, int y1) {
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < tft.width(); x++)
      tft.drawPixel(x, y, ((x + y) & 1) ? TFT_WHITE : TFT_BLACK);
}

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("\n=== help buddy :: teto de clock ===");
  Serial.printf("SPI_FREQUENCY compilado: %ld Hz\n", (long)SPI_FREQUENCY);

  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);

  float ms = mediaFillScreen();
  Serial.printf("fillScreen: %.2f ms  (%.1f fps tela cheia)\n", ms, 1000.0f / ms);

  tft.fillScreen(TFT_BLACK);
  xadrez1px(60, 260);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString(String(SPI_FREQUENCY / 1000000) + " MHz", 10, 10, 6);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("fillScreen " + String(ms, 1) + " ms", 10, 275, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("faixa central lisa = ok", 10, 300, 2);
}

void loop() {
  // Redesenha o xadrez continuamente: corrupcao intermitente aparece
  // como cintilacao, que uma unica passada nao pegaria.
  xadrez1px(60, 260);
  delay(50);
}
