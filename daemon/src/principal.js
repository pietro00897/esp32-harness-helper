'use strict';
const os = require('node:os');
const path = require('node:path');

const env = require('./env.js');
// Carregado antes de tudo: e daqui que ANTHROPIC_API_KEY pode vir, se a
// variavel de ambiente de verdade nao a tiver definido. daemon/.env e
// gitignorado -- o padrao e o mesmo do firmware/helpbuddy/secrets.h.
env.carregar(path.join(__dirname, '..', '.env'));

const { agregar } = require('./estado.js');
const { Claude } = require('./claude.js');
const hermes = require('./hermes.js');
const antigravity = require('./antigravity.js');
const { lerToken, coletar, coletarComApiKey, TokenExpirado } = require('./uso.js');
const { montar } = require('./protocolo.js');
const servidorMod = require('./servidor.js');
const pausa = require('./pausa.js');
const janela4h = require('./janela4h.js');

const PORTA = 8787;
const HEARTBEAT_MS = 10 * 1000;        // o firmware desiste aos 30 s
const COLETA_USO_MS = 5 * 60 * 1000;   // gasta cota para medir cota: 288/dia
const POLL_HERMES_MS = 2 * 1000;

const CAMINHO_TOKEN = path.join(os.homedir(), '.claude', '.credentials.json');
const CAMINHO_HERMES = process.env.HB_HERMES_DB ||
  path.join(os.homedir(), 'AppData', 'Local', 'hermes', 'state.db');
const CAMINHO_ANTIGRAVITY = process.env.HB_ANTIGRAVITY_DB ||
  path.join(os.homedir(), '.gemini', 'antigravity', 'conversation_summaries.db');

// Botao de pausa da coleta de uso: ela gasta cota real (1 token a cada 5 min)
// para medir a cota, e nem todo mundo quer pagar esse preco pela barra de 5h.
// Fonte de verdade unica: o arquivo que pausa.js controla, conferido a cada
// tentativa de coleta (nao so no boot) -- por isso `npm run pausar-uso` e
// `npm run retomar-uso` funcionam com o daemon ja rodando, sem reiniciar nada.
// HB_SEM_USO=1 so pre-cria o arquivo no boot, para quem quer subir ja pausado
// sem rodar o comando primeiro; depois disso e o arquivo que manda, entao
// `retomar-uso` sempre destrava, mesmo num daemon que subiu com a variavel.
if (process.env.HB_SEM_USO === '1') pausa.pausar();
const pausado = () => pausa.estaPausado();

const agora = () => Math.floor(Date.now() / 1000);

const claude = new Claude();
let sessoesHermes = [];
let sessoesAntigravity = [];
let uso = null;
let tokenMorto = false;

// O registro de agentes. A ORDEM daqui e a ordem das telas no ESP32 (deslizar
// para o lado anda nesta lista), e `id` e o que o firmware usa para escolher
// tema e mascote -- mudar um id troca a identidade visual do agente.
//
// Acrescentar uma harness nova e acrescentar uma linha aqui mais um modulo que
// devolva sessoes no mesmo formato (ver hermes.js/antigravity.js): nada no
// protocolo nem no firmware precisa saber o nome dela.
const AGENTES = [
  { id: 'claude', nome: 'CLAUDE', sessoes: (t) => claude.sessoes(t), uso: () => uso },
  { id: 'hermes', nome: 'HERMES', sessoes: () => sessoesHermes },
  { id: 'antigravity', nome: 'ANTIGRAVITY', sessoes: () => sessoesAntigravity },
];

// Instante em que cada agente ficou sem sessao nenhuma, por id. Guardado aqui
// porque `agregar` e pura: sem esta memoria o `since` do estado vazio andaria a
// cada chamada, o deduplicador nunca economizaria envio, e o cronometro da tela
// ficaria preso em "0s".
const vazioDesde = {};

function agregarAgente(id, sessoes, t) {
  if (!sessoes.length) {
    if (!vazioDesde[id]) vazioDesde[id] = t;
    return agregar(sessoes, t, vazioDesde[id]);
  }
  vazioDesde[id] = 0;
  return agregar(sessoes, t);
}

