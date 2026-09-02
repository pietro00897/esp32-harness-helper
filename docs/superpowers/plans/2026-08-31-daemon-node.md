# Daemon do Help Buddy — Plano de Implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Um processo Node de vida longa que observa Claude e Hermes, calcula o estado agregado e o publica por WebSocket para o ESP32, que já sabe consumi-lo.

**Architecture:** Quatro fontes independentes alimentam um estado central: hooks do Claude por HTTP em localhost, `state.db` do Hermes por polling de SQLite, cabeçalhos de rate limit de uma chamada à API para a janela de 5 h, e o relógio para decaimento e timeout. Um servidor WebSocket difunde o objeto completo a cada mudança e a cada 10 s. Toda a lógica é pura e testável sem rede, sem SQLite e sem hardware; só `principal.js` costura as pontas.

**Tech Stack:** Node.js 24 (já instalado), `node:test` embutido para os testes, `node:sqlite` embutido para o Hermes, `ws` como única dependência de runtime.

**Spec:** [`docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md`](../specs/2026-08-28-esp32-help-buddy-design.md)

## Global Constraints

- **Nunca ler, imprimir, logar ou gravar o token OAuth.** Ele é lido de
  `~/.claude/.credentials.json` em tempo de execução, usado no cabeçalho
  `Authorization` e descartado. Nenhuma mensagem de erro pode conter o conteúdo
  do arquivo. Isto vale para todo código deste plano.
- **O daemon nunca renova o token.** Um 401/403 significa expirado; a resposta
  é parar de publicar `usage` até o Claude Code re-semear o arquivo.
- **Runtime:** Node 24. Sem transpilação, sem TypeScript, CommonJS (`require`).
- **Dependências de runtime:** apenas `ws`. Testes usam só `node:test`.
- **Comentários e nomes em português**, sem acentos em identificadores,
  seguindo o que já existe em `firmware/`.
- **Porta do daemon:** `8787`. Caminho do WebSocket: `/ws`. HTTP dos hooks:
  `POST /event`. Os três já estão fixos no firmware (`firmware/helpbuddy/config.h`).
- **Protocolo:** o daemon envia o objeto **completo** a cada mudança e a cada
  **10 s** mesmo sem mudança. Sem deltas. O firmware declara `DESCONECTADO`
  após 30 s de silêncio.
- **`t` no topo da mensagem tem que ser epoch inteiro em segundos, nunca `0`
  nem ausente.** O firmware usa `0` como sentinela de "ainda não recebi nada" e
  mostraria um `SEM CONEXAO` permanente e convincente enquanto as mensagens
  chegam perfeitamente.
- **`usage.collected_at` é o instante da coleta, não o do envio.** Se fosse o
  `t`, o teste de envelhecimento do firmware (`agora > collected_at + 300`)
  nunca seria verdadeiro e a barra jamais esmaeceria.
- **Constantes de tempo:** `TERMINOU` decai para `LIVRE` após **90 s**; uma
  sessão sem evento por **60 s** vira `DESCONECTADO`; a coleta de uso roda a
  cada **5 min**; o heartbeat a cada **10 s**.

## Fora deste plano, de propósito

**O `context_pct` do Claude fica em `-1` (desconhecido) na v1**, e o firmware
esconde a linha — ele já trata `-1` assim, e a tela do Hermes continua
mostrando o contexto dele normalmente, que vem do `state.db`.

O motivo: o payload de hook **não carrega informação de contexto**. Ele traz
`session_id`, `cwd`, `permission_mode`, `effort`, `tool_name` e
`transcript_path`, e mais nada útil aqui. Quem tem o `context_window.used_percentage`
pronto é o `statusLine`, que não roda no app desktop.

Daria para calcular: o `transcript_path` do payload aponta para o `.jsonl` da
sessão, cuja última mensagem `assistant` traz `usage` com
`input_tokens + cache_creation_input_tokens + cache_read_input_tokens`. Falta o
denominador — a janela do modelo — que não está no arquivo e viraria uma tabela
codificada a mão, envelhecendo a cada modelo novo.

Preferi mostrar "não sei" a inventar um denominador. Fica registrado como
upgrade; se for feito, o lugar é um módulo novo `src/contexto.js` alimentando
`Claude.aplicar`, sem tocar em mais nada.

## Estrutura de arquivos

```
daemon/
  package.json          deps: ws. scripts: start, test
  README.md             como instalar os hooks e rodar
  instalar.js           escreve os hooks no ~/.claude/settings.json
  src/
    estado.js           decaimento, timeout e agregacao (puro, sem I/O)
    claude.js           evento de hook -> sessoes do Claude (puro)
    hermes.js           state.db -> sessoes do Hermes (I/O isolado)
    uso.js              token + API -> janela de 5h (fetch injetavel)
    protocolo.js        estado interno -> objeto do fio (puro)
    servidor.js         HTTP /event + WebSocket
    principal.js        orquestracao e timers
  test/
    estado.test.js
    claude.test.js
    hermes.test.js
    uso.test.js
    protocolo.test.js
```

Cada módulo de `src/` tem uma responsabilidade e um teste. `principal.js` é o
único que faz I/O de verdade sem teste unitário — é costura, e a Task 9 o
exercita ponta a ponta contra o hardware.

---

### Task 1: Esqueleto e máquina de estados

**Files:**
- Create: `daemon/package.json`
- Create: `daemon/src/estado.js`
- Test: `daemon/test/estado.test.js`

**Interfaces:**
- Consumes: nada
- Produces:
  - `PRIORIDADE: {PRECISA_DE_VOCE:4, TRABALHANDO:3, TERMINOU:2, LIVRE:1, DESCONECTADO:0}`
  - `DECAIMENTO_TERMINOU = 90`, `SEM_EVENTOS = 60`
  - `decair(sessao, agora) -> sessao`
  - `agregar(sessoes, agora) -> {estado, desde, tool, project, model, contextPct, message, sessions}`
  - Uma *sessão* é `{id, estado, desde, ultimoEvento, tool, project, model, contextPct, message}`.
    `desde` e `ultimoEvento` são epoch em segundos. `contextPct` é `-1` quando
    desconhecido (é o que o firmware espera para esconder a barra).

- [ ] **Step 1: Criar o package.json**

```json
{
  "name": "helpbuddy-daemon",
  "version": "1.0.0",
  "private": true,
  "description": "Observa Claude e Hermes e publica o estado para o ESP32",
  "main": "src/principal.js",
  "scripts": {
    "start": "node src/principal.js",
    "test": "node --test test/"
  },
  "dependencies": {
    "ws": "^8.18.0"
  }
}
```

- [ ] **Step 2: Escrever o teste que falha**

Criar `daemon/test/estado.test.js`:

