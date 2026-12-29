#include "fleet.h"

#include <algorithm>

#include "text.h"

namespace core {
namespace {
constexpr int64_t kForgetMs = 10 * 60000;
// As mesmas cores da ponte (bridge/sessions.mjs).
constexpr uint32_t kColors[] = {0xA6D94A, 0x4FB3F6, 0xA98BFA, 0x2FA84F, 0xF47FB6, 0x3FD2C7, 0xF2C94C, 0xD9D4C7};
}  // namespace

Fleet::Host *Fleet::find(const std::string &key) {
  for (Host &h : hosts_)
    if (h.key == key) return &h;
  return nullptr;
}

void Fleet::add(const std::string &key, const std::string &name) {
  if (find(key)) return;
  Host h;
  h.key = key;
  h.name = fit(clean(name), 24);
  hosts_.push_back(std::move(h));
}

void Fleet::received(const std::string &key, Snapshot &&snap, int64_t uptime) {
  Host *h = find(key);
  if (!h) return;
  const int64_t offset = snap.serverTime - uptime;
  if (!clock_ || h == &hosts_.front() || !hosts_.front().online) clock_ = offset;
  if (!snap.name.empty()) h->name = fit(snap.name, 24);
  h->online = true;
  h->sessions = std::move(snap.sessions);
  for (Session &s : h->sessions) {
    s.id = key + "/" + s.id;
    s.statusSince -= offset;
    s.startedAt -= offset;
    for (Action &a : s.actions) a.at -= offset;
  }
}

void Fleet::lost(const std::string &key, int64_t uptime) {
  Host *h = find(key);
  if (!h || !h->online) return;
  h->online = false;
  h->lostAt = uptime;
}

void Fleet::remove(const std::string &key) {
  hosts_.erase(std::remove_if(hosts_.begin(), hosts_.end(), [&](const Host &h) { return h.key == key; }), hosts_.end());
}

bool Fleet::online() const {
  return std::any_of(hosts_.begin(), hosts_.end(), [](const Host &h) { return h.online; });
}

std::vector<Computer> Fleet::computers() const {
  std::vector<Computer> out;
  for (const Host &h : hosts_) out.push_back({h.name, h.online});
  return out;
}

std::vector<Session> Fleet::sessions(int64_t uptime) {
  std::vector<Session> out;
  const bool any = online();
  for (const Host &h : hosts_) {
    // Um computador desligado há um tempo não ocupa a tela se outro está no ar.
    if (!h.online && any && uptime - h.lostAt > kForgetMs) continue;
    for (Session s : h.sessions) {
      s.online = h.online;
      if (hosts_.size() > 1) s.host = h.name;
      out.push_back(std::move(s));
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Session &a, const Session &b) { return a.startedAt < b.startedAt; });

  // Cada ponte escolhe cores sem saber das outras. Quem chegou antes mantém a sua.
  std::map<std::string, uint32_t> kept;
  std::map<uint32_t, int> used;
  for (const Session &s : out) {
    auto it = colors_.find(s.id);
    if (it == colors_.end()) continue;
    kept.insert(*it);
    used[it->second]++;
  }
  for (Session &s : out) {
    auto it = kept.find(s.id);
    if (it == kept.end()) {
      uint32_t color = s.color;
      if (used[color])
        for (uint32_t c : kColors)
          if (used[c] < used[color]) color = c;
      used[color]++;
      it = kept.emplace(s.id, color).first;
    }
    s.color = it->second;
  }
  colors_ = std::move(kept);
  return out;
}

}  // namespace core
