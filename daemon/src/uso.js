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

// undefined, nao 0: o protocolo trata campo ausente como legitimo, e zero
// seria dado inventado. Um `resets_at` zerado viraria contagem regressiva a
// partir de 1970 na tela; um `week_pct` zerado diria "voce nao usou nada".
const pct = (v) => {
  const n = parseFloat(v);
  if (!Number.isFinite(n)) return undefined;
  // Trava em [0,100] AQUI: o firmware le este campo para dentro de um uint8_t
  // (protocol.h), que trunca antes de o clampPct dele rodar -- um valor grande
  // viraria um numero pequeno arbitrario e passaria por dado legitimo.
  return Math.max(0, Math.min(100, Math.round(n * 100)));
};
const epoch = (v) => {
  const n = parseFloat(v);
  // Piso de 1e9 (setembro de 2001): descarta uma data em texto lida como numero
  // -- parseFloat("2026-08-31T...") devolve 2026, que viraria "reseta agora"
  // para sempre, em silencio.
  return Number.isFinite(n) && n > 1e9 ? Math.round(n) : undefined;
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

// Igual a `pct`, mas a partir de limite+restante (o formato que os cabecalhos
// de CHAVE DE API usam), nao de uma fracao 0..1 pronta (formato OAuth). Trava
// em [0,100] pelo mesmo motivo de `pct`: o firmware le para dentro de um
// uint8_t que trunca antes do proprio clamp dele.
const pctDeRestante = (limite, restante) => {
  const l = parseFloat(limite), r = parseFloat(restante);
  if (!Number.isFinite(l) || l <= 0 || !Number.isFinite(r)) return undefined;
  return Math.max(0, Math.min(100, Math.round(((l - r) / l) * 100)));
};

// O reset da chave de API vem em RFC3339 ("2026-08-31T12:00:00Z"), nao em
// epoch numerico como o da OAuth -- formato diferente, header diferente.
const epochDeIso = (v) => {
  if (!v) return undefined;
  const ms = Date.parse(v);
  return Number.isFinite(ms) ? Math.round(ms / 1000) : undefined;
};

// Coleta por CHAVE DE API em vez de token OAuth da sessao do Claude Code.
// Diferenca de fundo, nao so de cabecalho de autenticacao: a chave de API e
// um sistema de cobrança e limite SEPARADO da assinatura Pro/Max. Os
// cabecalhos aqui nao existem "janela de 5 horas" nenhuma -- sao limites de
// token-bucket por minuto (requests/tokens por minuto), continuamente
// repostos. Por isso nao ha campo equivalente a `week_pct`: o conceito de
// "semana" simplesmente nao existe neste sistema de limite.
//
// Mostra o bucket de TOKENS (entrada+saida combinados), que e o mais
// proximo de "quanto da minha capacidade eu useri" -- as requisicoes por
// minuto medem outra coisa (frequencia de chamadas, nao volume).
async function coletarComApiKey({ apiKey, buscar, agora }) {
  let resp;
  try {
    resp = await buscar(URL_API, {
      method: 'POST',
      headers: {
        'anthropic-version': '2023-06-01',
        'Content-Type': 'application/json',
        'x-api-key': apiKey,
      },
      body: JSON.stringify(CORPO),
    });
  } catch (e) {
    return null;
  }

  if (resp.status === 401 || resp.status === 403) throw new TokenExpirado();
  if (resp.status >= 400) return null;

  const h = (n) => resp.headers.get(n);
  const limite = h('anthropic-ratelimit-tokens-limit');
  const restante = h('anthropic-ratelimit-tokens-remaining');
  const sessionPct = pctDeRestante(limite, restante);
  // Sem o par limite/restante nao ha percentual para mostrar -- omitir, nao
  // zerar (ver o comentario de `pct` acima sobre por que zero e pior).
  if (sessionPct === undefined) return null;

  return {
    session_pct: sessionPct,
    resets_at: epochDeIso(h('anthropic-ratelimit-tokens-reset')),
    collected_at: agora,
  };
}

module.exports = { lerToken, coletar, coletarComApiKey, TokenExpirado, URL_API };
