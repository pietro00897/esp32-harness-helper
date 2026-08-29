#include "ui.h"

#include "config.h"
#include "format.h"
#include "theme.h"

namespace ui {

// Tela real de diagnostico: SSID, IP, estado de conexao do daemon, uptime do
// dispositivo e o clock SPI configurado no build. E a tela que o usuario olha
// quando nada mais funciona, entao ela nao depende de rede/daemon estarem
// vivos para desenhar algo util - so "IP" e "conectado" refletem isso.
//
// `ip` deve ser lido pelo chamador na hora de desenhar (net::Cliente::ip()
// reaproveita um buffer estatico reatribuido a cada chamada) e nunca guardado
// entre quadros; `ssid` nao tem essa restricao, e uma constante de compilacao.
//
// `completo` segue o mesmo padrao de desenharClaude/desenharHermes: o
// fillScreen e o rotulo fixo ("DIAGNOSTICO" / dica de toque longo) so sao
// repintados quando `completo` e true (primeira vez que a tela abre). Nos
// quadros seguintes so os campos abaixo sao redesenhados, com
// setTextPadding cobrindo a linha inteira para apagar texto antigo mais
// comprido sem precisar limpar a tela toda - sem isso a tela piscaria a
// 10 fps o tempo inteiro em que ficasse aberta.
void desenharDiagnostico(TFT_eSPI& tft, const char* ssid, const char* ip,
                         uint32_t uptimeSeg, bool conectado, bool completo) {
  tft.setTextDatum(TL_DATUM);

  if (completo) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("DIAGNOSTICO", 10, 10, 4);

    tft.setTextColor(hb::rgb565(0x88, 0x88, 0x88), TFT_BLACK);
    tft.drawString("toque longo para voltar", 10, 290, 2);
  }

  tft.setTextPadding(HB_LARGURA - 20);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String("SSID: ") + ssid, 10, 50, 2);
  tft.drawString(String("IP:   ") + ip, 10, 72, 2);
  tft.drawString(String("Servidor: ") + HB_WS_HOST + ":" + String(HB_WS_PORT), 10, 94, 2);

  tft.setTextColor(conectado ? TFT_GREEN : TFT_RED, TFT_BLACK);
  tft.drawString(conectado ? "daemon: conectado" : "daemon: SEM CONEXAO", 10, 122, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String("uptime: ") + hb::duracaoCurta(uptimeSeg).c_str(), 10, 150, 2);
  tft.drawString(String("SPI: ") + String(SPI_FREQUENCY / 1000000) + " MHz", 10, 172, 2);

  tft.setTextPadding(0);
}

}  // namespace ui
