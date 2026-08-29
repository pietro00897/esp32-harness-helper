#include "format.h"
#include "agent_state.h"
#include "protocol.h"
#include "gesture.h"
#include "theme.h"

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
  // 3000000000 h alem do limite de int32 (~2147483647): a truncagem antiga
  // para (int) faria isso dar overflow. 3000000000*3600 + 1800s => "3000000000h30".
  HB_CHECK(hb::contagemRegressiva(10800000001800LL) == "3000000000h30", "regressiva alem de int32");

  // format.h :: truncar
  HB_CHECK(hb::truncar("Esp32", 10)            == "Esp32",      "truncar curto");
  HB_CHECK(hb::truncar("AtendimentoGabriel", 8)== "Atendim~",   "truncar longo");
  HB_CHECK(hb::truncar("", 5)                  == "",           "truncar vazio");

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

  // Timeout tem precedencia sobre o decaimento, e "since" marca a transicao
  // para DISCONNECTED (nao o instante de um estado anterior, nem e resetado
  // a cada chamada subsequente enquanto ja desconectado).
  {
    hb::AppState s;
    s.claude.state = hb::State::DONE; s.claude.since = 1000;
    hb::AppState r = hb::aplicarTempo(s, 1200, 1000);
    HB_CHECK(r.claude.state == hb::State::DISCONNECTED, "timeout vence decaimento");
    HB_CHECK(r.claude.since == 1200, "since marca o instante da transicao para DISCONNECTED");

    hb::AppState r2 = hb::aplicarTempo(r, 1500, 1000);
    HB_CHECK(r2.claude.state == hb::State::DISCONNECTED, "continua desconectado");
    HB_CHECK(r2.claude.since == 1200, "since nao reseta a cada frame ja desconectado");
  }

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

  // protocol.h :: usage.collected_at - epoch da COLETA do valor pelo daemon,
  // distinto do epoch desta mensagem (recebidoEm/"t"). Presente: usado tal
  // qual, mesmo bem diferente de "t" (caso realista: statusLine coletou o
  // valor minutos antes deste heartbeat).
  {
    const char* j = "{\"t\":1756400300,\"agents\":{"
      "\"claude\":{\"state\":\"WORKING\",\"since\":1,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1,\"collected_at\":1756400000}},"
      "\"hermes\":{\"state\":\"IDLE\",\"since\":1}}}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse com collected_at");
    HB_CHECK(s.claude.usage.coletadoEm == 1756400000,
             "collected_at presente prevalece sobre o t da mensagem");
  }

  // Ausente: cai no epoch da mensagem (recebidoEm), sem quebrar nada
  // enquanto o daemon nao envia o campo.
  {
    const char* j = "{\"t\":1756400300,\"agents\":{"
      "\"claude\":{\"state\":\"WORKING\",\"since\":1,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1}},"
      "\"hermes\":{\"state\":\"IDLE\",\"since\":1}}}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse sem collected_at");
    HB_CHECK(s.claude.usage.coletadoEm == 1756400300,
             "collected_at ausente cai no t da mensagem");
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

  // diagonal com dx acima do limiar de swipe mas dy maior: dominancia decide, nao a distancia
  {
    hb::DetectorGesto d;
    d.alimentar(100,  40, 1800,   0);
    d.alimentar(170, 240, 1800, 120);
    HB_CHECK(d.alimentar(0, 0, 0, 160) == hb::Gesto::TOQUE, "diagonal com dy dominante vira toque");
  }

  // ruido abaixo do limiar e ignorado
  {
    hb::DetectorGesto d;
    HB_CHECK(d.alimentar(120, 200, 300, 0) == hb::Gesto::NENHUM, "z abaixo do limiar");
    HB_CHECK(d.alimentar(0, 0, 0, 50)      == hb::Gesto::NENHUM, "soltar sem toque");
  }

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

  // agent_state.h :: navegacao circular
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_ESQ) == hb::Tela::HERMES, "claude -> hermes");
  HB_CHECK(hb::proximaTela(hb::Tela::HERMES, hb::Gesto::SWIPE_ESQ) == hb::Tela::AMBOS,  "hermes -> ambos");
  HB_CHECK(hb::proximaTela(hb::Tela::AMBOS,  hb::Gesto::SWIPE_ESQ) == hb::Tela::CLAUDE, "ambos -> claude (circular)");
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_DIR) == hb::Tela::AMBOS,  "claude -> ambos (para tras)");
  HB_CHECK(hb::proximaTela(hb::Tela::CLAUDE, hb::Gesto::TOQUE)     == hb::Tela::CLAUDE, "toque nao navega");

  // agent_state.h :: auto-navegacao so na transicao PARA NEEDS_YOU
  HB_CHECK(hb::deveAutoNavegar(hb::State::WORKING,   hb::State::NEEDS_YOU), "entrou em needs you");
  HB_CHECK(hb::deveAutoNavegar(hb::State::IDLE,      hb::State::NEEDS_YOU), "de livre para needs you");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::NEEDS_YOU), "continuar em needs you nao renavega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::WORKING),   "sair de needs you nao navega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::WORKING,   hb::State::DONE),      "done nao auto-navega");

  // agent_state.h :: resolverTela - a auto-navegacao vence o gesto do mesmo
  // quadro. Um swipe que levaria para HERMES/AMBOS e descartado quando o
  // Claude acabou de entrar em NEEDS_YOU: o destino e sempre CLAUDE.
  HB_CHECK(hb::resolverTela(hb::Tela::HERMES, hb::Gesto::SWIPE_ESQ,
                            hb::State::WORKING, hb::State::NEEDS_YOU) == hb::Tela::CLAUDE,
           "auto-navegacao vence swipe esq no mesmo quadro");
  HB_CHECK(hb::resolverTela(hb::Tela::AMBOS, hb::Gesto::SWIPE_DIR,
                            hb::State::IDLE, hb::State::NEEDS_YOU) == hb::Tela::CLAUDE,
           "auto-navegacao vence swipe dir no mesmo quadro");
  // Sem transicao para NEEDS_YOU, resolverTela cai no gesto normalmente.
  HB_CHECK(hb::resolverTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_ESQ,
                            hb::State::WORKING, hb::State::WORKING) == hb::Tela::HERMES,
           "sem auto-navegacao, gesto decide");
  HB_CHECK(hb::resolverTela(hb::Tela::CLAUDE, hb::Gesto::SWIPE_ESQ,
                            hb::State::NEEDS_YOU, hb::State::NEEDS_YOU) == hb::Tela::HERMES,
           "permanecer em needs you nao rearma a precedencia");

  HB_REPORT();
}

void loop() {}
