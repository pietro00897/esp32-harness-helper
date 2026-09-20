'use strict';
const path = require('node:path');
const { DatabaseSync } = require('node:sqlite');

// O Antigravity (fork do VS Code, agente do Gemini) nao tem hooks como o
// Claude Code. O que ele tem e um SQLite em ~/.gemini/antigravity/ com um
// resumo por conversa, atualizado AO VIVO -- medido: dois segundos depois de
// mandar o agente trabalhar, `status` virou CASCADE_RUN_STATUS_RUNNING e
// `not_fully_idle` virou 1. E o mesmo padrao do hermes.js: polling de banco.
//
// Cada conversa do Antigravity e uma "sessao" nossa. Ele roda varias em
// paralelo (sub-agentes: qa_specialist, backend_specialist, flash_worker...),
// e a agregacao em estado.js escolhe a mais urgente, igual faz com o Claude.

// Mesma regra e mesmo motivo do JANELA_ATIVA do hermes.js: o banco guarda a
// conversa para sempre (194 delas nesta maquina), entao "existe uma linha" nao
// significa "esta viva". 48h cobre um fim de semana de app aberto sem uso.
const JANELA_ATIVA = 48 * 3600;

function abrir(caminho) {
  try {
    return new DatabaseSync(caminho, { readOnly: true });
  } catch (e) {
    return null;   // Antigravity nao instalado ou banco ilegivel: "sem dados"
  }
}

// Os timestamps vem como texto no formato do .NET, com 7 digitos de fracao:
// "2026-09-19 05:24:18.1915752+00:00". Date.parse nao promete nada com esse
// formato, entao normalizamos para ISO antes: espaco vira T e a fracao e
// cortada em 3 digitos (milissegundos). Devolve 0 -- e nao NaN -- quando nao
// da para ler, porque NaN contamina toda a aritmetica de tempo depois.
function epochDeTexto(v) {
  if (typeof v !== 'string' || !v) return 0;
  const iso = v.replace(' ', 'T').replace(/\.(\d{3})\d*/, '.$1');
  const ms = Date.parse(iso);
  if (!Number.isFinite(ms)) return 0;
  const seg = Math.floor(ms / 1000);
  // Conversa recem-criada nasce com o DateTime zero do .NET
  // ("0001-01-01 00:00:00+00:00"), que o Date.parse le SEM erro e devolve
  // como epoch negativo gigante. Observado no banco real: a conversa fica
  // assim por ate ~45s, ja com status RUNNING, ate gravar a hora de verdade.
  // Tratado como "sem hora" (0) em vez de aceito: um `since` no ano 1 viraria
  // um cronometro de meio milhao de horas na tela do ESP32.
  return seg > 0 ? seg : 0;
}

// workspace_uris e um JSON com URIs file://. Queremos so o nome da pasta, como
// o `project` do Claude e do Hermes.
//
// Excecao para os worktrees do proprio Antigravity: ele trabalha em
// ~/.gemini/antigravity/worktrees/<PROJETO>/<worktree>, e o ultimo segmento e
// generico ("new_worktree"). Medido no banco real: TODAS as conversas
// apareciam como "new_worktree", que nao identifica nada. Dentro de
// `worktrees/`, o nome util e o segmento seguinte.
function projetoDeUris(texto) {
  try {
    const lista = JSON.parse(texto);
    if (!Array.isArray(lista) || !lista.length) return '';
    const caminho = decodeURIComponent(String(lista[0]).replace(/^file:\/+/, ''));
    const partes = caminho.split(/[\\/]+/).filter(Boolean);
    const i = partes.lastIndexOf('worktrees');
    if (i >= 0 && partes[i + 1]) return partes[i + 1];
    return path.basename(caminho);
  } catch (e) {
    return '';
  }
}

