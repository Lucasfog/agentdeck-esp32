#include "model.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "text.h"

namespace core {
namespace {

constexpr size_t kMaxActions = 10;
constexpr int kMaxText = 240;
constexpr int64_t kPartyMs = 12000;
constexpr int64_t kSleepMs = 10 * 60000;

std::string str(JsonVariantConst v) {
  const char *s = v | "";
  return fit(clean(s), kMaxText);
}

Status parseStatus(const char *s) {
  if (!strcmp(s, "thinking")) return Status::Thinking;
  if (!strcmp(s, "working")) return Status::Working;
  if (!strcmp(s, "needs_you")) return Status::NeedsYou;
  if (!strcmp(s, "done")) return Status::Done;
  if (!strcmp(s, "error")) return Status::Error;
  if (!strcmp(s, "no_tokens")) return Status::NoTokens;
  return Status::Idle;
}

int urgency(Status s) {
  switch (s) {
    case Status::NeedsYou: return 6;
    case Status::Error: return 5;
    case Status::NoTokens: return 4;
    case Status::Working: return 3;
    case Status::Thinking: return 2;
    case Status::Done: return 1;
    default: return 0;
  }
}

}  // namespace

bool parseSnapshot(const char *json, size_t len, Snapshot &out, ArduinoJson::Allocator *alloc) {
  JsonDocument doc = alloc ? JsonDocument(alloc) : JsonDocument();
  if (deserializeJson(doc, json, len)) return false;
  JsonArrayConst sessions = doc["sessions"];
  if (sessions.isNull() || !doc["rev"].is<int64_t>()) return false;

  Snapshot snap;
  snap.rev = doc["rev"];
  snap.name = str(doc["server"]["name"]);
  snap.serverTime = doc["server"]["time"] | (int64_t)0;
  for (JsonObjectConst o : sessions) {
    Session s;
    s.id = o["id"] | "";
    s.name = str(o["name"]);
    if (o["agent"].is<const char *>()) {  // as pontes antigas só conheciam o Claude Code
      s.agent = str(o["agent"]);
      s.agentName = fit(str(o["agentName"]), 14);
      if (s.agentName.empty()) s.agentName = fit(s.agent, 14);
    }
    s.project = str(o["project"]);
    if (s.project.empty()) s.project = s.name.empty() ? "sessão" : s.name;
    const char *color = o["color"] | "";
    if (color[0] == '#') s.color = strtoul(color + 1, nullptr, 16) & 0xFFFFFF;
    s.status = parseStatus(o["status"] | "idle");
    s.statusText = str(o["statusText"]);
    s.statusSince = o["statusSince"] | (int64_t)0;
    s.startedAt = o["startedAt"] | (int64_t)0;
    s.lastMessage = str(o["lastMessage"]);
    s.subagents = o["subagents"] | 0;
    JsonObjectConst pending = o["pending"];
    s.hasPending = !pending.isNull();
    s.pendingTitle = str(pending["title"]);
    s.pendingDetail = str(pending["detail"]);
    JsonArrayConst actions = o["actions"];
    size_t skip = actions.size() > kMaxActions ? actions.size() - kMaxActions : 0;
    for (JsonObjectConst a : actions) {
      if (skip) {
        skip--;
        continue;
      }
      Action act;
      act.text = str(a["text"]);
      act.at = a["at"] | (int64_t)0;
      act.ok = a["ok"] | true;
      s.actions.push_back(std::move(act));
    }
    snap.sessions.push_back(std::move(s));
  }
  // Ordem de abertura: cada bichinho fica no seu lugar, seja qual for o estado.
  std::stable_sort(snap.sessions.begin(), snap.sessions.end(),
                   [](const Session &a, const Session &b) { return a.startedAt < b.startedAt; });
  out = std::move(snap);
  return true;
}

Mood moodOf(const Session &s, int64_t now) {
  if (!s.online) return Mood::Sleep;
  const int64_t age = now - s.statusSince;
  switch (s.status) {
    case Status::Thinking: return Mood::Think;
    case Status::Working: return Mood::Type;
    case Status::NeedsYou: return Mood::Alert;
    case Status::Error: return Mood::Error;
    case Status::NoTokens: return Mood::Tired;
    case Status::Done:
      if (age < kPartyMs) return Mood::Party;
      break;
    default: break;
  }
  return age > kSleepMs ? Mood::Sleep : Mood::Idle;
}

int headline(const Snapshot &snap) {
  int best = -1;
  for (int i = 0; i < (int)snap.sessions.size(); i++) {
    if (!snap.sessions[i].online) continue;
    if (best < 0) {
      best = i;
      continue;
    }
    const Session &a = snap.sessions[i], &b = snap.sessions[best];
    const int ua = urgency(a.status), ub = urgency(b.status);
    if (ua > ub || (ua == ub && a.statusSince > b.statusSince)) best = i;
  }
  return best;
}

}  // namespace core