```js
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { decair, agregar, DECAIMENTO_TERMINOU, SEM_EVENTOS } = require('../src/estado.js');

function sessao(over) {
  return Object.assign({
    id: 's1', estado: 'LIVRE', desde: 1000, ultimoEvento: 1000,
    tool: '', project: '', model: '', contextPct: -1, message: '',
  }, over);
}

test('TERMINOU decai para LIVRE depois de 90s', () => {
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + DECAIMENTO_TERMINOU - 1).estado, 'TERMINOU');
  assert.equal(decair(s, 1000 + DECAIMENTO_TERMINOU).estado, 'LIVRE');
});

test('o decaimento preserva o `desde` do TERMINOU que o originou', () => {
  // "livre ha 5 min" e a leitura util; reiniciar o cronometro perderia isso.
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1200).desde, 1000);
});

test('TRABALHANDO sem evento por 60s vira DESCONECTADO', () => {
  const s = sessao({ estado: 'TRABALHANDO', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + SEM_EVENTOS - 1).estado, 'TRABALHANDO');
  assert.equal(decair(s, 1000 + SEM_EVENTOS).estado, 'DESCONECTADO');
});

test('PRECISA_DE_VOCE sem evento por 60s vira DESCONECTADO', () => {
  const s = sessao({ estado: 'PRECISA_DE_VOCE', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 1000 + SEM_EVENTOS).estado, 'DESCONECTADO');
});

test('TERMINOU sem evento NAO vira DESCONECTADO: decai para LIVRE', () => {
  // Depois de um Stop nenhum hook dispara ate o usuario voltar. Se o timeout
  // valesse aqui, toda sessao terminada viraria DESCONECTADO aos 60s e o LIVRE
  // por decaimento seria inalcancavel.
  const s = sessao({ estado: 'TERMINOU', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 2000).estado, 'LIVRE');
});

test('LIVRE sem evento continua LIVRE', () => {
  // Sessao aberta e parada e o caso normal, nao um sintoma. Quem fecha sessao
  // e o SessionEnd.
  const s = sessao({ estado: 'LIVRE', desde: 1000, ultimoEvento: 1000 });
  assert.equal(decair(s, 99999).estado, 'LIVRE');
});

test('sem sessao nenhuma o agente e DESCONECTADO com zero sessoes', () => {
  const a = agregar([], 1000);
  assert.equal(a.estado, 'DESCONECTADO');
  assert.equal(a.sessions, 0);
});

test('a agregacao escolhe a sessao de maior prioridade', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Bash' }),
    sessao({ id: 'b', estado: 'PRECISA_DE_VOCE', ultimoEvento: 1000, message: 'permitir?' }),
    sessao({ id: 'c', estado: 'LIVRE', ultimoEvento: 1000 }),
  ], 1000);
  assert.equal(a.estado, 'PRECISA_DE_VOCE');
  assert.equal(a.message, 'permitir?');
  assert.equal(a.sessions, 3);
});

test('o detalhe exibido vem da sessao vencedora, nao de outra', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'LIVRE', ultimoEvento: 1000, tool: 'Read', project: 'outro' }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Bash', project: 'Esp32' }),
  ], 1000);
  assert.equal(a.tool, 'Bash');
  assert.equal(a.project, 'Esp32');
});

test('sessoes desconectadas nao entram na contagem', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 1000 }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 0 }),  // morta ha muito
  ], 1000);
  assert.equal(a.sessions, 1);
  assert.equal(a.estado, 'TRABALHANDO');
});

test('empate de prioridade escolhe a sessao com evento mais recente', () => {
  const a = agregar([
    sessao({ id: 'a', estado: 'TRABALHANDO', ultimoEvento: 990, tool: 'Velha' }),
    sessao({ id: 'b', estado: 'TRABALHANDO', ultimoEvento: 1000, tool: 'Nova' }),
  ], 1000);
  assert.equal(a.tool, 'Nova');
});
```

- [ ] **Step 3: Rodar o teste e confirmar que falha**

```bash
cd daemon && node --test test/estado.test.js
```

Esperado: FAIL, `Cannot find module '../src/estado.js'`.

- [ ] **Step 4: Escrever a implementação mínima**

Criar `daemon/src/estado.js`:

```js
'use strict';

// Prioridade da agregacao: um agente com N sessoes mostra a mais urgente.
// A ordem e a da spec: PRECISA_DE_VOCE > TRABALHANDO > TERMINOU > LIVRE >
// DESCONECTADO.
const PRIORIDADE = {
  PRECISA_DE_VOCE: 4,
  TRABALHANDO: 3,
  TERMINOU: 2,
  LIVRE: 1,
  DESCONECTADO: 0,
};

// TERMINOU decai para LIVRE: o instante em que o agente termina e o mais
// acionavel, mas depois de um minuto e meio sem ninguem olhar ele deixa de ser
// noticia.
const DECAIMENTO_TERMINOU = 90;
// Sem evento nenhum por este tempo, o estado passa a ser desconhecido. Mostrar
// "nao sei" e preferivel a mentir "trabalhando" quando o app fechou no meio de
// uma ferramenta.
const SEM_EVENTOS = 60;

// O timeout de silencio vale SO para os estados de trabalho. TERMINOU e LIVRE
// sao repouso: depois de um Stop nenhum hook dispara ate o usuario voltar, e
// aplicar o timeout ali faria toda sessao terminada virar DESCONECTADO aos 60 s,
// antes de poder decair para LIVRE aos 90 s -- o LIVRE por decaimento seria
// inalcancavel. DESCONECTADO significa "estado desconhecido", e uma sessao que
// disse Stop limpo nao e desconhecida. Quem fecha sessao e o SessionEnd.
const SUJEITOS_A_TIMEOUT = new Set(['TRABALHANDO', 'PRECISA_DE_VOCE']);

function decair(sessao, agora) {
  if (SUJEITOS_A_TIMEOUT.has(sessao.estado) &&
      agora - sessao.ultimoEvento >= SEM_EVENTOS) {
    return Object.assign({}, sessao, { estado: 'DESCONECTADO' });
  }
  if (sessao.estado === 'TERMINOU' && agora - sessao.desde >= DECAIMENTO_TERMINOU) {
    // `desde` NAO e reiniciado: "livre ha 5 min" e a leitura util, e ela vem
    // do instante em que ele terminou, nao do instante em que decaiu.
    return Object.assign({}, sessao, { estado: 'LIVRE' });
  }
  return sessao;
}

function vazio(agora) {
  return {
    estado: 'DESCONECTADO', desde: agora, tool: '', project: '',
    model: '', contextPct: -1, message: '', sessions: 0,
  };
}

function agregar(sessoes, agora) {
  if (!sessoes.length) return vazio(agora);

  const vivas = sessoes.map((s) => decair(s, agora));
  let melhor = null;
  for (const s of vivas) {
    if (melhor === null) { melhor = s; continue; }
    const dp = PRIORIDADE[s.estado] - PRIORIDADE[melhor.estado];
    // Empate de prioridade: a que teve evento mais recente. Duas sessoes
    // trabalhando ao mesmo tempo devem mostrar a que acabou de se mexer.
    if (dp > 0 || (dp === 0 && s.ultimoEvento > melhor.ultimoEvento)) melhor = s;
  }

  return {
    estado: melhor.estado,
    desde: melhor.desde,
    tool: melhor.tool,
    project: melhor.project,
    model: melhor.model,
    contextPct: melhor.contextPct,
    message: melhor.message,
    // Sessoes desconectadas nao contam: elas nao estao abertas, so nao foram
    // fechadas.
    sessions: vivas.filter((s) => s.estado !== 'DESCONECTADO').length,
  };
}

module.exports = { PRIORIDADE, DECAIMENTO_TERMINOU, SEM_EVENTOS, decair, agregar };
```

- [ ] **Step 5: Rodar o teste e confirmar que passa**

```bash
cd daemon && node --test test/estado.test.js
```

Esperado: PASS, 11 testes.

- [ ] **Step 6: Commit**

```bash
git add daemon/package.json daemon/src/estado.js daemon/test/estado.test.js
git commit -m "feat(daemon): maquina de estados com decaimento, timeout e agregacao"
```

---

### Task 2: Adaptador do Claude

**Files:**
- Create: `daemon/src/claude.js`
- Test: `daemon/test/claude.test.js`

**Interfaces:**
- Consumes: nada de Task 1 (é puro e independente)
- Produces:
  - `class Claude` com `aplicar(evento, agora)` e `sessoes()`
  - `sessoes()` devolve um array de sessões no formato que `agregar` de Task 1
    consome.
  - `evento` é o payload cru do hook: `{hook_event_name, session_id, cwd,
    tool_name?, message?, model?}`.

- [ ] **Step 1: Escrever o teste que falha**

Criar `daemon/test/claude.test.js`:

