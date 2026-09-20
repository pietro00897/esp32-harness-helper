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

### Rodar escondido, com ícone na bandeja, sempre que o Windows iniciar

```bash
node iniciar-com-windows.js
```

Isso põe um atalho invisível (`.vbs`) na pasta Inicializar do Windows. A
partir do próximo login — ou agora mesmo, sem esperar, com
`wscript.exe "<caminho impresso pelo comando>"` — sobe `bandeja.ps1`: um
ícone na bandeja do sistema que liga o daemon sem nenhuma janela aparente,
com um menu de botão direito para pausar/retomar a coleta de uso, abrir o
log ou encerrar. Se o daemon cair sozinho, o ícone percebe em até 30 s e
sobe de novo.

Os logs desse modo ficam em `daemon/daemon.out.log` e `daemon/daemon.err.log`
(gitignorados) — é para lá que o menu "Abrir log" aponta.

Para desfazer: `node iniciar-com-windows.js --remover`.

## Testar

```bash
npm test
```

## O que ele lê

| Fonte | Como | Para quê |
|---|---|---|
| Hooks do Claude | `POST /event` em localhost | estado, ferramenta, projeto |
| `api.anthropic.com` | cabeçalhos de rate limit, a cada 5 min | barra de uso |
| `state.db` do Hermes | polling de SQLite, a cada 2 s | estado do Hermes |
| `conversation_summaries.db` do Antigravity | polling de SQLite, a cada 2 s | estado do Antigravity |

### Acrescentar outra harness

Os agentes são uma **lista**, não campos fixos. Para somar mais uma:

1. Escreva um módulo que exponha `abrir(caminho)` e `sessoesDoBanco(db, agora)`
   devolvendo sessões no mesmo formato (veja `src/hermes.js` e
   `src/antigravity.js`, que são os dois exemplos), ou alimente o estado por
   outro caminho qualquer.
2. Acrescente uma linha ao vetor `AGENTES` em `src/principal.js`.

Nada no protocolo nem no firmware precisa saber o nome dela. A ordem do vetor
é a ordem das telas no ESP32, e o `id` é o que escolhe tema e mascote lá —
harness desconhecida ganha um distintivo com a inicial e uma cor neutra, sem
precisar de firmware novo. O teto é 4 agentes (`MAX_AGENTES` em
`src/protocolo.js`, igual ao `kMaxAgentes` do firmware).

O Antigravity não tem hooks (é um fork do VS Code), então é polling do banco
dele. Medido: o banco atualiza ao vivo, ~2 s depois de o agente começar. Ele
não expõe nenhum estado de "esperando aprovação", então o cartão dele nunca
mostra `PRECISA DE VOCÊ` — só Claude Code produz esse estado.

A chamada à API gasta um pouquinho da sua cota para medir a sua cota: um
request de 1 token a cada 5 minutos, 288 por dia. Não há como medir sem
gastar — os cabeçalhos só vêm numa resposta de verdade.

### De onde vem a credencial da barra de uso

Duas fontes possíveis, nesta ordem de preferência:

**1. Token OAuth da sua sessão do Claude Code (padrão).** Lido de
`~/.claude/.credentials.json` em tempo de execução, usado no cabeçalho
`Authorization` e descartado — nunca logado, nunca gravado. Mede a janela de
**5 horas** de verdade, a mesma da sua assinatura Pro/Max. O daemon **não
renova** esse token — quem renova é o Claude Code; num 401 ele para de
publicar `usage` até você abrir o Claude Code de novo.

Esse arquivo só tem o formato esperado (`accessToken` ou
`claudeAiOauth.accessToken`) em contas logadas via `claude login`/`/login`
pessoal. Contas geridas por SSO ou organização costumam não ter esse campo —
nesse caso não existe token utilizável aqui, e a barra fica indisponível a
menos que você configure a opção 2.

**2. `ANTHROPIC_API_KEY`**, se estiver definida (veja "Variáveis de ambiente"
abaixo) — mas repare que o daemon decide o que ela **é** pelo próprio
formato, não pelo nome da variável:

- Colar ali um **token OAuth** (começa com `sk-ant-oat01-` — é o mesmo tipo
  de credencial da opção 1, só que copiado à mão em vez de lido do arquivo)
  usa o caminho OAuth e mede a janela de 5h de verdade. É a saída para contas
  onde `~/.claude/.credentials.json` não tem o campo esperado (SSO,
  organização), mas você tem um token OAuth de outra forma.
- Colar uma **chave de API de verdade** (`sk-ant-api03-...`) usa o caminho de
  chave de API, que **mede outra coisa**: um bucket de tokens por minuto que
  se repõe sozinho, sem noção de "5 horas" nem de "semana" — um substituto
  aproximado, não o mesmo dado.

Com qualquer uma das duas: nunca cole a credencial aqui no código nem no
chat com o assistente. Defina como variável de ambiente na hora de subir o
daemon, ou em `daemon/.env` (veja `.env.example` — o arquivo real é
gitignorado, mesmo padrão do `firmware/helpbuddy/secrets.h`).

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

### A janela de 5h sempre comeca as 4 da manha

Todo dia, entre **00:30 e 4:00** (hora local da máquina), o daemon não faz
nenhuma chamada de uso — nem a coleta automática de 5 em 5 minutos. Isso
existe pra evitar que a própria coleta dispare a janela de 5h de madrugada,
sem querer. Às **4:00 em ponto**, ele força uma coleta imediatamente (sem
esperar o próximo ciclo de 5 min), pra abrir a janela sempre no mesmo
horário. Ver `daemon/src/janela4h.js`.

Isso é independente do botão de pausa manual acima — os dois podem valer ao
mesmo tempo, e a pausa manual sempre vence (se você pausou, a coleta não
roda nem fora da janela de bloqueio).

## Variáveis de ambiente

Podem vir de uma variável de ambiente de verdade (`VAR=valor npm start`) ou
de `daemon/.env` (veja `.env.example`) — a variável de ambiente sempre vence
se as duas estiverem definidas.

- `ANTHROPIC_API_KEY` — chave de API pessoal, fonte alternativa da barra de
  uso quando o token OAuth não está disponível. Ver "De onde vem a
  credencial da barra de uso" acima antes de configurar.
- `HB_HERMES_DB` — caminho do `state.db` do Hermes, se não estiver no padrão.
- `HB_ANTIGRAVITY_DB` — caminho do `conversation_summaries.db` do Antigravity,
  se não estiver no padrão (`~/.gemini/antigravity/`).
- `HB_SEM_USO=1` — sobe o daemon já com a coleta de uso pausada (o mesmo
  botão de `npm run pausar-uso`, só que ligado desde o boot).
- `HB_SETTINGS` — caminho do `settings.json` que `instalar.js` deve editar,
  se não for o padrão `~/.claude/settings.json`. Útil para testar o
  instalador contra um arquivo descartável em vez da configuração real.
