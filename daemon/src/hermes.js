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