```js
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { Claude } = require('../src/claude.js');

function ev(nome, over) {
  return Object.assign({
    hook_event_name: nome, session_id: 's1',
    cwd: 'C:\\Users\\pedro\\Esp32',
  }, over);
}

test('SessionStart abre uma sessao LIVRE', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  const s = c.sessoes();
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'LIVRE');
  assert.equal(s[0].project, 'Esp32');
});

test('UserPromptSubmit poe a sessao em TRABALHANDO', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  c.aplicar(ev('UserPromptSubmit'), 1010);
  assert.equal(c.sessoes()[0].estado, 'TRABALHANDO');
  assert.equal(c.sessoes()[0].desde, 1010);
});

test('PreToolUse guarda a ferramenta', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  assert.equal(c.sessoes()[0].estado, 'TRABALHANDO');
  assert.equal(c.sessoes()[0].tool, 'Bash');
});

test('Notification poe em PRECISA_DE_VOCE e guarda a mensagem', () => {
  const c = new Claude();
  c.aplicar(ev('Notification', { message: 'Permitir rodar git push?' }), 1000);
  assert.equal(c.sessoes()[0].estado, 'PRECISA_DE_VOCE');
  assert.equal(c.sessoes()[0].message, 'Permitir rodar git push?');
});

test('Stop poe em TERMINOU e limpa a ferramenta', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  c.aplicar(ev('Stop'), 1010);
  assert.equal(c.sessoes()[0].estado, 'TERMINOU');
  assert.equal(c.sessoes()[0].tool, '');
});

test('Stop limpa a mensagem do PRECISA_DE_VOCE anterior', () => {
  // Senao a tela continua mostrando "Permitir rodar git push?" depois de o
  // usuario ja ter respondido.
  const c = new Claude();
  c.aplicar(ev('Notification', { message: 'permitir?' }), 1000);
  c.aplicar(ev('Stop'), 1010);
  assert.equal(c.sessoes()[0].message, '');
});

test('SessionEnd remove a sessao', () => {
  const c = new Claude();
  c.aplicar(ev('SessionStart'), 1000);
  c.aplicar(ev('SessionEnd'), 1010);
  assert.equal(c.sessoes().length, 0);
});

test('um evento de sessao desconhecida cria a sessao', () => {
  // O daemon pode subir depois do Claude. Ignorar o evento deixaria a tela
  // vazia ate o usuario reiniciar a sessao.
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Read' }), 1000);
  assert.equal(c.sessoes().length, 1);
});

test('sessoes diferentes sao independentes', () => {
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { session_id: 'a', tool_name: 'Bash' }), 1000);
  c.aplicar(ev('Stop', { session_id: 'b' }), 1000);
  const ids = c.sessoes().map((s) => s.id).sort();
  assert.deepEqual(ids, ['a', 'b']);
});

test('ultimoEvento avanca a cada evento, mesmo sem mudar de estado', () => {
  // E o que impede o timeout de 60s de disparar numa sessao viva que ficou
  // muito tempo na mesma ferramenta.
  const c = new Claude();
  c.aplicar(ev('PreToolUse', { tool_name: 'Bash' }), 1000);
  c.aplicar(ev('PostToolUse', { tool_name: 'Bash' }), 1050);
  assert.equal(c.sessoes()[0].ultimoEvento, 1050);
  assert.equal(c.sessoes()[0].desde, 1000, 'desde nao se move dentro do mesmo estado');
});

test('evento sem hook_event_name e ignorado sem quebrar', () => {
  const c = new Claude();
  c.aplicar({ session_id: 's1' }, 1000);
  assert.equal(c.sessoes().length, 0);
});

test('modelo e contexto sao guardados quando vem', () => {
  const c = new Claude();
  c.aplicar(ev('UserPromptSubmit', { model: 'Opus 5' }), 1000);
  assert.equal(c.sessoes()[0].model, 'Opus 5');
});
```

- [ ] **Step 2: Rodar o teste e confirmar que falha**

```bash
cd daemon && node --test test/claude.test.js
```

Esperado: FAIL, `Cannot find module '../src/claude.js'`.

- [ ] **Step 3: Escrever a implementação**

Criar `daemon/src/claude.js`:

```js
'use strict';
const path = require('node:path');

// Que estado cada hook significa. A tabela e a da spec, secao "Modelo de
// estado". Hooks que nao aparecem aqui nao mudam o estado -- so empurram o
// `ultimoEvento`, o que ja basta para segurar o timeout.
const ESTADO_DO_HOOK = {
  SessionStart: 'LIVRE',
  UserPromptSubmit: 'TRABALHANDO',
  PreToolUse: 'TRABALHANDO',
  PostToolUse: 'TRABALHANDO',
  Notification: 'PRECISA_DE_VOCE',
  Stop: 'TERMINOU',
};

function nova(id, agora) {
  return {
    id, estado: 'LIVRE', desde: agora, ultimoEvento: agora,
    tool: '', project: '', model: '', contextPct: -1, message: '',
  };
}

class Claude {
  constructor() {
    this._sessoes = new Map();
  }

  aplicar(evento, agora) {
    const nome = evento && evento.hook_event_name;
    if (!nome) return;
    const id = evento.session_id || 'desconhecida';

    if (nome === 'SessionEnd') {
      this._sessoes.delete(id);
      return;
    }

    // Cria a sessao se ela ainda nao existe: o daemon pode ter subido depois
    // do Claude, e ignorar o evento deixaria a tela vazia ate o usuario
    // reiniciar a sessao.
    let s = this._sessoes.get(id);
    if (!s) { s = nova(id, agora); this._sessoes.set(id, s); }

    s.ultimoEvento = agora;
    if (evento.cwd) s.project = path.basename(evento.cwd);
    if (evento.model) s.model = evento.model;
    if (typeof evento.context_pct === 'number') s.contextPct = evento.context_pct;

    const novoEstado = ESTADO_DO_HOOK[nome];
    if (!novoEstado) return;

    // `desde` so anda quando o ESTADO muda. Ficar meia hora na mesma
    // ferramenta tem que mostrar "30m", nao "0s" reiniciando a cada PostToolUse.
    if (novoEstado !== s.estado) {
      s.estado = novoEstado;
      s.desde = agora;
    }

    if (nome === 'PreToolUse' || nome === 'PostToolUse') s.tool = evento.tool_name || '';
    if (nome === 'Notification') s.message = evento.message || '';
    if (nome === 'Stop') {
      s.tool = '';
      // A mensagem do pedido de permissao morre junto com o pedido: senao a
      // tela segue mostrando "Permitir rodar git push?" depois de respondido.
      s.message = '';
    }
  }

  sessoes() {
    return [...this._sessoes.values()];
  }
}

module.exports = { Claude, ESTADO_DO_HOOK };
```

- [ ] **Step 4: Rodar o teste e confirmar que passa**

```bash
cd daemon && node --test test/claude.test.js
```

Esperado: PASS, 12 testes.

- [ ] **Step 5: Commit**

```bash
git add daemon/src/claude.js daemon/test/claude.test.js
git commit -m "feat(daemon): traduz eventos de hook do Claude para sessoes"
```

---

### Task 3: Coletor da janela de 5 h

**Files:**
- Create: `daemon/src/uso.js`
- Test: `daemon/test/uso.test.js`

**Interfaces:**
- Consumes: nada
- Produces:
  - `lerToken(caminho) -> string | null`
  - `async coletar({token, buscar, agora}) -> {session_pct, resets_at, week_pct, collected_at} | null`
  - `TokenExpirado` (classe de erro)
  - `buscar` é injetado e tem a assinatura de `fetch`. Em produção,
    `principal.js` passa o `fetch` global.

**ATENÇÃO — restrição global:** nenhuma linha deste módulo pode logar, lançar
ou devolver o token. As mensagens de erro citam o *caminho* do arquivo, nunca
o conteúdo.

- [ ] **Step 1: Escrever o teste que falha**

Criar `daemon/test/uso.test.js`:

