#pragma once
#include <ArduinoJson.h>

#include <cstdint>
#include <string>
#include <vector>

// Espelho do que a ponte (bridge/) publica em /v1/snapshot.
namespace core {

enum class Status : uint8_t { Idle, Thinking, Working, NeedsYou, Done, Error, NoTokens };
// O que o bichinho faz na tela.
enum class Mood : uint8_t { Idle, Think, Type, Alert, Party, Error, Tired, Sleep };

struct Action {
  std::string text;
  int64_t at = 0;
  bool ok = true;
};

struct Session {
  std::string id, name, project, statusText, lastMessage, pendingTitle, pendingDetail;
  std::string agent = "claude", agentName = "Claude Code";  // qual IA
  uint32_t color = 0x35C9B8;
  Status status = Status::Idle;
  int64_t statusSince = 0, startedAt = 0;
  int subagents = 0;
  bool hasPending = false;
  bool online = true;  // o computador dela está no ar
  std::string host;    // vazio com um computador só
  std::vector<Action> actions;  // da mais antiga para a mais recente
};

struct Snapshot {
  std::string name;  // do computador
  std::vector<Session> sessions;
  int64_t serverTime = 0, rev = -1;
};

// Só mexe em `out` se o JSON for um snapshot válido.
bool parseSnapshot(const char *json, size_t len, Snapshot &out,
                   ArduinoJson::Allocator *alloc = nullptr);
Mood moodOf(const Session &s, int64_t now);
// Sessão que merece o rodapé, ou -1.
int headline(const Snapshot &s);

}  // namespace core