function estadoAtual() {
  const t = agora();
  return montar({
    agentes: AGENTES.map((a) => Object.assign(
      { id: a.id, nome: a.nome },
      agregarAgente(a.id, a.sessoes(t), t),
      // So quem tem fonte de uso carrega o campo. `uso` pode ser null (sem
      // credencial, ou coleta pausada); protocolo.js omite o campo nesse caso.
      a.uso ? { uso: a.uso() } : {},
    )),
    agora: t,
  });
}

const servidor = servidorMod.criar({
  aoEvento: (evento) => {
    claude.aplicar(evento, agora());
    publicar();
  },
  estadoAtual,
});

// Publica so quando o objeto muda de verdade, mais o heartbeat. Sem isto, cada
// PostToolUse de uma sessao parada geraria um envio identico ao anterior.
let ultimaChave = '';
let ultimoEnvio = 0;
function publicar(forcar = false) {
  const obj = estadoAtual();
  // Compara SO obj.agents, nao o objeto inteiro: `t` muda a cada segundo, e
  // incluindo-o a comparacao seria sempre falsa -- o deduplicador nao
  // economizaria envio nenhum. O `t` existe para o firmware saber a hora, nao
  // para dizer se o estado mudou.
  const chave = JSON.stringify(obj.agents);
  const t = Date.now();
  if (!forcar && chave === ultimaChave && t - ultimoEnvio < HEARTBEAT_MS) return;
  ultimaChave = chave;
  ultimoEnvio = t;
  servidor.difundir(obj);
}

// O prefixo de um token OAuth do Claude ("sk-ant-oat01-...") e diferente do
// de uma chave de API de verdade ("sk-ant-api03-..."). ANTHROPIC_API_KEY e o
// nome de variavel mais familiar, entao e comum colar ali um token OAuth por
// engano -- os dois "parecem" credencial da mesma forma. Detectar pelo
// formato evita que essa confusao vire um 401 silencioso: um token OAuth
// mandado como x-api-key nunca autentica.
const PREFIXO_TOKEN_OAUTH = 'sk-ant-oat01-';

// Tres fontes possiveis para a barra de uso, nesta ordem de preferencia:
//
//   1. ANTHROPIC_API_KEY contendo um token OAuth (prefixo sk-ant-oat01-).
//      Mede a janela de 5h de verdade, como o token lido do arquivo (fonte
//      3) -- so que colado a mao em vez de lido do Claude Code.
//   2. ANTHROPIC_API_KEY contendo uma chave de API de verdade. Mede um
//      bucket de tokens por minuto que se repoe sozinho, NAO a janela de 5h
//      da assinatura Pro/Max: sao dois sistemas de limite diferentes. Existe
//      para contas onde o Claude Code nao guarda um token OAuth utilizavel
//      em ~/.claude/.credentials.json (login gerenciado por SSO/organizacao,
//      por exemplo).
//   3. O token OAuth lido de ~/.claude/.credentials.json, se
//      ANTHROPIC_API_KEY nao estiver configurada.
//
// As tres usam a mesma classe de erro (TokenExpirado): credencial invalida
// ou expirada, seja ela qual for, para de tentar ate o proximo restart.
// Pedido do usuario: a janela de 5h deve sempre comecar as 4:00 da manha, e
// nenhuma chamada de uso deve rodar entre 00:30 e 4:00 -- senao a propria
// coleta automatica (a cada 5 min) dispararia a janela de madrugada. Ver
// janela4h.js para o motivo dos horarios. Isto e' independente do botao de
// pausa manual (pausa.js): os dois podem valer ao mesmo tempo.
let chaveUltimaAtivacao = null;

