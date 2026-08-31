'use strict';
// Registra os hooks do help buddy no ~/.claude/settings.json.
//
// Faz backup antes, preserva todas as outras chaves e e idempotente: rodar
// duas vezes nao duplica nada. `node instalar.js --remover` desfaz.
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

// Caminho da configuracao do Claude Code. Parametrizavel por HB_SETTINGS para
// que a verificacao rode contra um arquivo descartavel: exercitar o instalador
// contra a configuracao viva do usuario arrisca deixa-la com hooks instalados
// sem ele saber, ou corrompida, se algo falhar no meio.
const ARQUIVO = process.env.HB_SETTINGS ||
                path.join(os.homedir(), '.claude', 'settings.json');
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
