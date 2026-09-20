#include "format.h"
#include "agent_state.h"
#include "botoes.h"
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

  // agent_state.h :: timeout do daemon derruba TODOS os agentes, quantos
  // forem - nao mais dois campos fixos.
  {
    hb::AppState s;
    s.n = 3;
    s.agentes[0].state = hb::State::WORKING; s.agentes[0].since = 1000;
    s.agentes[1].state = hb::State::IDLE;    s.agentes[1].since = 1000;
    s.agentes[2].state = hb::State::DONE;    s.agentes[2].since = 1000;

    hb::AppState ok = hb::aplicarTempo(s, 1029, 1000);
    HB_CHECK(ok.agentes[0].state == hb::State::WORKING, "29s de silencio ainda vale");

    hb::AppState morto = hb::aplicarTempo(s, 1030, 1000);
    for (uint8_t i = 0; i < 3; i++) {
      HB_CHECK(morto.agentes[i].state == hb::State::DISCONNECTED, "30s derruba o agente");
    }
    HB_CHECK(morto.conectado == false, "30s marca desconectado");
  }

  // O timeout nao toca em posicoes alem de `n`: lixo la nao pode virar tela.
  {
    hb::AppState s;
    s.n = 1;
    s.agentes[0].state = hb::State::WORKING; s.agentes[0].since = 1000;
    s.agentes[1].state = hb::State::WORKING; s.agentes[1].since = 1000;
    hb::AppState r = hb::aplicarTempo(s, 1030, 1000);
    HB_CHECK(r.agentes[0].state == hb::State::DISCONNECTED, "o agente valido cai");
    HB_CHECK(r.agentes[1].state == hb::State::WORKING, "fora de n fica intocado");
  }

  // Timeout tem precedencia sobre o decaimento, e "since" marca a transicao
  // para DISCONNECTED (nao o instante de um estado anterior, nem e resetado
  // a cada chamada subsequente enquanto ja desconectado).
  {
    hb::AppState s;
    s.n = 1;
    s.agentes[0].state = hb::State::DONE; s.agentes[0].since = 1000;
    hb::AppState r = hb::aplicarTempo(s, 1200, 1000);
    HB_CHECK(r.agentes[0].state == hb::State::DISCONNECTED, "timeout vence decaimento");
    HB_CHECK(r.agentes[0].since == 1200, "since marca a transicao para DISCONNECTED");

    hb::AppState r2 = hb::aplicarTempo(r, 1500, 1000);
    HB_CHECK(r2.agentes[0].state == hb::State::DISCONNECTED, "continua desconectado");
    HB_CHECK(r2.agentes[0].since == 1200, "since nao reseta a cada frame ja desconectado");
  }

  // agent_state.h :: quantas telas existem para N agentes
  {
    HB_CHECK(hb::totalDeTelas(0) == 1, "sem agente, uma tela de vazio");
    HB_CHECK(hb::totalDeTelas(1) == 1, "um agente nao ganha tela Todos");
    HB_CHECK(hb::totalDeTelas(2) == 3, "dois agentes: dois mais a Todos");
    HB_CHECK(hb::totalDeTelas(3) == 4, "tres agentes: tres mais a Todos");
    HB_CHECK(!hb::telaEhTodos(0, 3), "tela 0 e de agente");
    HB_CHECK(hb::telaEhTodos(3, 3),  "a ultima e a Todos");
    HB_CHECK(!hb::telaEhTodos(0, 1), "com um agente nao existe Todos");
  }

  // agent_state.h :: qualquer agente pode chamar, nao so o primeiro
  {
    hb::AppState s;
    s.n = 3;
    s.agentes[0].state = hb::State::WORKING;
    s.agentes[1].state = hb::State::IDLE;
    s.agentes[2].state = hb::State::NEEDS_YOU;
    hb::State antes[hb::kMaxAgentes] = {hb::State::WORKING, hb::State::IDLE,
                                        hb::State::IDLE, hb::State::DISCONNECTED};
    HB_CHECK(hb::agenteChamando(s, antes, hb::kMaxAgentes) == 2, "o terceiro chamou");

    // Permanecer em NEEDS_YOU nao chama de novo.
    hb::State antes2[hb::kMaxAgentes] = {hb::State::WORKING, hb::State::IDLE,
                                         hb::State::NEEDS_YOU, hb::State::DISCONNECTED};
    HB_CHECK(hb::agenteChamando(s, antes2, hb::kMaxAgentes) == -1, "permanecer nao rechama");
  }

  // protocol.h :: caminho completo, agora com `agents` como LISTA
  {
    const char* j = "{\"t\":1756400000,\"agents\":["
      "{\"id\":\"claude\",\"name\":\"CLAUDE\",\"state\":\"WORKING\","
        "\"since\":1756399880,\"tool\":\"Bash\",\"project\":\"Esp32\",\"sessions\":2,"
        "\"model\":\"Opus 5\",\"context_pct\":34,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1756412400,\"week_pct\":41}},"
      "{\"id\":\"hermes\",\"name\":\"HERMES\",\"state\":\"IDLE\",\"since\":1756398000,"
        "\"model\":\"Hermes 4 70B\",\"tokens\":4689993,\"sessions\":0},"
      "{\"id\":\"antigravity\",\"name\":\"ANTIGRAVITY\",\"state\":\"DONE\","
        "\"since\":1756399000,\"tool\":\"qa_specialist\",\"project\":\"TutorIA\"}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse valido");
    HB_CHECK(s.n == 3,                             "tres agentes na lista");
    HB_CHECK(s.agentes[0].id == "claude",          "id do primeiro");
    HB_CHECK(s.agentes[0].nome == "CLAUDE",        "nome do primeiro");
    HB_CHECK(s.agentes[0].state == hb::State::WORKING, "claude WORKING");
    HB_CHECK(s.agentes[0].tool == "Bash",          "claude tool");
    HB_CHECK(s.agentes[0].project == "Esp32",      "claude project");
    HB_CHECK(s.agentes[0].sessions == 2,           "claude sessions");
    HB_CHECK(s.agentes[0].contextPct == 34,        "claude contexto");
    HB_CHECK(s.agentes[0].usage.presente,          "claude usage presente");
    HB_CHECK(s.agentes[0].usage.sessionPct == 62,  "claude usage 62");
    HB_CHECK(s.agentes[0].usage.resetsAt == 1756412400, "claude resets_at");
    HB_CHECK(s.agentes[1].id == "hermes",          "id do segundo");
    HB_CHECK(s.agentes[1].tokens == 4689993,       "tokens do hermes");
    HB_CHECK(s.agentes[2].id == "antigravity",     "id do terceiro");
    HB_CHECK(s.agentes[2].tool == "qa_specialist", "sub-agente do antigravity");
    HB_CHECK(s.agentes[2].state == hb::State::DONE, "antigravity DONE");
    HB_CHECK(s.recebidoEm == 1756400000,           "timestamp da mensagem");
  }

  // A ORDEM da lista e a ordem das telas: ela nao pode ser reordenada no
  // parse, senao deslizar levaria para o agente errado.
  {
    const char* j = "{\"t\":1,\"agents\":["
      "{\"id\":\"hermes\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"claude\",\"state\":\"IDLE\",\"since\":1}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse de lista invertida");
    HB_CHECK(s.agentes[0].id == "hermes", "a ordem do daemon e respeitada");
    HB_CHECK(s.agentes[1].id == "claude", "a ordem do daemon e respeitada (2)");
  }

  // Lista vazia e valida: nenhum agente configurado no daemon.
  {
    const char* j = "{\"t\":100,\"agents\":[]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse de lista vazia");
    HB_CHECK(s.n == 0, "nenhum agente");
    HB_CHECK(s.conectado, "lista vazia ainda e uma mensagem valida do daemon");
  }

  // Mais agentes que cabem: o excedente e descartado, sem escrever fora do
  // array. O daemon ja corta em MAX_AGENTES, entao chegar aqui e bug dele.
  {
    const char* j = "{\"t\":1,\"agents\":["
      "{\"id\":\"a\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"b\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"c\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"d\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"e\",\"state\":\"IDLE\",\"since\":1},"
      "{\"id\":\"f\",\"state\":\"IDLE\",\"since\":1}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse com excesso de agentes");
    HB_CHECK(s.n == hb::kMaxAgentes, "corta no teto do firmware");
  }

  // O formato ANTIGO (objeto com chaves fixas) e recusado inteiro, em vez de
  // parseado pela metade e desenhado como estado inventado.
  {
    const char* j = "{\"t\":1,\"agents\":{\"claude\":{\"state\":\"WORKING\",\"since\":1}}}";
    hb::AppState s;
    s.n = 1;
    s.agentes[0].state = hb::State::DONE;
    HB_CHECK(hb::parsear(j, strlen(j), s) == false, "formato antigo recusado");
    HB_CHECK(s.agentes[0].state == hb::State::DONE, "estado anterior preservado");
  }

  // protocol.h :: usage.collected_at - epoch da COLETA do valor pelo daemon,
  // distinto do epoch desta mensagem (recebidoEm/"t"). Presente: usado tal
  // qual, mesmo bem diferente de "t" (caso realista: statusLine coletou o
  // valor minutos antes deste heartbeat).
  {
    const char* j = "{\"t\":1756400300,\"agents\":["
      "{\"id\":\"claude\",\"state\":\"WORKING\",\"since\":1,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1,\"collected_at\":1756400000}}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse com collected_at");
    HB_CHECK(s.agentes[0].usage.coletadoEm == 1756400000,
             "collected_at presente prevalece sobre o t da mensagem");
  }

  // Ausente: cai no epoch da mensagem (recebidoEm), sem quebrar nada
  // enquanto o daemon nao envia o campo.
  {
    const char* j = "{\"t\":1756400300,\"agents\":["
      "{\"id\":\"claude\",\"state\":\"WORKING\",\"since\":1,"
        "\"usage\":{\"session_pct\":62,\"resets_at\":1}}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse sem collected_at");
    HB_CHECK(s.agentes[0].usage.coletadoEm == 1756400300,
             "collected_at ausente cai no t da mensagem");
  }

  // Campos ausentes sao legitimos
  {
    const char* j = "{\"t\":100,\"agents\":["
      "{\"id\":\"claude\",\"state\":\"IDLE\",\"since\":50},"
      "{\"id\":\"hermes\",\"state\":\"IDLE\",\"since\":50}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s),   "parse minimo");
    HB_CHECK(s.agentes[0].tool.empty(),        "tool ausente vira vazio");
    HB_CHECK(s.agentes[0].contextPct == -1,    "contexto ausente vira -1");
    HB_CHECK(s.agentes[0].tokens == 0,         "tokens ausente vira 0");
    HB_CHECK(s.agentes[0].usage.presente == false, "usage ausente");
    HB_CHECK(s.agentes[1].usage.presente == false, "usage ausente no segundo");
    HB_CHECK(s.agentes[0].nome.empty(),        "nome ausente vira vazio");
  }

  // Estado desconhecido nao derruba o parse: vira DISCONNECTED
  {
    const char* j = "{\"t\":100,\"agents\":[{\"id\":\"claude\",\"state\":\"BANANA\",\"since\":1},"
                    "{\"id\":\"hermes\",\"state\":\"IDLE\",\"since\":1}]}";
    hb::AppState s;
    HB_CHECK(hb::parsear(j, strlen(j), s), "parse com estado invalido");
    HB_CHECK(s.agentes[0].state == hb::State::DISCONNECTED, "estado invalido vira DISCONNECTED");
  }

  // JSON invalido nao modifica o destino
  {
    hb::AppState s;
    s.n = 1;
    s.agentes[0].state = hb::State::WORKING;
    s.agentes[0].tool = "Edit";
    const char* lixo = "{isso nao e json";
    HB_CHECK(hb::parsear(lixo, strlen(lixo), s) == false, "json invalido recusado");
    HB_CHECK(s.agentes[0].state == hb::State::WORKING, "estado anterior preservado");
    HB_CHECK(s.agentes[0].tool == "Edit",              "tool anterior preservada");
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

  // agent_state.h :: navegacao circular sobre N telas. Com 3 agentes sao 4
  // telas (3 + Todos); com 2 agentes, 3.
  HB_CHECK(hb::proximaTela(0, hb::Gesto::SWIPE_ESQ, 4) == 1, "0 -> 1");
  HB_CHECK(hb::proximaTela(2, hb::Gesto::SWIPE_ESQ, 4) == 3, "2 -> 3 (a Todos)");
  HB_CHECK(hb::proximaTela(3, hb::Gesto::SWIPE_ESQ, 4) == 0, "da ultima volta pra primeira");
  HB_CHECK(hb::proximaTela(0, hb::Gesto::SWIPE_DIR, 4) == 3, "pra tras da primeira vai pra ultima");
  HB_CHECK(hb::proximaTela(0, hb::Gesto::TOQUE, 4)     == 0, "toque nao navega");
  HB_CHECK(hb::proximaTela(0, hb::Gesto::SWIPE_ESQ, 3) == 1, "com 2 agentes sao 3 telas");
  HB_CHECK(hb::proximaTela(2, hb::Gesto::SWIPE_ESQ, 3) == 0, "circular com 3 telas");
  // Tela unica: deslizar nao tem para onde ir, e o modulo por 0 mataria a
  // placa com uma divisao por zero se nTelas viesse zerado.
  HB_CHECK(hb::proximaTela(0, hb::Gesto::SWIPE_ESQ, 1) == 0, "tela unica nao navega");
  HB_CHECK(hb::proximaTela(0, hb::Gesto::SWIPE_ESQ, 0) == 0, "zero telas nao divide por zero");

  // agent_state.h :: auto-navegacao so na transicao PARA NEEDS_YOU
  HB_CHECK(hb::deveAutoNavegar(hb::State::WORKING,   hb::State::NEEDS_YOU), "entrou em needs you");
  HB_CHECK(hb::deveAutoNavegar(hb::State::IDLE,      hb::State::NEEDS_YOU), "de livre para needs you");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::NEEDS_YOU), "continuar em needs you nao renavega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::NEEDS_YOU, hb::State::WORKING),   "sair de needs you nao navega");
  HB_CHECK(!hb::deveAutoNavegar(hb::State::WORKING,   hb::State::DONE),      "done nao auto-navega");

  // agent_state.h :: resolverTela - a auto-navegacao vence o gesto do mesmo
  // quadro. Um swipe que levaria para outra tela e descartado quando alguem
  // acabou de entrar em NEEDS_YOU: o destino e a tela DELE.
  HB_CHECK(hb::resolverTela(1, hb::Gesto::SWIPE_ESQ, 0, 4) == 0,
           "auto-navegacao do agente 0 vence swipe esq");
  HB_CHECK(hb::resolverTela(3, hb::Gesto::SWIPE_DIR, 2, 4) == 2,
           "quem chama e quem ganha a tela, nao o primeiro da lista");
  // Sem ninguem chamando (-1), resolverTela cai no gesto normalmente.
  HB_CHECK(hb::resolverTela(0, hb::Gesto::SWIPE_ESQ, -1, 4) == 1,
           "sem auto-navegacao, gesto decide");
  HB_CHECK(hb::resolverTela(0, hb::Gesto::NENHUM, -1, 4) == 0,
           "sem gesto e sem chamada, fica onde esta");

  // botoes.h :: o alvo do botao de recalibrar. Bordas conferidas nos quatro
  // lados: o lado esquerdo/superior e inclusivo e o direito/inferior e
  // exclusivo, senao dois alvos vizinhos disputariam a mesma linha de pixels.
  {
    const hb::Retangulo& b = hb::kBotaoRecalibrar;
    HB_CHECK(hb::dentroDoRetangulo(b, b.x + b.w / 2, b.y + b.h / 2), "centro do botao acerta");
    HB_CHECK(hb::dentroDoRetangulo(b, b.x, b.y), "canto superior esquerdo acerta");
    HB_CHECK(hb::dentroDoRetangulo(b, b.x + b.w - 1, b.y + b.h - 1), "ultimo pixel dentro acerta");
    HB_CHECK(!hb::dentroDoRetangulo(b, b.x - 1, b.y + 1), "um pixel a esquerda erra");
    HB_CHECK(!hb::dentroDoRetangulo(b, b.x + b.w, b.y + 1), "um pixel a direita erra");
    HB_CHECK(!hb::dentroDoRetangulo(b, b.x + 1, b.y - 1), "um pixel acima erra");
    HB_CHECK(!hb::dentroDoRetangulo(b, b.x + 1, b.y + b.h), "um pixel abaixo erra");
    // O toque no rodape ("toque longo para voltar", y=290) e no corpo do
    // diagnostico (SPI, y=172) nao pode cair no botao.
    HB_CHECK(!hb::dentroDoRetangulo(b, 10, 290), "dica do rodape fica fora do botao");
    HB_CHECK(!hb::dentroDoRetangulo(b, 10, 172), "linha do SPI fica fora do botao");
    // O botao cabe inteiro na tela de 240x320 (config.h).
    HB_CHECK(b.x >= 0 && b.y >= 0 && b.x + b.w <= 240 && b.y + b.h <= 320,
             "botao cabe na tela");
  }

  HB_REPORT();
}

void loop() {}