```js
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { lerToken, coletar, TokenExpirado } = require('../src/uso.js');

function respostaCom(cabecalhos, status = 200) {
  return async () => ({ ok: status < 400, status, headers: new Map(Object.entries(cabecalhos)) });
}

test('lerToken tira o accessToken do formato direto', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, JSON.stringify({ accessToken: 'abc123' }));
  assert.equal(lerToken(f), 'abc123');
});

test('lerToken tira o accessToken do formato aninhado', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, JSON.stringify({ claudeAiOauth: { accessToken: 'xyz789' } }));
  assert.equal(lerToken(f), 'xyz789');
});

test('lerToken devolve null se o arquivo nao existe', () => {
  assert.equal(lerToken(path.join(os.tmpdir(), 'nao-existe-mesmo.json')), null);
});

test('lerToken devolve null em JSON invalido, sem lancar', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-'));
  const f = path.join(d, 'c.json');
  fs.writeFileSync(f, '{{{ nao e json');
  assert.equal(lerToken(f), null);
});

test('coletar le os cabecalhos de 5h e 7d', async () => {
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: respostaCom({
      'anthropic-ratelimit-unified-5h-utilization': '0.235',
      'anthropic-ratelimit-unified-5h-reset': '12400',
      'anthropic-ratelimit-unified-7d-utilization': '0.412',
    }),
  });
  assert.equal(r.session_pct, 24, 'fracao 0..1 vira percentual arredondado');
  assert.equal(r.resets_at, 12400);
  assert.equal(r.week_pct, 41);
  assert.equal(r.collected_at, 5000, 'a hora da coleta, nao a do envio');
});

test('coletar devolve null quando os cabecalhos nao vem', async () => {
  // Conta que nao e Pro/Max: nao ha barra a mostrar, e inventar seria mentir.
  const r = await coletar({ token: 't', agora: 5000, buscar: respostaCom({}) });
  assert.equal(r, null);
});

test('coletar lanca TokenExpirado em 401', async () => {
  await assert.rejects(
    () => coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 401) }),
    TokenExpirado);
});

test('coletar lanca TokenExpirado em 403', async () => {
  await assert.rejects(
    () => coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 403) }),
    TokenExpirado);
});

test('coletar devolve null em erro de rede, sem lancar', async () => {
  const r = await coletar({
    token: 't', agora: 5000,
    buscar: async () => { throw new Error('ENOTFOUND'); },
  });
  assert.equal(r, null);
});

test('coletar devolve null em 500, sem lancar', async () => {
  const r = await coletar({ token: 't', agora: 5000, buscar: respostaCom({}, 500) });
  assert.equal(r, null);
});

test('o token nunca aparece na mensagem de erro do TokenExpirado', async () => {
  const segredo = 'sk-ant-oat01-SEGREDO-NAO-VAZAR';
  try {
    await coletar({ token: segredo, agora: 1, buscar: respostaCom({}, 401) });
    assert.fail('devia ter lancado');
  } catch (e) {
    assert.ok(!String(e.message).includes(segredo));
    assert.ok(!String(e.stack).includes(segredo));
  }
});

test('coletar manda o token no Authorization e um corpo minimo', async () => {
  let visto = null;
  await coletar({
    token: 'tok', agora: 1,
    buscar: async (url, opts) => { visto = { url, opts }; return respostaCom({})(); },
  });
  assert.equal(visto.url, 'https://api.anthropic.com/v1/messages');
  assert.equal(visto.opts.headers.Authorization, 'Bearer tok');
  const corpo = JSON.parse(visto.opts.body);
  assert.equal(corpo.max_tokens, 1, 'o menor request que ainda devolve os cabecalhos');
});
```

- [ ] **Step 2: Rodar o teste e confirmar que falha**

```bash
cd daemon && node --test test/uso.test.js
```

Esperado: FAIL, `Cannot find module '../src/uso.js'`.

- [ ] **Step 3: Escrever a implementação**

Criar `daemon/src/uso.js`:

```js
'use strict';
const fs = require('node:fs');

const URL_API = 'https://api.anthropic.com/v1/messages';

// O menor request que ainda faz a API devolver os cabecalhos de rate limit.
// Os cabecalhos so vem numa resposta de verdade -- nao ha endpoint de consulta.
const CORPO = {
  model: 'claude-haiku-4-5-20251001',
  max_tokens: 1,
  messages: [{ role: 'user', content: 'hi' }],
};

class TokenExpirado extends Error {
  constructor() {
    // A mensagem NAO cita o token. Ver a restricao global do plano.
    super('token OAuth expirado ou invalido (401/403)');
    this.name = 'TokenExpirado';
  }
}

// O Claude Code guarda as credenciais como JSON, ora com accessToken na raiz,
// ora aninhado em claudeAiOauth. Aceitamos os dois e nao reclamamos de mais
// nada: este arquivo e do Claude Code, nao nosso, e o formato pode mudar.
function lerToken(caminho) {
  let bruto;
  try {
    bruto = fs.readFileSync(caminho, 'utf8');
  } catch (e) {
    return null;   // NAO propaga: o caminho pode simplesmente nao existir
  }
  try {
    const j = JSON.parse(bruto);
    return j.accessToken || (j.claudeAiOauth && j.claudeAiOauth.accessToken) || null;
  } catch (e) {
    return null;
  }
}

const pct = (v) => {
  const n = parseFloat(v);
  return Number.isFinite(n) ? Math.round(n * 100) : 0;
};
const epoch = (v) => {
  const n = parseFloat(v);
  return Number.isFinite(n) ? Math.round(n) : 0;
};

async function coletar({ token, buscar, agora }) {
  let resp;
  try {
    resp = await buscar(URL_API, {
      method: 'POST',
      headers: {
        'anthropic-version': '2023-06-01',
        'anthropic-beta': 'oauth-2025-04-20',
        'Content-Type': 'application/json',
        Authorization: `Bearer ${token}`,
      },
      body: JSON.stringify(CORPO),
    });
  } catch (e) {
    // Rede fora e situacao normal, nao excecao: o buddy so fica sem barra.
    return null;
  }

  if (resp.status === 401 || resp.status === 403) throw new TokenExpirado();
  if (resp.status >= 400) return null;

  const h = (n) => resp.headers.get(n);
  const util5h = h('anthropic-ratelimit-unified-5h-utilization');
  // Ausente = conta que nao expoe janela de 5h (nao e Pro nem Max). Devolver
  // zero pintaria uma barra vazia convincente; null esconde a barra.
  if (!util5h) return null;

  return {
    session_pct: pct(util5h),
    resets_at: epoch(h('anthropic-ratelimit-unified-5h-reset')),
    week_pct: pct(h('anthropic-ratelimit-unified-7d-utilization')),
    // A hora da COLETA, nao a do envio: e o que faz o firmware conseguir
    // esmaecer a barra quando o dado envelhece.
    collected_at: agora,
  };
}

module.exports = { lerToken, coletar, TokenExpirado, URL_API };
```

- [ ] **Step 4: Rodar o teste e confirmar que passa**

```bash
cd daemon && node --test test/uso.test.js
```

Esperado: PASS, 12 testes.

- [ ] **Step 5: Commit**

```bash
git add daemon/src/uso.js daemon/test/uso.test.js
git commit -m "feat(daemon): coleta a janela de 5h pelos cabecalhos de rate limit"
```

---

### Task 4: Observador do Hermes

**Files:**
- Create: `daemon/src/hermes.js`
- Test: `daemon/test/hermes.test.js`

**Interfaces:**
- Consumes: nada
- Produces:
  - `sessoesDoBanco(db, agora) -> sessao[]` — recebe um `DatabaseSync` já
    aberto, para o teste poder montar um banco em memória.
  - `abrir(caminho) -> DatabaseSync | null` — abre em somente-leitura.
  - `JANELA_ATIVA = 300` (s) — `last_activity_at` mais velho que isso conta
    como sessão morta.

**Nota para quem implementa:** o esquema abaixo (`sessions`, `messages`) foi
levantado pelo spike 1 e está registrado na spec. Se a leitura do banco real
divergir, **pare e reporte** em vez de adaptar o código a um esquema
adivinhado — o observador é a fronteira que contém toda a incerteza sobre o
Hermes, e é ele que deve mudar, com medição.

- [ ] **Step 1: Escrever o teste que falha**

Criar `daemon/test/hermes.test.js`:

```js
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { DatabaseSync } = require('node:sqlite');
const { sessoesDoBanco, JANELA_ATIVA } = require('../src/hermes.js');

function banco() {
  const db = new DatabaseSync(':memory:');
  db.exec(`
    CREATE TABLE sessions (
      id TEXT PRIMARY KEY, model TEXT, cwd TEXT, title TEXT,
      ended_at INTEGER, last_activity_at INTEGER,
      context_tokens INTEGER, context_window INTEGER
    );
    CREATE TABLE messages (
      id INTEGER PRIMARY KEY, session_id TEXT, role TEXT,
      finish_reason TEXT, tool_name TEXT, created_at INTEGER
    );
  `);
  return db;
}

function sessao(db, over) {
  const s = Object.assign({
    id: 'h1', model: 'Hermes 4 70B', cwd: 'C:\\proj\\Esp32', title: 't',
    ended_at: null, last_activity_at: 1000,
    context_tokens: 1200, context_window: 10000,
  }, over);
  db.prepare(`INSERT INTO sessions VALUES (?,?,?,?,?,?,?,?)`).run(
    s.id, s.model, s.cwd, s.title, s.ended_at, s.last_activity_at,
    s.context_tokens, s.context_window);
  return s;
}

function msg(db, over) {
  const m = Object.assign({
    id: null, session_id: 'h1', role: 'assistant',
    finish_reason: 'stop', tool_name: null, created_at: 1000,
  }, over);
  db.prepare(`INSERT INTO messages (session_id, role, finish_reason, tool_name, created_at)
              VALUES (?,?,?,?,?)`)
    .run(m.session_id, m.role, m.finish_reason, m.tool_name, m.created_at);
}

test('sessao com finish_reason=stop e TERMINOU', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'stop' });
  const s = sessoesDoBanco(db, 1000);
  assert.equal(s.length, 1);
  assert.equal(s[0].estado, 'TERMINOU');
  assert.equal(s[0].model, 'Hermes 4 70B');
  assert.equal(s[0].project, 'Esp32');
});

test('sessao com tool_name na ultima mensagem e TRABALHANDO', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'tool_calls', tool_name: 'shell', created_at: 1010 });
  const s = sessoesDoBanco(db, 1010);
  assert.equal(s[0].estado, 'TRABALHANDO');
  assert.equal(s[0].tool, 'shell');
});

test('a ultima mensagem manda, nao a primeira', () => {
  const db = banco();
  sessao(db);
  msg(db, { finish_reason: 'tool_calls', tool_name: 'shell', created_at: 1000 });
  msg(db, { finish_reason: 'stop', created_at: 1010 });
  assert.equal(sessoesDoBanco(db, 1010)[0].estado, 'TERMINOU');
});

test('mensagem do usuario sem resposta ainda e TRABALHANDO', () => {
  const db = banco();
  sessao(db);
  msg(db, { role: 'user', finish_reason: null, created_at: 1010 });
  assert.equal(sessoesDoBanco(db, 1010)[0].estado, 'TRABALHANDO');
});

test('sessao com ended_at nao entra', () => {
  const db = banco();
  sessao(db, { ended_at: 1005 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1010).length, 0);
});

test('sessao sem ended_at mas parada ha muito tempo nao entra', () => {
  // Ha sessoes antigas que morreram sem fechar: so `ended_at IS NULL` nao basta.
  const db = banco();
  sessao(db, { last_activity_at: 1000 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000 + JANELA_ATIVA + 1).length, 0);
});

test('o percentual de contexto sai dos contadores de token', () => {
  const db = banco();
  sessao(db, { context_tokens: 3400, context_window: 10000 });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000)[0].contextPct, 34);
});

test('contexto e -1 quando a janela e desconhecida', () => {
  // -1 e o que o firmware espera para esconder a barra; 0 pintaria "0%".
  const db = banco();
  sessao(db, { context_tokens: 3400, context_window: null });
  msg(db, {});
  assert.equal(sessoesDoBanco(db, 1000)[0].contextPct, -1);
});

test('sessao sem mensagem nenhuma e LIVRE', () => {
  const db = banco();
  sessao(db);
  assert.equal(sessoesDoBanco(db, 1000)[0].estado, 'LIVRE');
});

test('o Hermes nunca produz PRECISA_DE_VOCE', () => {
  // Ele nao expoe "esperando aprovacao"; a borda ambar nunca pulsa por ele.
  const db = banco();
  sessao(db, { id: 'a' }); msg(db, { session_id: 'a', finish_reason: 'stop' });
  sessao(db, { id: 'b' }); msg(db, { session_id: 'b', finish_reason: 'tool_calls', tool_name: 'x' });
  for (const s of sessoesDoBanco(db, 1000)) {
    assert.notEqual(s.estado, 'PRECISA_DE_VOCE');
  }
});
```

- [ ] **Step 2: Rodar o teste e confirmar que falha**

```bash
cd daemon && node --test test/hermes.test.js
```

Esperado: FAIL, `Cannot find module '../src/hermes.js'`.

- [ ] **Step 3: Escrever a implementação**

Criar `daemon/src/hermes.js`:

```js
'use strict';
const path = require('node:path');
const { DatabaseSync } = require('node:sqlite');

// `last_activity_at` mais velho que isto conta como sessao morta, mesmo com
// `ended_at IS NULL`: existem sessoes antigas que nunca foram fechadas, e so o
// primeiro criterio deixaria todas elas "abertas" para sempre.
const JANELA_ATIVA = 300;

// Abre em somente-leitura: o banco e do Hermes, e o daemon nao tem nada que
// escrever nele nem que segurar lock nele.
function abrir(caminho) {
  try {
    return new DatabaseSync(caminho, { readOnly: true });
  } catch (e) {
    return null;   // Hermes nao instalado ou banco ilegivel: cartao "sem dados"
  }
}

// O Hermes tem 4 estados, nao 5: nao existe sinal de "esperando aprovacao" no
// que ele expoe, entao PRECISA_DE_VOCE nunca sai daqui.
function estadoDaMensagem(m) {
  if (!m) return 'LIVRE';
  if (m.role === 'user') return 'TRABALHANDO';       // pediu, ainda nao respondeu
  if (m.tool_name) return 'TRABALHANDO';             // no meio de uma ferramenta
  if (m.finish_reason === 'stop') return 'TERMINOU';
  return 'TRABALHANDO';
}

function sessoesDoBanco(db, agora) {
  const linhas = db.prepare(
    `SELECT id, model, cwd, last_activity_at, context_tokens, context_window
       FROM sessions
      WHERE ended_at IS NULL AND last_activity_at > ?`
  ).all(agora - JANELA_ATIVA);

  const ultima = db.prepare(
    `SELECT role, finish_reason, tool_name, created_at
       FROM messages WHERE session_id = ?
      ORDER BY created_at DESC, id DESC LIMIT 1`
  );

  return linhas.map((l) => {
    const m = ultima.get(l.id);
    const janela = Number(l.context_window);
    const usados = Number(l.context_tokens);
    return {
      id: l.id,
      estado: estadoDaMensagem(m),
      desde: Number(m ? m.created_at : l.last_activity_at),
      ultimoEvento: Number(l.last_activity_at),
      tool: (m && m.tool_name) || '',
      project: l.cwd ? path.basename(l.cwd) : '',
      model: l.model || '',
      // -1, nao 0: e o sentinela que o firmware usa para esconder a barra.
      contextPct: (janela > 0 && Number.isFinite(usados))
        ? Math.round((usados / janela) * 100) : -1,
      message: '',
    };
  });
}

module.exports = { abrir, sessoesDoBanco, estadoDaMensagem, JANELA_ATIVA };
```

- [ ] **Step 4: Rodar o teste e confirmar que passa**

```bash
cd daemon && node --test test/hermes.test.js
```

Esperado: PASS, 10 testes.

- [ ] **Step 5: Commit**

```bash
git add daemon/src/hermes.js daemon/test/hermes.test.js
git commit -m "feat(daemon): le o estado do Hermes do state.db"
```

---

### Task 5: Protocolo

**Files:**
- Create: `daemon/src/protocolo.js`
- Test: `daemon/test/protocolo.test.js`

**Interfaces:**
- Consumes: a forma devolvida por `agregar` da Task 1, e a de `coletar` da Task 3
- Produces: `montar({claude, hermes, uso, agora}) -> objeto` no formato do fio

- [ ] **Step 1: Escrever o teste que falha**

Criar `daemon/test/protocolo.test.js`:

