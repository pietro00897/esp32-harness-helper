'use strict';

// A janela de 5h do Claude comeca na primeira chamada de API do dia. Pedido
// do usuario: ele quer essa primeira chamada sempre as 4:00 da manha (pra
// janela cair sempre no mesmo horario), e NENHUMA chamada de uso entre 00:30
// e 4:00 -- senao a propria coleta automatica do daemon (a cada 5 min)
// dispararia a janela de madrugada, antes da hora escolhida.
//
// Tudo em minutos desde meia-noite, hora local da maquina (a mesma que
// Date().getHours() usa) -- nao UTC, e nao epoch: o usuario pensa em "4 da
// manha", nao em segundos desde 1970.
const INICIO_BLOQUEIO_MIN = 30;    // 00:30
const FIM_BLOQUEIO_MIN = 4 * 60;   // 04:00

function minutosDoDia(d) {
  return d.getHours() * 60 + d.getMinutes();
}

// Verdadeiro entre 00:30 e 04:00 (exclusive no fim): coletarUso() deve pular
// a chamada de API nesta janela, mesmo que nao esteja pausado manualmente.
function bloqueado(d) {
  const min = minutosDoDia(d);
  return min >= INICIO_BLOQUEIO_MIN && min < FIM_BLOQUEIO_MIN;
}

// Chave estavel por dia local (nao epoch nem ISO/UTC): dois momentos no
// mesmo dia de calendario do usuario sempre devolvem a mesma chave, mesmo
// perto da virada UTC.
function chaveDoDia(d) {
  return `${d.getFullYear()}-${d.getMonth()}-${d.getDate()}`;
}

// Verdadeiro so na worker-tick em que "ja passou das 4:00" se torna
// verdade pela primeira vez num dia que ainda nao dessa disparado a
// ativacao -- um pulso unico por dia, nao um nivel que ficaria verdadeiro
// o dia inteiro. `chaveUltimaAtivacao` e' o retorno de chaveDoDia() da
// ultima vez que a ativacao rodou (ou null, se nunca rodou nesta execucao
// do daemon).
function devePreAtivar(d, chaveUltimaAtivacao) {
  return minutosDoDia(d) >= FIM_BLOQUEIO_MIN && chaveDoDia(d) !== chaveUltimaAtivacao;
}

module.exports = {
  bloqueado,
  chaveDoDia,
  devePreAtivar,
  INICIO_BLOQUEIO_MIN,
  FIM_BLOQUEIO_MIN,
};
