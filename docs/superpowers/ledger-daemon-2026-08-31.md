# SDD ledger — plan: docs/superpowers/plans/2026-08-31-daemon-node.md

Branch: daemon-v1 (criada de visual-v2 @ 13cfa31)
Spec: docs/superpowers/specs/2026-08-28-esp32-help-buddy-design.md

## Varredura pre-voo

### Pares de tarefas que compartilham arquivo ou interface

| Tasks | Produz -> Consome | Achado |
|---|---|---|
| 1 -> 5 | `agregar` devolve {estado,desde,tool,project,model,contextPct,message,sessions} -> `montar` le os 8 em `agenteNoFio` | ok |
| 1 -> 7 | `agregar(sessoes, agora)` -> `principal` chama com `claude.sessoes()` e `sessoesHermes` | ok |
| 2 -> 1 | `Claude.sessoes()` devolve {id,estado,desde,ultimoEvento,tool,project,model,contextPct,message} -> `decair` usa estado/desde/ultimoEvento; `agregar` usa o resto | ok |
| 4 -> 1 | `sessoesDoBanco` devolve a mesma forma | ok |
| 3 -> 5 | `coletar` devolve {session_pct,resets_at,week_pct,collected_at} -> `montar` repassa como `usage` | ok |
| 3 -> 7 | `lerToken`, `coletar`, `TokenExpirado` -> `principal` importa os tres | ok |
| 4 -> 7 | `abrir`, `sessoesDoBanco` -> `principal` importa os dois | ok |
| 6 -> 7 | `criar({aoEvento,estadoAtual})` -> {escutar,difundir,fechar,clientes} -> `principal` usa escutar/difundir/fechar | ok (`clientes` fica sem uso, e util para diagnostico) |
| 1 -> 6 | Task 1 cria package.json ja com `ws` nas deps; Task 6 roda `npm install ws@^8.18.0` | ACHADO 3 |

### Consistencia interna de cada tarefa

| Task | Achado |
|---|---|
| 1 | ACHADO 1 — o teste de decaimento nao pode passar, e a regra por tras dele nao fecha |
| 2 | ok — testes citam so o que a implementacao exporta; `desde` so anda na troca de estado, e o teste cobre isso |
| 3 | ok — `respostaCom` devolve headers como Map e a implementacao so usa `.get`/`.status` |
| 4 | ok — o SQL filtra por `last_activity_at`, e os testes montam o esquema que ele consulta |
| 5 | ok — mapeamento puro, os cinco estados cobertos |
| 6 | ok — sem teste unitario por decisao registrada na propria task |
| 7 | ACHADO 2 — o deduplicador de envio nunca dispara |
| 8 | ok depois da correcao do `MARCA`, ja aplicada ao plano antes do commit |
| 9 | ok — passos manuais, sem interface a casar |

### Achados e rulings

**ACHADO 1 (estrutural) — `TERMINOU` nunca chega a `LIVRE`.**
O timeout de 60 s sem evento e o decaimento de 90 s se contradizem: depois de um
`Stop`, nenhum hook dispara ate o usuario voltar, entao a sessao bate no timeout
aos 60 s e vira `DESCONECTADO` antes de decair aos 90 s. O estado `LIVRE` por
decaimento seria inalcancavel, e o teste "TERMINOU decai para LIVRE depois de
90s" nao poderia passar (ele checa em 1089 com `ultimoEvento` em 1000).

Ruling: o timeout de 60 s vale so para `TRABALHANDO` e `PRECISA_DE_VOCE` — os
estados em que silencio e evidencia de que algo morreu. `TERMINOU` e `LIVRE` sao
estados de repouso, onde silencio e o esperado. A spec sustenta isso: o timeout
existe para o caso "Claude fecha no meio de uma tool" (tabela de erros), e
`DESCONECTADO` significa "estado desconhecido" — uma sessao que disse `Stop`
limpo nao e desconhecida. Quem fecha sessao e o `SessionEnd`.
Custo se errado: uma sessao cujo app morreu logo apos o `Stop` fica mostrando
`LIVRE` em vez de `SEM CONEXAO` ate o `SessionEnd` que nunca vem. Visivel na
tela, corrigivel numa linha.

**ACHADO 2 (funcional) — o deduplicador de envio em `principal.js` nunca dispara.**
Ele compara `JSON.stringify(estadoAtual())` com o envio anterior, mas o objeto
carrega `t: agora()`, que muda a cada segundo. A comparacao seria sempre falsa e
o daemon difundiria a cada evento, sem economia nenhuma.
Ruling: comparar so `obj.agents`, que e a parte que representa estado. O `t`
existe para o firmware saber a hora, nao para distinguir mudanca.
Custo se errado: trafego a mais num link local. Nenhum.

**ACHADO 3 (cosmetico) — `npm install ws@^8.18.0` na Task 6 redeclara o que a
Task 1 ja poe no package.json.**
Ruling: trocar por `npm install`, que instala a partir do manifesto. Sem custo.

Rulings aplicados ao plano antes do despacho da Task 1.

