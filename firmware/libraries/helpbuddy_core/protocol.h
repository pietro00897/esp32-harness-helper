#pragma once
#include <ArduinoJson.h>
#include <string.h>

#include <string>

#include "agent_state.h"

namespace hb {

inline State estadoDeTexto(const char* s) {
  if (!s) return State::DISCONNECTED;
  if (!strcmp(s, "WORKING"))      return State::WORKING;
  if (!strcmp(s, "NEEDS_YOU"))    return State::NEEDS_YOU;
  if (!strcmp(s, "DONE"))         return State::DONE;
  if (!strcmp(s, "IDLE"))         return State::IDLE;
  if (!strcmp(s, "DISCONNECTED")) return State::DISCONNECTED;
  return State::DISCONNECTED;  // desconhecido: preferimos "nao sei" a inventar
}

inline void lerAgente(JsonObjectConst o, AgentState& a, uint32_t recebidoEm) {
  a = AgentState();  // zera: campo ausente significa ausente, nao "o de antes"
  a.state      = estadoDeTexto(o["state"] | (const char*)nullptr);
  a.since      = o["since"]   | 0u;
  a.tool       = o["tool"]    | "";
  a.project    = o["project"] | "";
  a.model      = o["model"]   | "";
  a.message    = o["message"] | "";
  a.sessions   = o["sessions"] | 0;
  a.contextPct = o["context_pct"] | -1;

  JsonObjectConst u = o["usage"];
  if (!u.isNull()) {
    a.usage.presente   = true;
    a.usage.sessionPct = u["session_pct"] | 0;
    a.usage.weekPct    = u["week_pct"]    | 0;
    a.usage.resetsAt   = u["resets_at"]   | 0u;
    a.usage.coletadoEm = recebidoEm;
  }
}

// Devolve false e deixa `destino` intacto se o JSON nao for valido.
inline bool parsear(const char* json, size_t tamanho, AppState& destino) {
  JsonDocument doc;
  if (deserializeJson(doc, json, tamanho) != DeserializationError::Ok) return false;

  JsonObjectConst agents = doc["agents"];
  if (agents.isNull()) return false;

  AppState novo;
  novo.recebidoEm = doc["t"] | 0u;
  novo.conectado = true;
  lerAgente(agents["claude"], novo.claude, novo.recebidoEm);
  lerAgente(agents["hermes"], novo.hermes, novo.recebidoEm);

  destino = novo;
  return true;
}

}  // namespace hb
