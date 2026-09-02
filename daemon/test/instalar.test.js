'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { execFileSync } = require('node:child_process');

const INSTALAR = path.join(__dirname, '..', 'instalar.js');

// Cada teste roda contra um settings.json descartavel: exercitar o instalador
// contra a configuracao viva do Claude Code arriscaria deixa-la com hooks
// instalados sem o usuario saber, ou corrompida.
function arquivoTemp(conteudo) {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-inst-'));
  const f = path.join(d, 'settings.json');
  if (conteudo !== undefined) fs.writeFileSync(f, conteudo);
  return f;
}
const rodar = (f, ...args) =>
  execFileSync(process.execPath, [INSTALAR, ...args],
               { env: { ...process.env, HB_SETTINGS: f }, encoding: 'utf8' });
const ler = (f) => JSON.parse(fs.readFileSync(f, 'utf8'));

test('instala os sete eventos', () => {
  const f = arquivoTemp('{}');
  rodar(f);
  assert.equal(Object.keys(ler(f).hooks).length, 7);
});

test('rodar duas vezes nao duplica', () => {
  const f = arquivoTemp('{}');
  rodar(f); rodar(f);
  for (const ev of Object.keys(ler(f).hooks)) {
    assert.equal(ler(f).hooks[ev].length, 1, ev);
  }
});

test('preserva as outras chaves do usuario', () => {
  const f = arquivoTemp('{"permissions":{"allow":["Bash"]},"statusLine":{"type":"command"}}');
  rodar(f);
  const j = ler(f);
  assert.deepEqual(j.permissions, { allow: ['Bash'] });
  assert.ok(j.statusLine);
});

test('preserva hook de terceiro no mesmo evento', () => {
  const f = arquivoTemp('{"hooks":{"Stop":[{"hooks":[{"type":"command","command":"echo alheio"}]}]}}');
  rodar(f);
  rodar(f, '--remover');
  const stop = ler(f).hooks.Stop;
  assert.equal(stop.length, 1);
  assert.ok(stop[0].hooks[0].command.includes('alheio'));
});

test('--remover tira os nossos e deixa o arquivo valido', () => {
  const f = arquivoTemp('{"permissions":{"allow":["Bash"]}}');
  rodar(f);
  rodar(f, '--remover');
  const j = ler(f);
  assert.equal(j.hooks, undefined);
  assert.deepEqual(j.permissions, { allow: ['Bash'] });
});

test('cria o arquivo quando ele nao existe', () => {
  const d = fs.mkdtempSync(path.join(os.tmpdir(), 'hb-inst-'));
  const f = path.join(d, 'sub', 'settings.json');
  rodar(f);
  assert.equal(Object.keys(ler(f).hooks).length, 7);
});

test('aborta sem escrever quando o JSON e invalido', () => {
  // O caso que apagaria permissions/statusLine em silencio.
  const f = arquivoTemp('{{{ nao e json');
  assert.throws(() => rodar(f), (e) => e.status === 1);
  assert.equal(fs.readFileSync(f, 'utf8'), '{{{ nao e json', 'arquivo intocado');
});

test('o comando do hook tem timeout e falha silenciosa', () => {
  // O hook roda dentro do fluxo do usuario e bloqueia o Claude enquanto executa:
  // sem --max-time e sem `|| exit 0`, um daemon morto viraria um Claude travado.
  const f = arquivoTemp('{}');
  rodar(f);
  const cmd = ler(f).hooks.Stop[0].hooks[0].command;
  assert.ok(cmd.includes('--max-time'), cmd);
  assert.ok(cmd.includes('exit 0'), cmd);
});

test('nao cria um segundo backup por cima do primeiro', () => {
  const f = arquivoTemp('{"original":true}');
  rodar(f); rodar(f);
  const bak = JSON.parse(fs.readFileSync(f + '.helpbuddy-bak', 'utf8'));
  assert.equal(bak.original, true);
  assert.equal(bak.hooks, undefined, 'o backup tem que ser o estado ANTES dos hooks');
});