## Progresso
Task 1: complete (commits 0a5b8fd..93c7985, review clean) — 11/11 testes
Task 1: minor (deferred): empate de prioridade COM `ultimoEvento` identico cai na ordem do array; nao especificado nem testado
Task 2: review 1 — spec ok; qualidade reprovada por 1 Important (teste "modelo e contexto"
  nao exercita contextPct) + 2 minors.
Task 2: Ruling: o achado e mandado pelo plano (o teste e o codigo sao meus). O revisor
  esta certo, mas a causa e mais funda: `claude.js` le `evento.context_pct`, campo que
  o payload de hook NUNCA carrega -- o proprio plano diz isso na secao "Fora deste
  plano". A correcao nao e cobrir o campo com teste, e REMOVER a leitura morta e
  renomear o teste para o que ele de fato cobre (o modelo). Codigo que le um campo que
  nunca chega e generalidade especulativa, e foi exatamente o que confundiu o revisor.
  Custo se errado: quando alguem construir a fonte de contexto do Claude, precisa
  reintroduzir uma linha. Barato e obvio.
Task 2: minor (deferred): export de ESTADO_DO_HOOK nao esta na interface pedida; mantido
  por documentar o mapeamento de forma inspecionavel.
Task 2: minor (deferred): fallback `session_id || 'desconhecida'` colide se dois eventos
  sem session_id chegarem de fontes diferentes; hooks reais sempre mandam session_id.
Task 2: fix round 1/5 (1 addressed, 0 open — leitura morta de context_pct removida; commits c5085fd..3f9d00e)
Task 2: complete (commits 93c7985..3f9d00e, review clean) — 12/12 testes
Task 3: review 1 — spec ok, sem Critical (token nao vaza por nenhum caminho); 1 Important
  (pct/epoch caem para 0 quando o cabecalho falta, fabricando dado) + 3 minors.
Task 3: Ruling: o achado e mandado pelo plano (o codigo e meu) e o revisor esta certo.
  Medi o impacto dos dois campos afetados no firmware: `week_pct` e parseado em
  protocol.h mas NUNCA desenhado, entao o zero ali e inerte hoje. Ja `resets_at` E
  desenhado ("reseta em"), e um zero viraria contagem regressiva a partir de epoch 0 --
  lixo visivel na tela. Corrigir os dois omitindo o campo em vez de substituir por
  zero: o protocolo ja trata campo ausente como legitimo, e o firmware tem defaults.
  Custo se errado: nenhum; omitir da o mesmo valor que o firmware ja usaria por default.
Task 3: minor (deferred): pct() nao limita a [0,100]; o firmware ja aplica hb::clampPct
  antes de desenhar, entao um valor fora de faixa nao pinta barra maior que o contorno.
Task 3: fix round 1/5 (2 addressed, 0 open — campos ausentes omitidos; duplo de headers
  case-insensitive; commits cb2384d..5a81678)
Task 3: complete (commits 3f9d00e..5a81678, review clean) — 14/14 testes
Task 4: complete (commits 5a81678..de59071, review clean) — 10/10 testes
Task 4: minor (deferred): `abrir()` nao tem teste nenhum (lacuna herdada do plano)
Task 4: minor (deferred): sessao com `last_activity_at` NULL seria silenciosamente
  excluida (NULL > ? e falsy no SQLite); nao sabemos se o esquema real permite isso
Task 5: ACHADO DO CONTROLADOR (cross-task, invisivel as revisoes por task): o script
  `npm test` do package.json e `node --test test/`, que neste Node/Windows resolve
  `test/` como MODULO e falha com MODULE_NOT_FOUND. Nenhuma revisao por task pegou
  porque toda task rodou `node --test test/<arquivo>.test.js` direto. `node --test`
  sem argumento descobre tudo e roda 55/55 verdes.
Task 5: Ruling: corrigir o script para `node --test`. Os testes sempre passaram; o que
  estava quebrado era o atalho. Custo se errado: nenhum -- ambas as formas rodam os
  mesmos arquivos, e so uma funciona aqui.
Task 5: fix round 1/5 (2 addressed, 0 open — teste do fallback de estado desconhecido;
  npm test consertado; commits 117f1b2..cf620a7)
Task 5: complete (commits de59071..cf620a7, review clean) — 56/56 testes via `npm test`
Task 5: minor (deferred): `usage` e atribuido por referencia, nao copiado; se o chamador
  mutar o objeto entre heartbeats, um objeto ja emitido mudaria retroativamente
Task 6: complete (commits cf620a7..d6805db, review clean) — sem teste unitario por
  decisao registrada no plano; verificacao manual: POST /event -> 200, GET / -> 404
Task 6: minor (deferred): catches vazios sem telemetria dificultam diagnosticar por que
  um evento foi descartado
Task 7: complete (commits d6805db..8fff476, review clean) — sem teste unitario (costura,
  coberta pela Task 9); token nao vaza por nenhum caminho; handle do SQLite fechado em
  finally; ultimo uso preservado quando a coleta falha
