# helpbuddy-daemon

Observa o Claude e o Hermes e publica o estado para o ESP32.

## Instalar

```bash
cd daemon
npm install
node instalar.js      # registra os hooks no ~/.claude/settings.json
```

`instalar.js` faz backup do `settings.json` antes de mexer, preserva todas as
outras chaves e é idempotente. Para desfazer: `node instalar.js --remover`.

Ninguém roda isso por você automaticamente — é você quem executa
`node instalar.js` quando quiser ativar os hooks, e `--remover` quando quiser
desativá-los.

## Rodar

```bash
npm start
```

Sobe em `http://127.0.0.1:8787` — `POST /event` para os hooks, `/ws` para o
ESP32.

## Testar

```bash
npm test
```

## O que ele lê

| Fonte | Como | Para quê |
|---|---|---|
| Hooks do Claude | `POST /event` em localhost | estado, ferramenta, projeto |
| `api.anthropic.com` | cabeçalhos de rate limit, a cada 5 min | barra de 5 h e de 7 dias |
| `state.db` do Hermes | polling de SQLite, a cada 2 s | estado do Hermes |

O token OAuth é lido de `~/.claude/.credentials.json` em tempo de execução,
usado no cabeçalho `Authorization` e descartado. Ele nunca é logado nem
gravado. O daemon **não renova** o token — quem renova é o Claude Code; num
401 ele para de publicar `usage` até você abrir o Claude Code de novo.

A chamada à API gasta um pouquinho da sua cota para medir a sua cota: um
request de 1 token a cada 5 minutos, 288 por dia. Não há como medir sem
gastar — os cabeçalhos só vêm numa resposta de verdade.

**Não quer pagar esse custo?** Com o daemon já rodando:

```bash
npm run pausar-uso    # desliga a coleta, sem reiniciar nada
npm run retomar-uso   # religa
```

A barra de 5 h fica indisponível enquanto pausado (o resto — estado do
Claude e do Hermes — continua funcionando normalmente). Para já subir
pausado, use a variável `HB_SEM_USO=1` (ver abaixo) — ela só pré-liga o
mesmo botão; `retomar-uso` sempre destrava, mesmo num daemon que subiu
assim.

## Variáveis de ambiente

- `HB_HERMES_DB` — caminho do `state.db` do Hermes, se não estiver no padrão.
- `HB_SEM_USO=1` — sobe o daemon já com a coleta de uso pausada (o mesmo
  botão de `npm run pausar-uso`, só que ligado desde o boot).
- `HB_SETTINGS` — caminho do `settings.json` que `instalar.js` deve editar,
  se não for o padrão `~/.claude/settings.json`. Útil para testar o
  instalador contra um arquivo descartável em vez da configuração real.
