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

// Sessao sem evento ha muito tempo nao volta mais: o SessionEnd dela nunca vai
// chegar (o app morreu, ou a sessao foi morta). Sem este despejo o Map cresce
// para sempre num processo que roda por dias.
const DESPEJO = 3600;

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
    // `contextPct` fica em -1 (desconhecido) e o firmware esconde a linha. O
    // payload de hook nao carrega contexto nenhum -- quem tem o valor pronto e
    // o statusLine, que nao roda no app desktop. Ler um campo que nunca chega
    // seria generalidade especulativa; ver "Fora deste plano" no plano.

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

  sessoes(agora) {
    if (agora !== undefined) {
      for (const [id, s] of this._sessoes) {
        if (agora - s.ultimoEvento >= DESPEJO) this._sessoes.delete(id);
      }
    }
    return [...this._sessoes.values()];
  }
}

module.exports = { Claude, ESTADO_DO_HOOK, DESPEJO };