Task 7: minor (deferred): `catch (e) {}` com `e` capturado e nao usado (2 ocorrencias)
Task 8: Ruling ANTES do despacho: o plano manda a verificacao rodar o instalador contra o
  ~/.claude/settings.json REAL do usuario, com backup e restauracao. Isso e efeito
  colateral em configuracao viva: se algo falhar no meio, o Claude Code do usuario fica
  com hooks instalados sem ele saber, ou com o arquivo corrompido. Vou parametrizar o
  caminho por variavel de ambiente HB_SETTINGS (default: o caminho real), e a
  verificacao roda contra um arquivo temporario. O usuario instala de verdade depois,
  por conta dele, com um comando documentado no README.
  Isso tambem fecha uma lacuna real de testabilidade: como estava, o script so podia ser
  exercitado mutando configuracao viva.
  Custo se errado: nenhum -- o default continua sendo o caminho real, entao o uso normal
  nao muda.
Task 8: review 1 — spec ok (o desvio HB_SETTINGS foi implementado certo); qualidade
  REPROVADA por 1 Critical.
Task 8: Ruling: o Critical e mandado pelo plano -- `ler()` e meu, com
  `catch { return {} }`. O revisor esta certo e o risco e real: se o settings.json do
  usuario existir com JSON invalido, o script trata como arquivo vazio e reescreve so
  com `hooks`, apagando permissions/statusLine/enabledPlugins e reportando sucesso. O
  backup mitiga mas ninguem sabe que precisa dele. Corrigir distinguindo "nao existe"
  (legitimo, {}) de "existe e esta invalido" (abortar com mensagem).
  Vou juntar dois minors na mesma rodada: nao sobrescrever backup ja existente (senao
  o backup vira "estado com hooks" e para de servir), e adicionar teste automatizado
  -- agora barato gracas ao HB_SETTINGS, e este e o arquivo de maior risco do projeto.
  Custo se errado: um instalador mais chato quando o arquivo esta corrompido. Aceitavel.
Task 8: fix round 1/5 (3 addressed, 0 open — aborta em JSON invalido sem escrever;
  backup unico; test/instalar.test.js com 9 testes; commits 97969fb..451be80)
Task 8: complete (commits 8fff476..451be80, review clean) — 65/65 testes
Task 8: minor (deferred): reconhecimento do hook nosso por substring '8787/event' casaria
  com um hook de terceiro que mencione a mesma porta e rota
Task 9: os Steps 3-6 (credenciais de WiFi, gravar, observar a tela, matar o daemon)
  exigem o usuario e o hardware. Vou fazer os Steps 1, 2 e 7 e entregar a lista.
Task 9: complete (commits 451be80..455d83a, review clean) — Steps 1,2,7 feitos; 3-6 sao
  do usuario. Revisor conferiu cada afirmacao do doc contra o repo: 65 testes, 93
  assercoes, 45%/15% batem.

## Revisao final do branch (opus) — 4 Important bloqueiam

Task 3: Ruling REVERTIDO: eu adiei o clamp de pct() alegando que "o firmware ja aplica
  hb::clampPct antes de desenhar". A justificativa e FALSA: protocol.h faz
  `u["session_pct"] | 0` para dentro de um uint8_t, que TRUNCA antes de o clampPct
  rodar. Um valor grande vira um numero pequeno arbitrario que o clampPct aceita como
  legitimo -- barra convincente e errada. O raciocinio so valia para contextPct, que e
  int16_t. Clampar em pct(). Custo de eu ter errado: nenhum ainda, o defeito nunca
  chegou a rodar.
Final: Ruling sobre SEM_EVENTOS: 60 s mata sessao viva -- qualquer ferramenta que dure
  mais de um minuto (build, npm test) nao emite hook entre PreToolUse e PostToolUse, e a
  tela mostra SEM CONEXAO no meio do trabalho. Subir para 300 s, alinhado com o
  JANELA_ATIVA do hermes.js, que hoje contradiz o 60 s. Troca deliberada: um Claude
  fechado no meio de uma tool mostra TRABALHANDO por ate 5 min, contra mostrar SEM
  CONEXAO durante todo build de 2 min. Ferramenta longa e comum; app fechado no meio de
  tool e raro. Frequencia decide.
Final: Ruling sobre o `desde` do estado vazio: `agregar` e pura e nao tem memoria, entao
  `vazio(agora)` devolvia um `since` que anda a cada segundo. Quem tem que lembrar
  quando o agente ficou vazio e o `principal.js`, que e o orquestrador.
Final: Ruling sobre a decisao de nao testar servidor.js: ela se apoiava na Task 9 cobrir
  o caminho ao vivo, e os Steps 3-6 da Task 9 ficaram com o usuario. A decisao caducou:
  escrever o teste.
Final: onda de correcao (9 achados, 1 dispatch) — commit 455d83a..24ef9e6
Final: re-revisao — 9/9 ADDRESSED, sem regressao, sem vazamento de token. Troca de
  fixture julgada legitima (12400 nunca foi epoch plausivel; a assercao nao mudou).
Final: revisao limpa. 77/77 testes.