```js
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { montar } = require('../src/protocolo.js');

const agente = (over) => Object.assign({
  estado: 'LIVRE', desde: 900, tool: '', project: '', model: '',
  contextPct: -1, message: '', sessions: 0,
}, over);

test('monta o objeto com t e os dois agentes', () => {
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 1000 });
  assert.equal(o.t, 1000);
  assert.ok(o.agents.claude);
  assert.ok(o.agents.hermes);
});

test('t nunca e zero', () => {
  // O firmware usa 0 como sentinela de "ainda nao recebi nada" e mostraria um
  // SEM CONEXAO permanente e convincente enquanto tudo funciona.
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 0 });
  assert.ok(o.t > 0);
});

test('traduz os nomes internos para os do fio', () => {
  const o = montar({
    claude: agente({ estado: 'PRECISA_DE_VOCE', contextPct: 34, message: 'oi' }),
    hermes: agente({ estado: 'TRABALHANDO' }), uso: null, agora: 1000,
  });
  assert.equal(o.agents.claude.state, 'NEEDS_YOU');
  assert.equal(o.agents.claude.context_pct, 34);
  assert.equal(o.agents.claude.message, 'oi');
  assert.equal(o.agents.hermes.state, 'WORKING');
});

test('traduz todos os cinco estados', () => {
  const pares = [
    ['TRABALHANDO', 'WORKING'], ['PRECISA_DE_VOCE', 'NEEDS_YOU'],
    ['TERMINOU', 'DONE'], ['LIVRE', 'IDLE'], ['DESCONECTADO', 'DISCONNECTED'],
  ];
  for (const [interno, fio] of pares) {
    const o = montar({ claude: agente({ estado: interno }), hermes: agente(), uso: null, agora: 1 });
    assert.equal(o.agents.claude.state, fio, interno);
  }
});

test('usage aparece so no Claude, e so quando ha dado', () => {
  const uso = { session_pct: 62, resets_at: 12000, week_pct: 41, collected_at: 900 };
  const o = montar({ claude: agente(), hermes: agente(), uso, agora: 1000 });
  assert.deepEqual(o.agents.claude.usage, uso);
  assert.equal(o.agents.hermes.usage, undefined, 'o Hermes nao tem janela de uso');
});

test('sem uso, o campo some em vez de vir zerado', () => {
  // Campo ausente e legitimo e o firmware desenha "uso indisponivel";
  // zeros pintariam uma barra vazia convincente.
  const o = montar({ claude: agente(), hermes: agente(), uso: null, agora: 1000 });
  assert.equal(o.agents.claude.usage, undefined);
});

test('collected_at e preservado e diferente de t', () => {
  const uso = { session_pct: 1, resets_at: 2, week_pct: 3, collected_at: 500 };
  const o = montar({ claude: agente(), hermes: agente(), uso, agora: 1000 });
  assert.equal(o.agents.claude.usage.collected_at, 500);
  assert.equal(o.t, 1000);
});

test('o objeto sobrevive a JSON.stringify/parse sem perder campo', () => {
  const o = montar({
    claude: agente({ estado: 'TRABALHANDO', tool: 'Bash', project: 'Esp32', sessions: 2 }),
    hermes: agente(), uso: null, agora: 1000,
  });
  const v = JSON.parse(JSON.stringify(o));
  assert.equal(v.agents.claude.tool, 'Bash');
  assert.equal(v.agents.claude.sessions, 2);
});
```

- [ ] **Step 2: Rodar o teste e confirmar que falha**

```bash
cd daemon && node --test test/protocolo.test.js
```

Esperado: FAIL, `Cannot find module '../src/protocolo.js'`.

- [ ] **Step 3: Escrever a implementação**

Criar `daemon/src/protocolo.js`:

```js
'use strict';

// Os nomes internos sao em portugues; os do fio sao os que o firmware ja
// parseia em firmware/libraries/helpbuddy_core/protocol.h. Este e o unico
// ponto de traducao.
const NO_FIO = {
  TRABALHANDO: 'WORKING',
  PRECISA_DE_VOCE: 'NEEDS_YOU',
  TERMINOU: 'DONE',
  LIVRE: 'IDLE',
  DESCONECTADO: 'DISCONNECTED',
};

function agenteNoFio(a) {
  return {
    state: NO_FIO[a.estado] || 'DISCONNECTED',
    since: a.desde,
    tool: a.tool,
    project: a.project,
    model: a.model,
    context_pct: a.contextPct,
    message: a.message,
    sessions: a.sessions,
  };
}

function montar({ claude, hermes, uso, agora }) {
  const o = {
    // Nunca zero: o firmware usa 0 como sentinela de "ainda nao recebi nada".
    t: agora > 0 ? agora : 1,
    agents: {
      claude: agenteNoFio(claude),
      hermes: agenteNoFio(hermes),
    },
  };
  // So o Claude tem janela de uso, e so quando houve coleta. Campo ausente e
  // legitimo: o firmware desenha "uso indisponivel". Zeros pintariam uma barra
  // vazia que parece dado.
  if (uso) o.agents.claude.usage = uso;
  return o;
}

module.exports = { montar, NO_FIO };
```

- [ ] **Step 4: Rodar o teste e confirmar que passa**

```bash
cd daemon && node --test test/protocolo.test.js
```

Esperado: PASS, 8 testes.

- [ ] **Step 5: Commit**

```bash
git add daemon/src/protocolo.js daemon/test/protocolo.test.js
git commit -m "feat(daemon): monta o objeto do protocolo"
```

---

### Task 6: Servidor HTTP e WebSocket

**Files:**
- Create: `daemon/src/servidor.js`
- Modify: `daemon/package.json` (instalar `ws`)

**Interfaces:**
- Consumes: nada dos módulos anteriores (recebe callbacks)
- Produces:
  - `criar({aoEvento, estadoAtual}) -> {escutar(porta), difundir(obj), fechar(), clientes()}`
  - `aoEvento(objeto)` é chamado a cada `POST /event` com o JSON do hook.
  - `estadoAtual()` devolve o objeto do protocolo para mandar ao cliente que
    acaba de conectar.

**Sem teste unitário nesta task.** O servidor é I/O quase puro; testá-lo com
sockets falsos testaria o `ws`, não o nosso código. A Task 9 o exercita de
verdade contra o ESP32. O que *tem* lógica nossa — parse e agregação — já está
testado nas tasks anteriores.

- [ ] **Step 1: Instalar a dependência**

```bash
cd daemon && npm install
```

Esperado: `node_modules/` criado, `package-lock.json` gerado.

- [ ] **Step 2: Adicionar node_modules ao .gitignore**

Acrescentar ao `.gitignore` na raiz do repositório:

```
daemon/node_modules/
```

- [ ] **Step 3: Escrever o servidor**

Criar `daemon/src/servidor.js`:

```js
'use strict';
const http = require('node:http');
const { WebSocketServer } = require('ws');

// Limite do corpo de um POST /event. Um payload de hook e pequeno; qualquer
// coisa maior que isso e engano ou abuso, e ler sem limite deixaria o daemon
// a merce de um cliente que nunca fecha o stream.
const MAX_CORPO = 64 * 1024;

function criar({ aoEvento, estadoAtual }) {
  const servidor = http.createServer((req, res) => {
    if (req.method !== 'POST' || req.url !== '/event') {
      res.writeHead(404).end();
      return;
    }
    let corpo = '';
    let demais = false;
    req.on('data', (c) => {
      if (demais) return;
      corpo += c;
      if (corpo.length > MAX_CORPO) { demais = true; corpo = ''; }
    });
    req.on('end', () => {
      // Responde SEMPRE 200 e SEMPRE rapido. O adaptador roda dentro do fluxo
      // do usuario e bloqueia o Claude enquanto espera; um erro nosso nunca
      // pode virar um Claude travado.
      res.writeHead(200).end();
      if (demais) return;
      try {
        aoEvento(JSON.parse(corpo));
      } catch (e) {
        // JSON malformado: descarta e mantem o estado anterior.
      }
    });
  });

  const wss = new WebSocketServer({ server: servidor, path: '/ws' });
  wss.on('connection', (ws) => {
    // O ESP32 pede o objeto completo ao conectar; mandamos sem esperar o
    // pedido, porque ele reconecta sozinho depois de reset ou queda de WiFi e
    // ficar ate 10s com a tela velha e pior que um envio a mais.
    try { ws.send(JSON.stringify(estadoAtual())); } catch (e) {}
    ws.on('message', (dados) => {
      try {
        const m = JSON.parse(String(dados));
        if (m && m.cmd === 'full') ws.send(JSON.stringify(estadoAtual()));
      } catch (e) {}
    });
    ws.on('error', () => {});   // desconexao nao e excecao
  });

  return {
    escutar: (porta) => servidor.listen(porta),
    clientes: () => wss.clients.size,
    difundir: (obj) => {
      const texto = JSON.stringify(obj);
      for (const c of wss.clients) {
        if (c.readyState === 1) {
          try { c.send(texto); } catch (e) {}
        }
      }
    },
    fechar: () => { wss.close(); servidor.close(); },
  };
}

module.exports = { criar, MAX_CORPO };
```

