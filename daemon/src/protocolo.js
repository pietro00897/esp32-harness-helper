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
    tokens: a.tokens || 0,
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
