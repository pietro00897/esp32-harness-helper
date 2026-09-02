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
// 300 s, nao 60: qualquer ferramenta longa (um build, uma suite de testes) fica
// esse tempo todo sem emitir hook entre o PreToolUse e o PostToolUse, e com 60 s
// a tela mostrava SEM CONEXAO no meio do trabalho -- o caso comum, nao uma borda.
// A troca e deliberada: um Claude fechado no meio de uma ferramenta agora aparece
// como TRABALHANDO por ate 5 min. Ferramenta longa e frequente; app fechado no
// meio de tool e raro, e a frequencia decide. Alinhado com JANELA_ATIVA do
// hermes.js, que antes contradizia este valor.
const SEM_EVENTOS = 300;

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

// `desde` vem de fora: esta funcao e pura e nao tem memoria, e um `since` que
// anda a cada segundo quebra o deduplicador de envio (a chave muda sempre) e faz
// o firmware desenhar "0s" para sempre no cartao desconectado.
function vazio(desde) {
  return {
    estado: 'DESCONECTADO', desde, tool: '', project: '',
    model: '', contextPct: -1, tokens: 0, message: '', sessions: 0,
  };
}

function agregar(sessoes, agora, vazioDesde = agora) {
  if (!sessoes.length) return vazio(vazioDesde);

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
    // `|| 0`: sessoes do Claude nao tem esse campo (undefined); o firmware
    // trata 0 como "sem dado", igual ja fazia antes deste campo existir.
    tokens: melhor.tokens || 0,
    message: melhor.message,
    // Sessoes desconectadas nao contam: elas nao estao abertas, so nao foram
    // fechadas.
    sessions: vivas.filter((s) => s.estado !== 'DESCONECTADO').length,
  };
}

module.exports = { PRIORIDADE, DECAIMENTO_TERMINOU, SEM_EVENTOS, decair, agregar };
