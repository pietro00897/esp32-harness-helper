// BANCADA / DESCARTAVEL - spike 3.
// Confirma se o Claude Code entrega os dados que o help buddy precisa pelo
// statusLine, e grava o payload cru para a gente inspecionar depois.
//
// O caminho certo dos campos, segundo a doc oficial:
//   rate_limits.five_hour.used_percentage   -> barra de 5h (0..100)
//   rate_limits.five_hour.resets_at         -> "reseta em" (epoch em segundos)
//   context_window.used_percentage          -> ctx %
//   model.display_name                      -> modelo
//
// `rate_limits` so aparece para assinante Pro ou Max, e so DEPOIS da primeira
// resposta da API na sessao. Entao a primeira linha que voce ver ao abrir uma
// sessao pode dizer "SEM rate_limits" e a segunda ja dizer OK: e esperado.
// A versao anterior deste script procurava rate_limits.session.used_percentage,
// que nao existe - ela reportaria falha mesmo com o dado chegando certo.
const fs = require('fs');
const OUT = 'C:\\Users\\pedro\\Esp32\\bench\\statusline_capture.json';

let buf = '';
process.stdin.on('data', (c) => (buf += c));
process.stdin.on('end', () => {
  let linha;
  try {
    const j = JSON.parse(buf);

    // Grava o payload inteiro mais um resumo do que interessa, para o caso de
    // a linha na tela ser curta demais para contar a historia toda.
    const rl = j.rate_limits || null;
    const resumo = {
      capturado_em: Math.floor(Date.now() / 1000),
      tem_rate_limits: !!rl,
      janelas: rl ? Object.keys(rl) : [],
      five_hour: rl && rl.five_hour ? rl.five_hour : null,
      seven_day: rl && rl.seven_day ? rl.seven_day : null,
      context_window: j.context_window || null,
      modelo: j.model || null,
      custo: j.cost || null,
      chaves_do_payload: Object.keys(j),
    };
    try {
      fs.writeFileSync(OUT, JSON.stringify({ resumo, payload: j }, null, 2));
    } catch (e) { /* nao derruba a statusline por causa do disco */ }

    const modelo = (j.model && j.model.display_name) || '?';
    const ctx = j.context_window && j.context_window.used_percentage;
    const ctxTxt = (ctx == null) ? 'ctx ?' : `ctx ${Math.round(ctx)}%`;

    if (rl && rl.five_hour && rl.five_hour.used_percentage != null) {
      const p = Math.round(rl.five_hour.used_percentage);
      const faltam = rl.five_hour.resets_at
        ? Math.max(0, rl.five_hour.resets_at - Math.floor(Date.now() / 1000))
        : null;
      const t = faltam == null
        ? '?'
        : `${Math.floor(faltam / 3600)}h${String(Math.floor((faltam % 3600) / 60)).padStart(2, '0')}`;
      linha = `[spike] OK  ${modelo} | 5h ${p}% reseta em ${t} | ${ctxTxt}`;
    } else if (rl) {
      linha = `[spike] PARCIAL  ${modelo} | rate_limits so com: ${Object.keys(rl).join(',')} | ${ctxTxt}`;
    } else {
      linha = `[spike] SEM rate_limits  ${modelo} | ${ctxTxt} | (aguarde a 1a resposta; se persistir, plano nao e Pro/Max)`;
    }
  } catch (e) {
    linha = '[spike] json invalido: ' + e.message;
  }
  process.stdout.write(linha);
});
