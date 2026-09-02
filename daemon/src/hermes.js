'use strict';
const path = require('node:path');
const { DatabaseSync } = require('node:sqlite');

// `last_activity_at` mais velho que isto conta como sessao morta, mesmo com
// `ended_at IS NULL`: existem sessoes antigas que nunca foram fechadas, e so o
// primeiro criterio deixaria todas elas "abertas" para sempre.
//
// 6 horas, nao 300s: os 300s eram pensados pra decisao fina de estado (ver
// SEM_EVENTOS em estado.js, que ja cuida de "silencio demais = DESCONECTADO"
// pro caso de estar mesmo trabalhando). Aqui em cima e' so o corte grosso de
// "essa sessao ainda existe?" -- com 300s, deixar o Hermes aberto e parado
// por mais de 5 min (o caso normal de "abri e fui fazer outra coisa") ja
// derrubava a sessao inteira da consulta, e o cartao mostrava DESCONECTADO
// (sem dado nenhum) em vez de LIVRE (sabemos que esta ocioso). 6h cobre um
// dia de trabalho parado e ainda descarta as sessoes zumbi de dias atras que
// nunca setaram ended_at.
const JANELA_ATIVA = 6 * 3600;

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
    `SELECT id, model, cwd, last_activity_at, input_tokens, output_tokens
       FROM sessions
      WHERE ended_at IS NULL AND last_activity_at > ?`
  ).all(agora - JANELA_ATIVA);

  const ultima = db.prepare(
    `SELECT role, finish_reason, tool_name, timestamp
       FROM messages WHERE session_id = ?
      ORDER BY timestamp DESC, id DESC LIMIT 1`
  );

  return linhas.map((l) => {
    const m = ultima.get(l.id);
    return {
      id: l.id,
      estado: estadoDaMensagem(m),
      // Math.floor: o Hermes guarda epoch com fracao de microssegundos
      // (REAL do SQLite), mas o resto do protocolo (claude.js, o firmware)
      // trata "since" como segundos inteiros. Mandar a fracao pro ESP32 e o
      // JSON virar "1788303167.434933" e o que fazia o cronometro mostrar
      // "496751h" na tela -- o parse de ponto flutuante do lado de la nao
      // e o combinado com um campo uint32_t.
      desde: Math.floor(m ? m.timestamp : l.last_activity_at),
      ultimoEvento: Math.floor(l.last_activity_at),
      tool: (m && m.tool_name) || '',
      project: l.cwd ? path.basename(l.cwd) : '',
      model: l.model || '',
      // -1: sentinela que o firmware usa para esconder a barra. Este schema
      // do Hermes nao expoe tokens de contexto por sessao (so totais de
      // input/output acumulados), entao nao ha como calcular percentual real.
      contextPct: -1,
      // Total acumulado (nao "contexto atual"): e o mais proximo de uso real
      // que este schema oferece. cache_read/write ficam de fora de proposito
      // -- sao muito maiores que input/output e dominariam o numero, que
      // deixaria de refletir a conversa e passaria a refletir so o cache.
      tokens: Number(l.input_tokens || 0) + Number(l.output_tokens || 0),
      message: '',
    };
  });
}

module.exports = { abrir, sessoesDoBanco, estadoDaMensagem, JANELA_ATIVA };
