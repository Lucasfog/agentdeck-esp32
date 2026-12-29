#pragma once
#include <map>
#include <string>
#include <vector>

#include "model.h"

namespace core {

struct Computer {
  std::string name;
  bool online = false;
};

// Junta as sessões de vários computadores numa lista só. Os horários saem no relógio da placa
// (`uptime`, em ms), porque os relógios dos computadores podem não bater entre si.
class Fleet {
 public:
  void add(const std::string &key, const std::string &name);
  void received(const std::string &key, Snapshot &&snap, int64_t uptime);
  void lost(const std::string &key, int64_t uptime);
  void remove(const std::string &key);
  std::vector<Session> sessions(int64_t uptime);
  std::vector<Computer> computers() const;
  bool online() const;
  bool ready() const { return clock_ != 0; }  // já chegou algum estado
  int64_t wallClock(int64_t uptime) const { return clock_ ? clock_ + uptime : 0; }

 private:
  struct Host {
    std::string key, name;
    std::vector<Session> sessions;
    bool online = false;
    int64_t lostAt = 0;
  };
  Host *find(const std::string &key);
  std::vector<Host> hosts_;
  std::map<std::string, uint32_t> colors_;  // cor de cada sessão, sem repetir entre computadores
  int64_t clock_ = 0;
};

}  // namespace core