- [ ] **Step 4: Verificar que o servidor sobe e responde**

```bash
cd daemon && node -e "
const s = require('./src/servidor.js').criar({
  aoEvento: (e) => console.log('evento:', e.hook_event_name),
  estadoAtual: () => ({ t: 1, agents: {} }),
});
s.escutar(8787);
setTimeout(() => { s.fechar(); }, 3000);
" &
sleep 1
curl -s -o /dev/null -w "POST /event -> %{http_code}\n" -X POST --data '{"hook_event_name":"Stop"}' http://127.0.0.1:8787/event
curl -s -o /dev/null -w "GET / -> %{http_code}\n" http://127.0.0.1:8787/
wait
```

Esperado: `evento: Stop`, `POST /event -> 200`, `GET / -> 404`.

- [ ] **Step 5: Commit**

```bash
git add daemon/src/servidor.js daemon/package.json daemon/package-lock.json .gitignore
git commit -m "feat(daemon): servidor HTTP dos hooks e WebSocket do ESP32"
```

---

### Task 7: Orquestração

**Files:**
- Create: `daemon/src/principal.js`

**Interfaces:**
- Consumes: `estado.agregar`, `Claude`, `hermes.abrir/sessoesDoBanco`,
  `uso.lerToken/coletar/TokenExpirado`, `protocolo.montar`, `servidor.criar`
- Produces: o executável do daemon

- [ ] **Step 1: Escrever o orquestrador**

Criar `daemon/src/principal.js`:

```js
'use strict';
const os = require('node:os');
const path = require('node:path');

const { agregar } = require('./estado.js');
const { Claude } = require('./claude.js');
const hermes = require('./hermes.js');
const { lerToken, coletar, TokenExpirado } = require('./uso.js');
const { montar } = require('./protocolo.js');
const servidorMod = require('./servidor.js');

const PORTA = 8787;
const HEARTBEAT_MS = 10 * 1000;        // o firmware desiste aos 30 s
const COLETA_USO_MS = 5 * 60 * 1000;   // gasta cota para medir cota: 288/dia
const POLL_HERMES_MS = 2 * 1000;

const CAMINHO_TOKEN = path.join(os.homedir(), '.claude', '.credentials.json');
const CAMINHO_HERMES = process.env.HB_HERMES_DB ||
  path.join(os.homedir(), 'AppData', 'Local', 'hermes', 'hermes-agent', 'state.db');

const agora = () => Math.floor(Date.now() / 1000);

const claude = new Claude();
let sessoesHermes = [];
let uso = null;
let tokenMorto = false;

function estadoAtual() {
  const t = agora();
  return montar({
    claude: agregar(claude.sessoes(), t),
    hermes: agregar(sessoesHermes, t),
    uso,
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

async function coletarUso() {
  if (tokenMorto) return;
  const token = lerToken(CAMINHO_TOKEN);
  if (!token) return;
  try {
    const novo = await coletar({ token, buscar: fetch, agora: agora() });
    // Coleta falha (rede fora, 500) devolve null: mantemos o ultimo valor
    // conhecido e deixamos o firmware esmaece-lo pela idade. Apagar a barra a
    // cada soluco de rede seria pior que mostrar dado de 6 minutos atras.
    if (novo) { uso = novo; publicar(); }
  } catch (e) {
    if (e instanceof TokenExpirado) {
      // O daemon nao renova: quem renova e o Claude Code. Paramos de tentar
      // ate o proximo restart, senao ficariamos batendo num 401 a cada 5 min.
      tokenMorto = true;
      console.error('[uso] token expirado; abra o Claude Code para renovar');
    }
  }
}

function lerHermes() {
  const db = hermes.abrir(CAMINHO_HERMES);
  if (!db) { sessoesHermes = []; return; }
  try {
    sessoesHermes = hermes.sessoesDoBanco(db, agora());
  } catch (e) {
    // Banco ilegivel: cartao do Hermes mostra "sem dados", tela do Claude
    // intocada. Uma fonte quebrada nao pode derrubar a outra.
    sessoesHermes = [];
  } finally {
    try { db.close(); } catch (e) {}
  }
  publicar();
}

servidor.escutar(PORTA);
console.error(`[daemon] ouvindo em http://127.0.0.1:${PORTA} (ws em /ws)`);
console.error(`[daemon] hermes: ${CAMINHO_HERMES}`);

lerHermes();
coletarUso();
setInterval(lerHermes, POLL_HERMES_MS);
setInterval(coletarUso, COLETA_USO_MS);
// O heartbeat tambem re-publica quando so o tempo passou: o decaimento de
// TERMINOU para LIVRE nao gera evento nenhum, e sem isto a tela ficaria em
// TERMINOU ate o proximo hook.
setInterval(() => publicar(true), HEARTBEAT_MS);

for (const sinal of ['SIGINT', 'SIGTERM']) {
  process.on(sinal, () => { servidor.fechar(); process.exit(0); });
}
```

- [ ] **Step 2: Rodar o daemon e confirmar que sobe**

```bash
cd daemon && node src/principal.js &
sleep 2
curl -s -o /dev/null -w "event -> %{http_code}\n" -X POST \
  --data '{"hook_event_name":"UserPromptSubmit","session_id":"t1","cwd":"C:\\x\\Esp32"}' \
  http://127.0.0.1:8787/event
sleep 1
kill %1
```

Esperado: as duas linhas `[daemon]`, `event -> 200`, sem stack trace.

- [ ] **Step 3: Verificar o objeto pelo WebSocket**

```bash
cd daemon && node src/principal.js &
sleep 2
node -e "
const WebSocket = require('ws');
const ws = new WebSocket('ws://127.0.0.1:8787/ws');
ws.on('open', () => {
  fetch('http://127.0.0.1:8787/event', { method: 'POST',
    body: JSON.stringify({ hook_event_name: 'PreToolUse', session_id: 't1',
                           cwd: 'C:\\\\x\\\\Esp32', tool_name: 'Bash' }) });
});
ws.on('message', (d) => { console.log(JSON.parse(d).agents.claude); ws.close(); process.exit(0); });
"
kill %1
```

Esperado: um objeto com `state: 'WORKING'`, `tool: 'Bash'`, `project: 'Esp32'`,
`sessions: 1`.

- [ ] **Step 4: Commit**

```bash
git add daemon/src/principal.js
git commit -m "feat(daemon): orquestracao, heartbeat e timers"
```

---

### Task 8: Instalador dos hooks

**Files:**
- Create: `daemon/instalar.js`
- Create: `daemon/README.md`

**Interfaces:**
- Consumes: nada
- Produces: um script que registra os sete hooks no `~/.claude/settings.json`

**Cuidado:** este script edita um arquivo de configuração do usuário. Ele
**tem que** fazer backup antes, preservar todas as outras chaves, e ser
idempotente.

- [ ] **Step 1: Escrever o instalador**

Criar `daemon/instalar.js`:

```js
'use strict';
// Registra os hooks do help buddy no ~/.claude/settings.json.
//
// Faz backup antes, preserva todas as outras chaves e e idempotente: rodar
// duas vezes nao duplica nada. `node instalar.js --remover` desfaz.
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

const ARQUIVO = path.join(os.homedir(), '.claude', 'settings.json');
// Como reconhecemos um hook nosso para nao duplicar e para saber remover. E o
// trecho do comando que so o nosso tem.
const MARCA = '8787/event';
const EVENTOS = ['SessionStart', 'UserPromptSubmit', 'PreToolUse',
                 'PostToolUse', 'Notification', 'Stop', 'SessionEnd'];

// curl.exe puro, sem runtime: iniciar o Node custa 205 ms e o hook bloqueia o
// Claude enquanto roda. --max-time 0.3 garante que um daemon morto atrase o
// usuario em no maximo 300 ms; -s e o || exit 0 garantem que ele nunca veja
// erro nenhum.
const COMANDO = 'curl -s --max-time 0.3 --data-binary @- ' +
                'http://127.0.0.1:8787/event || exit 0';

