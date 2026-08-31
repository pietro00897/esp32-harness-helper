'use strict';
const http = require('node:http');
const { WebSocketServer } = require('ws');

// Limite do corpo de um POST /event. Um payload de hook e pequeno; qualquer
// coisa maior que isso e engano ou abuso, e ler sem limite deixaria o daemon
// a merce de um cliente que nunca fecha o stream.
const MAX_CORPO = 64 * 1024;

function criar({ aoEvento, estadoAtual }) {
  const servidor = http.createServer((req, res) => {
    if (req.method !== 'POST' || req.url !== '/event') {
      res.writeHead(404).end();
      return;
    }
    let corpo = '';
    let demais = false;
    req.on('data', (c) => {
      if (demais) return;
      corpo += c;
      if (corpo.length > MAX_CORPO) { demais = true; corpo = ''; }
    });
    req.on('end', () => {
      // Responde SEMPRE 200 e SEMPRE rapido. O adaptador roda dentro do fluxo
      // do usuario e bloqueia o Claude enquanto espera; um erro nosso nunca
      // pode virar um Claude travado.
      res.writeHead(200).end();
      if (demais) return;
      try {
        aoEvento(JSON.parse(corpo));
      } catch (e) {
        // JSON malformado: descarta e mantem o estado anterior.
      }
    });
  });

  const wss = new WebSocketServer({ server: servidor, path: '/ws' });
  wss.on('connection', (ws) => {
    // O ESP32 pede o objeto completo ao conectar; mandamos sem esperar o
    // pedido, porque ele reconecta sozinho depois de reset ou queda de WiFi e
    // ficar ate 10s com a tela velha e pior que um envio a mais.
    try { ws.send(JSON.stringify(estadoAtual())); } catch (e) {}
    ws.on('message', (dados) => {
      try {
        const m = JSON.parse(String(dados));
        if (m && m.cmd === 'full') ws.send(JSON.stringify(estadoAtual()));
      } catch (e) {}
    });
    ws.on('error', () => {});   // desconexao nao e excecao
  });

  return {
    escutar: (porta) => servidor.listen(porta),
    clientes: () => wss.clients.size,
    difundir: (obj) => {
      const texto = JSON.stringify(obj);
      for (const c of wss.clients) {
        if (c.readyState === 1) {
          try { c.send(texto); } catch (e) {}
        }
      }
    },
    fechar: () => { wss.close(); servidor.close(); },
  };
}

module.exports = { criar, MAX_CORPO };