async function coletarUso() {
  if (pausado() || tokenMorto) return;
  if (janela4h.bloqueado(new Date())) return;
  try {
    let novo;
    const credencial = process.env.ANTHROPIC_API_KEY;
    if (credencial && credencial.startsWith(PREFIXO_TOKEN_OAUTH)) {
      novo = await coletar({ token: credencial, buscar: fetch, agora: agora() });
    } else if (credencial) {
      novo = await coletarComApiKey({ apiKey: credencial, buscar: fetch, agora: agora() });
    } else {
      const token = lerToken(CAMINHO_TOKEN);
      if (!token) return;
      novo = await coletar({ token, buscar: fetch, agora: agora() });
    }
    // Coleta falha (rede fora, 500) devolve null: mantemos o ultimo valor
    // conhecido e deixamos o firmware esmaece-lo pela idade. Apagar a barra a
    // cada soluco de rede seria pior que mostrar dado de 6 minutos atras.
    if (novo) { uso = novo; publicar(); }
  } catch (e) {
    if (e instanceof TokenExpirado) {
      // Nem a API key nem o token OAuth sao renovados por aqui. Paramos de
      // tentar ate o proximo restart, senao ficariamos batendo num 401 a
      // cada 5 min.
      tokenMorto = true;
      // Apaga o ultimo valor conhecido em vez de deixa-lo preso na tela pra
      // sempre: sem isto, um token que morre hoje deixava o firmware exibindo
      // (e so esmaecendo) o percentual de horas atras indefinidamente -- um
      // numero errado parado e' pior que "indisponivel". Ao contrario da
      // falha de rede (linha 138), aqui sabemos que a credencial nao vai se
      // recuperar sozinha ate o proximo restart, entao nao ha "6 minutos" a
      // esperar: e' definitivo.
      uso = null;
      publicar();
      console.error('[uso] credencial invalida ou expirada; renove-a e reinicie o daemon');
    }
  }
}

// Roda a cada 30s (bem mais frequente que o intervalo de 5 min da coleta
// normal) so pra pegar o instante em que o relogio cruza as 4:00 com
// precisao de segundos, e nao "em ate 5 minutos depois", que e' o atraso
// que o setInterval(coletarUso, COLETA_USO_MS) sozinho teria.
function verificarAtivacaoDiaria() {
  const d = new Date();
  if (janela4h.devePreAtivar(d, chaveUltimaAtivacao)) {
    chaveUltimaAtivacao = janela4h.chaveDoDia(d);
    coletarUso();
  }
}

// Hermes e Antigravity expoem a mesma interface (abrir/sessoesDoBanco), entao
// a leitura e uma so. Banco ilegivel devolve lista vazia: o cartao daquele
// agente mostra "sem dados" e os outros ficam intocados. Uma fonte quebrada
// nunca pode derrubar as outras.
function lerFonteSqlite(mod, caminho) {
  const db = mod.abrir(caminho);
  if (!db) return [];
  try {
    return mod.sessoesDoBanco(db, agora());
  } catch (e) {
    return [];
  } finally {
    try { db.close(); } catch (e) {}
  }
}

function lerBancos() {
  sessoesHermes = lerFonteSqlite(hermes, CAMINHO_HERMES);
  sessoesAntigravity = lerFonteSqlite(antigravity, CAMINHO_ANTIGRAVITY);
  publicar();
}

servidor.escutar(PORTA);
console.error(`[daemon] ouvindo em http://127.0.0.1:${PORTA} (ws em /ws)`);
console.error(`[daemon] hermes: ${CAMINHO_HERMES}`);
console.error(`[daemon] antigravity: ${CAMINHO_ANTIGRAVITY}`);
if (pausado()) console.error('[uso] coleta pausada -- "npm run retomar-uso" para religar');

lerBancos();
coletarUso();
setInterval(lerBancos, POLL_HERMES_MS);
setInterval(coletarUso, COLETA_USO_MS);
setInterval(verificarAtivacaoDiaria, 30 * 1000);
// O heartbeat tambem re-publica quando so o tempo passou: o decaimento de
// TERMINOU para LIVRE nao gera evento nenhum, e sem isto a tela ficaria em
// TERMINOU ate o proximo hook.
setInterval(() => publicar(true), HEARTBEAT_MS);

// Rede de seguranca: o daemon roda por dias, e uma excecao solta em callback
// assincrono o mataria em silencio. So a mensagem, nunca o objeto de erro.
process.on('uncaughtException', (e) => {
  console.error('[daemon] excecao nao capturada:', e && e.message);
});
process.on('unhandledRejection', (e) => {
  console.error('[daemon] promessa rejeitada sem tratamento:', e && e.message);
});

for (const sinal of ['SIGINT', 'SIGTERM']) {
  process.on(sinal, () => { servidor.fechar(); process.exit(0); });
}