function ler() {
  try { return JSON.parse(fs.readFileSync(ARQUIVO, 'utf8')); }
  catch (e) { return {}; }
}

function nossoHook(h) {
  return h && Array.isArray(h.hooks) &&
         h.hooks.some((x) => x.command && x.command.includes(MARCA));
}

function main() {
  const remover = process.argv.includes('--remover');
  const j = ler();

  if (fs.existsSync(ARQUIVO)) {
    const bak = ARQUIVO + '.helpbuddy-bak';
    fs.copyFileSync(ARQUIVO, bak);
    console.log('backup em', bak);
  }

  j.hooks = j.hooks || {};
  for (const ev of EVENTOS) {
    const lista = (j.hooks[ev] || []).filter((h) => !nossoHook(h));
    if (!remover) {
      lista.push({ hooks: [{ type: 'command', command: COMANDO }] });
    }
    if (lista.length) j.hooks[ev] = lista; else delete j.hooks[ev];
  }
  if (!Object.keys(j.hooks).length) delete j.hooks;

  fs.mkdirSync(path.dirname(ARQUIVO), { recursive: true });
  fs.writeFileSync(ARQUIVO, JSON.stringify(j, null, 2));
  console.log(remover ? 'hooks removidos' : `hooks instalados (${EVENTOS.length})`);
}

main();
```

- [ ] **Step 2: Testar a idempotência num settings de mentira**

```bash
cd daemon && node -e "
const fs=require('fs'),os=require('os'),path=require('path');
const real=path.join(os.homedir(),'.claude','settings.json');
const salvo=real+'.antes-do-teste';
if(fs.existsSync(real)) fs.copyFileSync(real,salvo);
console.log('settings real preservado em', salvo);
"
node instalar.js
node instalar.js
node -e "
const fs=require('fs'),os=require('os'),path=require('path');
const j=JSON.parse(fs.readFileSync(path.join(os.homedir(),'.claude','settings.json'),'utf8'));
for(const ev of Object.keys(j.hooks)) console.log(ev, j.hooks[ev].length);
"
```

Esperado: cada evento com **1**, não 2 — rodar duas vezes não duplica.

- [ ] **Step 3: Testar a remoção e restaurar**

```bash
cd daemon && node instalar.js --remover
node -e "
const fs=require('fs'),os=require('os'),path=require('path');
const real=path.join(os.homedir(),'.claude','settings.json');
const salvo=real+'.antes-do-teste';
const j=JSON.parse(fs.readFileSync(real,'utf8'));
console.log('hooks restantes:', j.hooks ? Object.keys(j.hooks).length : 0);
if(fs.existsSync(salvo)){ fs.copyFileSync(salvo,real); fs.unlinkSync(salvo);
  console.log('settings real restaurado'); }
"
```

Esperado: `hooks restantes: 0`, depois `settings real restaurado`.

- [ ] **Step 4: Escrever o README**

Criar `daemon/README.md`:

```markdown
# helpbuddy-daemon

Observa o Claude e o Hermes e publica o estado para o ESP32.

## Instalar

```bash
cd daemon
npm install
node instalar.js      # registra os hooks no ~/.claude/settings.json
```

`instalar.js` faz backup do `settings.json` antes de mexer, preserva todas as
outras chaves e é idempotente. Para desfazer: `node instalar.js --remover`.

## Rodar

```bash
npm start
```

Sobe em `http://127.0.0.1:8787` — `POST /event` para os hooks, `/ws` para o
ESP32.

## Testar

```bash
npm test
```

## O que ele lê

| Fonte | Como | Para quê |
|---|---|---|
| Hooks do Claude | `POST /event` em localhost | estado, ferramenta, projeto |
| `api.anthropic.com` | cabeçalhos de rate limit, a cada 5 min | barra de 5 h e de 7 dias |
| `state.db` do Hermes | polling de SQLite, a cada 2 s | estado do Hermes |

O token OAuth é lido de `~/.claude/.credentials.json` em tempo de execução,
usado no cabeçalho `Authorization` e descartado. Ele nunca é logado nem
gravado. O daemon **não renova** o token — quem renova é o Claude Code; num
401 ele para de publicar `usage` até você abrir o Claude Code de novo.

A chamada à API gasta um pouquinho da sua cota para medir a sua cota: um
request de 1 token a cada 5 minutos, 288 por dia. Não há como medir sem
gastar — os cabeçalhos só vêm numa resposta de verdade.

## Variáveis de ambiente

- `HB_HERMES_DB` — caminho do `state.db` do Hermes, se não estiver no padrão.
```

- [ ] **Step 5: Commit**

```bash
git add daemon/instalar.js daemon/README.md
git commit -m "feat(daemon): instalador dos hooks e README"
```

---

### Task 9: Ponta a ponta com o ESP32

**Files:**
- Modify: `firmware/helpbuddy/config.h` (`HB_WS_HOST`)
- Modify: `docs/ESTADO-E-PROXIMOS-PASSOS.md`

**Interfaces:**
- Consumes: tudo
- Produces: o sistema funcionando

- [ ] **Step 1: Rodar a suíte inteira**

```bash
cd daemon && npm test
```

Esperado: todos os testes das Tasks 1-5 passando, sem falha.

- [ ] **Step 2: Descobrir o IP do PC e corrigir o firmware**

```bash
ipconfig | grep -A4 "Wi-Fi\|Ethernet" | grep "IPv4"
```

Trocar `HB_WS_HOST` em `firmware/helpbuddy/config.h` pelo IPv4 encontrado.
O valor atual é `helpbuddy-pc.local`, que **não resolve**: nada no firmware
chama `MDNS.begin()`. Esta é a falha mais provável no primeiro uso.

- [ ] **Step 3: Preencher as credenciais de WiFi**

`firmware/helpbuddy/secrets.h` está no `.gitignore` e contém só exemplos.
Preencher com SSID e senha reais.

**A rede tem que ser 2.4 GHz.** O ESP32 não enxerga 5 GHz, e o sintoma de uma
rede 5 GHz é idêntico ao de senha errada: o IP fica em `0.0.0.0`.

- [ ] **Step 4: Gravar o firmware real**

```bash
cd firmware && bash build.sh helpbuddy COM13
```

Confirmar que `HB_MODO_DEMO` vale `0` — o firmware real, não o demo.

- [ ] **Step 5: Subir o daemon e observar**

```bash
cd daemon && npm start
```

Verificar, na tela:
- o IP do ESP32 aparece no diagnóstico (toque longo de 2 s)
- abrir o Claude e mandar um prompt → a tela vai para `TRABALHANDO`
- o Claude pedir permissão → `PRECISA DE VOCE` e a borda âmbar pulsa
- responder → `TERMINOU`, e após 90 s → `LIVRE`
- a barra de 5 h aparece dentro de 5 min

- [ ] **Step 6: Verificar a degradação**

```bash
# com o buddy ligado e conectado, matar o daemon:
# Ctrl+C na janela do npm start
```

Esperado: após 30 s a tela mostra `SEM CONEXAO` e o Clawd congela. Subir o
daemon de novo: o ESP32 reconecta sozinho, sem reset.

- [ ] **Step 7: Atualizar o documento de estado**

Reescrever `docs/ESTADO-E-PROXIMOS-PASSOS.md`: o daemon existe, o contrato foi
cumprido, e o que resta são o spike 2 (backlight por PWM) e a calibração do
toque.

- [ ] **Step 8: Commit**

```bash
git add firmware/helpbuddy/config.h docs/ESTADO-E-PROXIMOS-PASSOS.md
git commit -m "feat: daemon ponta a ponta com o ESP32"
```

---

## Verificação final

- [ ] `cd daemon && npm test` — tudo verde
- [ ] O token não aparece em nenhum `console.log`, mensagem de erro ou arquivo:
      `grep -rn "token" daemon/src/ | grep -i "log\|console"` não devolve nada
- [ ] `node instalar.js` duas vezes seguidas não duplica hook
- [ ] Matar o daemon com o buddy ligado degrada para `SEM CONEXAO` em 30 s
- [ ] Subir o daemon reconecta sem reset do ESP32
