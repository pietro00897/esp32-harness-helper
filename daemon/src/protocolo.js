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

// `agents` e uma LISTA, nao um objeto com chaves fixas "claude"/"hermes".
// A ordem da lista e a ordem das telas no firmware, entao ela e significativa:
// quem monta a lista decide em que ordem os agentes aparecem ao deslizar.
//
// Teto igual ao kMaxAgentes do firmware (agent_state.h): ele le no maximo esta
// quantidade e descarta o resto em silencio. Cortar aqui tambem mantem o limite
// visivel dos dois lados, em vez de so no C++.
const MAX_AGENTES = 4;

function agenteNoFio(a) {
  const o = {
    // `id` e a chave estavel (o firmware escolhe tema e arte por ela); `name`
    // e so o rotulo desenhado. Separados de proposito: renomear o que aparece
    // na tela nao pode trocar o tema nem o mascote do agente.
    id: a.id,
    name: a.nome,
    state: NO_FIO[a.estado] || 'DISCONNECTED',
    since: a.desde,
    tool: a.tool,
    project: a.project,
    model: a.model,
    context_pct: a.contextPct,
    tokens: a.tokens || 0,
    message: a.message,
    sessions: a.sessions,
  };
  // Campo ausente e legitimo: o firmware desenha "uso indisponivel". Zeros
  // pintariam uma barra vazia que parece dado. Hoje so o Claude tem janela de
  // uso, mas quem carrega o campo e o agente -- o protocolo nao sabe de
  // ninguem em especial.
  if (a.uso) o.usage = a.uso;
  return o;
}

function montar({ agentes, agora }) {
  return {
    // Nunca zero: o firmware usa 0 como sentinela de "ainda nao recebi nada".
    t: agora > 0 ? agora : 1,
    agents: agentes.slice(0, MAX_AGENTES).map(agenteNoFio),
  };
}

module.exports = { montar, NO_FIO, MAX_AGENTES };