// Observado em 20 min de uso real: so dois status existem na pratica,
// CASCADE_RUN_STATUS_RUNNING e CASCADE_RUN_STATUS_IDLE. Nenhum de "esperando
// o usuario" apareceu, e por isso NAO ha mapeamento para PRECISA_DE_VOCE
// aqui: inventar o nome de um estado que nunca vimos acenderia a borda ambar
// por engano.
//
// `not_fully_idle` vem primeiro de proposito. Medido: durante UMA tarefa, o
// `status` oscila RUNNING->IDLE->RUNNING varias vezes por minuto (a cada
// passo do agente), enquanto `not_fully_idle` fica em 1 do inicio ao fim e so
// zera quando a tarefa termina de verdade. Usar `status` sozinho faria o
// cartao piscar entre TRABALHANDO e TERMINOU a cada 10 segundos.
function estadoDaConversa(linha) {
  if (linha.not_fully_idle || linha.status === 'CASCADE_RUN_STATUS_RUNNING') {
    return 'TRABALHANDO';
  }
  // TERMINOU, e nao LIVRE: quem decide se ja e velho demais para ser noticia e
  // o decaimento em estado.js, comparando `desde` com DECAIMENTO_TERMINOU.
  // Uma conversa parada ha tres dias vira LIVRE por la sozinha.
  return 'TERMINOU';
}

function sessoesDoBanco(db, agora) {
  const linhas = db.prepare(
    `SELECT conversation_id, status, not_fully_idle, step_count,
            last_modified_time, workspace_uris, agent_name
       FROM conversation_summaries
      WHERE killed = 0`
  ).all();

  const candidatas = [];
  for (const l of linhas) {
    const estado = estadoDaConversa(l);
    const quando = epochDeTexto(l.last_modified_time);
    let desde = quando;
    if (!quando) {
      // Sem hora utilizavel (conversa recem-criada, ainda com o DateTime zero
      // do .NET -- ver epochDeTexto). So interessa se estiver trabalhando
      // AGORA: uma conversa parada e sem hora nao da para situar no tempo, e
      // chutar uma data seria inventar dado. A que esta rodando nos sabemos
      // que comecou agorinha, entao o relogio dela comeca agora.
      if (estado !== 'TRABALHANDO') continue;
      desde = agora;
    } else if (agora - quando > JANELA_ATIVA) {
      continue;
    }
    candidatas.push({
      id: l.conversation_id,
      estado,
      desde,
      ultimoEvento: desde,
      // O sub-agente ocupa o lugar da "ferramenta": e o que o Antigravity
      // mostra de mais parecido com "o que ele esta fazendo agora"
      // (code_reviewer_qa_specialist, technical_writer_specialist...).
      // "self" e o agente principal, e nao e nome de nada -- vira vazio.
      tool: (l.agent_name && l.agent_name !== 'self') ? l.agent_name : '',
      project: projetoDeUris(l.workspace_uris),
      // O resumo nao guarda o modelo por conversa, nem tokens, nem tamanho de
      // contexto. -1 e 0 sao os sentinelas de "sem dado" que o firmware ja
      // entende (esconde a linha em vez de desenhar zero).
      model: '',
      contextPct: -1,
      tokens: 0,
      message: '',
    });
  }

  // Uma conversa do Antigravity nao e uma "sessao aberta" como a do Claude
  // Code: e uma tarefa, e o banco guarda todas para sempre. Contar todas as da
  // janela de 48h daria "14 sessoes" no cartao com 13 delas sendo conversas de
  // ontem, ja encerradas -- um numero que parece atividade e nao e.
  //
  // O que interessa no cartao e quantos agentes estao trabalhando AGORA (o
  // Antigravity roda varios em paralelo). Entao: se ha alguma rodando, sao
  // essas as sessoes. Se nao ha nenhuma, devolvemos so a mais recente, para o
  // cartao dizer TERMINOU/LIVRE (com o decaimento de estado.js) em vez de
  // SEM CONEXAO -- que significaria "nao sei de nada", e nos sabemos.
  const rodando = candidatas.filter((c) => c.estado === 'TRABALHANDO');
  if (rodando.length) return rodando;
  let recente = null;
  for (const c of candidatas) if (!recente || c.desde > recente.desde) recente = c;
  return recente ? [recente] : [];
}

module.exports = {
  abrir, sessoesDoBanco, estadoDaConversa, epochDeTexto, projetoDeUris,
  JANELA_ATIVA,
};
