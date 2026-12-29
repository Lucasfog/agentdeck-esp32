#include "net/link.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>

#include "config.h"
#include "fleet.h"
#include "net/peer.h"
#include "net/portal.h"

namespace {

constexpr uint32_t kPortalIdleMs = 5 * 60000;

struct PsramAllocator : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return ps_malloc(n); }
  void deallocate(void *p) override { free(p); }
  void *reallocate(void *p, size_t n) override { return ps_realloc(p, n); }
} psram;

SemaphoreHandle_t lock;      // protege `shared`, `fleet` e `version`
ui::View shared;
core::Fleet fleet;
uint32_t version = 1;
SemaphoreHandle_t mdnsLock;  // o cliente mDNS guarda uma busca por vez

Preferences prefs;
Peer slots[MAX_COMPUTERS];
volatile bool active[MAX_COMPUTERS] = {false};
TaskHandle_t tasks[MAX_COMPUTERS] = {nullptr};
volatile bool linkUp = false;  // Wi-Fi no ar e livre para os computadores
volatile bool idle = true;     // falso interrompe a espera do pareamento
volatile bool wantSetup = false, wantAdd = false, wantCancel = false, wantForget = false, wantNext = false;

template <typename F>
void update(F f) {
  xSemaphoreTake(lock, portMAX_DELAY);
  f();
  version++;
  xSemaphoreGive(lock);
}

void show(ui::Screen screen, const char *note = "") {
  update([&] {
    shared.screen = screen;
    shared.note = note;
  });
}

int count() {
  int n = 0;
  for (bool a : active) n += a;
  return n;
}

// ---- Computadores guardados ----

String slotKey(int i, const char *field) { return "pc" + String(i) + field; }

void saveSlot(int i) {
  const Peer &p = slots[i];
  prefs.putString(slotKey(i, "host").c_str(), p.host);
  prefs.putUShort(slotKey(i, "port").c_str(), p.port);
  prefs.putString(slotKey(i, "name").c_str(), p.name);
  prefs.putBytes(slotKey(i, "pin").c_str(), p.pin, sizeof(p.pin));
  prefs.putString(slotKey(i, "token").c_str(), p.token);
}

bool loadSlot(int i) {
  Peer &p = slots[i];
  p.token = prefs.getString(slotKey(i, "token").c_str(), "");
  p.host = prefs.getString(slotKey(i, "host").c_str(), "");
  p.port = prefs.getUShort(slotKey(i, "port").c_str(), 0);
  p.name = prefs.getString(slotKey(i, "name").c_str(), "");
  p.paired = p.token.length() && prefs.getBytes(slotKey(i, "pin").c_str(), p.pin, sizeof(p.pin)) == sizeof(p.pin);
  return p.paired;
}

// A versão 1.0 guardava um computador só, com outras chaves.
void migrate() {
  Peer &p = slots[0];
  p.token = prefs.getString("bridgeToken", "");
  if (!p.token.length()) return;
  p.host = prefs.getString("host", "");
  p.port = prefs.getUShort("port", 0);
  if (prefs.getBytes("bridgePin", p.pin, sizeof(p.pin)) == sizeof(p.pin)) saveSlot(0);
  for (const char *k : {"host", "port", "bridgeToken", "bridgePin"}) prefs.remove(k);
}

void forgetSlot(int i) {
  for (const char *f : {"token", "pin", "host", "port", "name"}) prefs.remove(slotKey(i, f).c_str());
  const std::string key = slots[i].fingerprint().c_str();
  active[i] = false;
  update([&] { fleet.remove(key); });
}

// ---- Busca na rede ----

// Acha o computador com este certificado, mesmo que o IP tenha mudado.
bool locate(Peer &p) {
  const String wanted = p.fingerprint();
  bool found = false;
  xSemaphoreTake(mdnsLock, portMAX_DELAY);
  const int n = MDNS.queryService("agentdeck-esp32", "tcp");
  for (int i = 0; i < n && !found; i++) {
    if (!MDNS.txt(i, "fp").equalsIgnoreCase(wanted) || !(uint32_t)MDNS.IP(i)) continue;
    p.host = MDNS.IP(i).toString();
    p.port = MDNS.port(i);
    found = true;
  }
  xSemaphoreGive(mdnsLock);
  return found;
}

// Acha um computador ainda não pareado; `turn` escolhe entre vários. Devolve quantos há.
int findNew(Peer &p, int turn) {
  struct Found {
    String host;
    uint16_t port;
  } found[8];
  int total = 0;
  xSemaphoreTake(mdnsLock, portMAX_DELAY);
  const int n = MDNS.queryService("agentdeck-esp32", "tcp");
  for (int i = 0; i < n && total < 8; i++) {
    const String fp = MDNS.txt(i, "fp");
    bool known = !(uint32_t)MDNS.IP(i);
    for (int k = 0; k < MAX_COMPUTERS; k++) known |= active[k] && slots[k].fingerprint().equalsIgnoreCase(fp);
    if (!known) found[total++] = {MDNS.IP(i).toString(), MDNS.port(i)};
  }
  xSemaphoreGive(mdnsLock);
  if (total) {
    p.host = found[turn % total].host;
    p.port = found[turn % total].port;
  }
  return total;
}

// ---- Uma tarefa por computador ----

void follow(int i) {
  Peer &p = slots[i];
  const std::string key = p.fingerprint().c_str();
  int64_t rev = -1;
  int failures = 0;
  while (active[i]) {
    if (!linkUp) {
      p.close();
      update([&] { fleet.lost(key, millis()); });
      while (active[i] && !linkUp) delay(100);
      continue;
    }
    // Conexão nova pede o estado inteiro na hora; depois, só quando mudar.
    String path = "/v1/snapshot";
    if (p.connected() && rev >= 0) path += "?after=" + String((long long)rev) + "&wait=20";
    const int status = p.request("GET", path, "", 30000, linkUp);
    if (!active[i]) break;
    if (status == 200) {
      core::Snapshot snap;
      if (core::parseSnapshot(p.body(), p.length(), snap, &psram)) {
        rev = snap.rev;
        failures = 0;
        if (snap.name.length() && p.name != snap.name.c_str()) {
          p.name = snap.name.c_str();
          prefs.putString(slotKey(i, "name").c_str(), p.name);
        }
        update([&] { fleet.received(key, std::move(snap), millis()); });
      }
      delay(300);  // junta rajadas de mudanças num pedido só
      continue;
    }
    if (status == 401) {
      Serial.printf("[ponte] acesso revogado por %s\n", p.name.c_str());
      forgetSlot(i);
      break;
    }
    // Uma queda isolada é comum (ponte reiniciando); a segunda já conta como fora do ar.
    if (++failures >= 2) {
      update([&] { fleet.lost(key, millis()); });
      const String before = p.host + p.port;
      if (linkUp && locate(p) && before != p.host + p.port) saveSlot(i);
    }
    for (int k = 0; k < 20 && linkUp && active[i]; k++) delay(100);
  }
  p.close();
  p.paired = false;
}

void followTask(void *arg) {
  const int i = (int)(intptr_t)arg;
  follow(i);
  tasks[i] = nullptr;
  vTaskDelete(nullptr);
}

bool startSlot(int i) {
  Peer &p = slots[i];
  update([&] { fleet.add(p.fingerprint().c_str(), p.name.length() ? p.name.c_str() : p.host.c_str()); });
  active[i] = true;
  if (xTaskCreatePinnedToCore(followTask, "ponte", 12288, (void *)(intptr_t)i, 1, &tasks[i], 0) == pdPASS) return true;
  active[i] = false;
  return false;
}

// ---- Wi-Fi ----

void runPortal() {
  wantSetup = wantCancel = false;
  linkUp = false;
  delay(300);  // deixa as tarefas largarem as conexões
  String apSsid, apPass, ssid, pass;
  const bool known = prefs.getString("ssid", "").length();
  portal::start(apSsid, apPass);
  update([&] {
    shared.screen = ui::Screen::Setup;
    shared.apSsid = apSsid.c_str();
    shared.apPass = apPass.c_str();
    shared.note = known ? "toque para cancelar" : "";
  });
  Serial.println("[wifi] portal aberto");
  uint32_t quiet = millis();
  while (!portal::poll(ssid, pass)) {
    if (portal::clients()) quiet = millis();
    // Com uma rede salva, não fica preso aqui: ela pode só ter caído por um tempo.
    if (known && (wantCancel || millis() - quiet > kPortalIdleMs)) break;
    delay(5);
  }
  if (ssid.length()) {
    delay(600);  // dá tempo de a página de confirmação chegar ao celular
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
  }
  portal::stop();
  wantSetup = wantCancel = false;
  show(ui::Screen::Connecting);
}

bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    linkUp = true;
    return true;
  }
  linkUp = false;
  const String ssid = prefs.getString("ssid", "");
  if (!ssid.length()) {
    runPortal();
    return false;
  }
  update([&] {
    // No meio do uso, a grade continua na tela (dormindo) em vez de piscar para "conectando".
    if (shared.screen != ui::Screen::Live) shared.screen = ui::Screen::Connecting;
    shared.wifi = ssid.c_str();
    shared.note = "";
  });
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(), prefs.getString("pass", "").c_str());
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000 && !wantSetup) delay(100);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[wifi] conectado, %d dBm\n", WiFi.RSSI());
    xSemaphoreTake(mdnsLock, portMAX_DELAY);
    MDNS.end();
    MDNS.begin("agentdeck-esp32");
    xSemaphoreGive(mdnsLock);
    linkUp = true;
    return true;
  }
  static int failures = 0;
  if (!wantSetup && ++failures % 3 == 0) runPortal();  // senha trocada ou outra casa
  return false;
}

// ---- Pareamento ----

bool interrupted() { return wantSetup || wantCancel || wantNext || wantForget; }

// Uma tentativa de parear. Devolve true quando um computador entrou.
bool pair(int slot, int &turn) {
  static Peer candidate;
  candidate.close();
  candidate.paired = false;
  const bool more = count() > 0;
  const int found = findNew(candidate, turn);
  if (!found) {
    show(ui::Screen::Searching, more ? "nenhum computador novo ainda · toque para cancelar" : "");
    for (int i = 0; i < 20 && !interrupted(); i++) delay(100);
    return false;
  }
  int status = candidate.request("POST", "/v1/pair", "{\"deviceName\":\"Agentdeck\"}", 8000, idle);
  JsonDocument doc;
  if (status != 200 || deserializeJson(doc, candidate.body(), candidate.length())) {
    show(ui::Screen::Searching, status == 429 ? "muitos pedidos de pareamento, espere uns minutos" : "o computador não respondeu, tentando de novo");
    turn++;
    for (int i = 0; i < (status == 429 ? 600 : 30) && !interrupted(); i++) delay(100);
    return false;
  }
  const String id = doc["requestId"] | "";
  const std::string code = doc["code"] | "";
  candidate.name = doc["name"] | candidate.host.c_str();
  char cert[16];
  snprintf(cert, sizeof(cert), "%02X:%02X:%02X:%02X", candidate.pin[0], candidate.pin[1], candidate.pin[2], candidate.pin[3]);
  uint8_t first[32];
  memcpy(first, candidate.pin, sizeof(first));
  update([&] {
    shared.screen = ui::Screen::Pairing;
    shared.code = code;
    shared.cert = cert;
    shared.pairName = candidate.name.c_str();
    shared.canCancel = more;
    shared.canSwitch = found > 1;
    shared.note = "";
  });
  Serial.println("[ponte] esperando o `./agentdeck pair`");

  int failures = 0;
  while (!interrupted() && WiFi.status() == WL_CONNECTED && failures < 5) {
    status = candidate.request("GET", "/v1/pair/" + id + "?wait=20", "", 28000, idle);
    if (memcmp(first, candidate.pin, sizeof(first)) != 0) return false;  // outro certificado no meio do caminho
    if (status == 0) {
      failures++;
      for (int i = 0; i < 10 && !interrupted(); i++) delay(100);
      continue;
    }
    failures = 0;
    if (status != 200 || deserializeJson(doc, candidate.body(), candidate.length())) return false;
    const char *state = doc["state"] | "";
    if (!strcmp(state, "pending")) continue;
    if (strcmp(state, "approved") != 0) {
      show(ui::Screen::Pairing, !strcmp(state, "denied") ? "pedido recusado no computador" : "o código expirou, gerando outro");
      for (int i = 0; i < 30 && !interrupted(); i++) delay(100);
      return false;
    }
    candidate.close();
    Peer &p = slots[slot];
    p.host = candidate.host;
    p.port = candidate.port;
    p.name = candidate.name;
    p.token = doc["token"] | "";
    memcpy(p.pin, candidate.pin, sizeof(p.pin));
    p.paired = p.token.length() > 0;
    if (!p.paired) return false;
    saveSlot(slot);
    Serial.printf("[ponte] pareado com %s\n", p.name.c_str());
    return startSlot(slot);
  }
  return false;
}

// Vaga livre de verdade: a tarefa anterior já terminou de usar a conexão.
int freeSlot() {
  for (int i = 0; i < MAX_COMPUTERS; i++)
    if (!active[i] && !tasks[i]) return i;
  return -1;
}

void controlTask(void *) {
  int turn = 0;
  bool adding = false;
  for (;;) {
    idle = true;
    if (wantForget) {
      wantForget = false;
      for (int i = 0; i < MAX_COMPUTERS; i++)
        if (active[i]) forgetSlot(i);
      adding = false;
    }
    if (wantSetup) runPortal();
    if (!ensureWifi()) continue;
    if (wantNext) {
      wantNext = false;
      turn++;
    }
    if (wantAdd) {
      wantAdd = wantCancel = false;
      adding = true;
      show(ui::Screen::Searching, "toque para cancelar");
    }
    if (wantCancel) {
      wantCancel = false;
      adding = false;
    }
    const int slot = freeSlot();
    if ((adding || !count()) && slot >= 0) {
      if (!adding && !count()) show(ui::Screen::Searching);
      if (pair(slot, turn)) adding = false;
      continue;
    }
    adding = false;
    update([&] {
      const ui::Screen next = fleet.ready() ? ui::Screen::Live : ui::Screen::Searching;
      if (shared.screen != next) shared.note = "";
      shared.screen = next;
    });
    delay(100);
  }
}

}  // namespace

namespace link_ {

void begin() {
  lock = xSemaphoreCreateMutex();
  mdnsLock = xSemaphoreCreateMutex();
  prefs.begin("agentdeck-esp32", false);
  WiFi.persistent(false);
  setenv("TZ", DECK_TZ, 1);
  tzset();
  migrate();
  for (int i = 0; i < MAX_COMPUTERS; i++)
    if (loadSlot(i)) startSlot(i);
  xTaskCreatePinnedToCore(controlTask, "rede", 12288, nullptr, 1, nullptr, 0);
}

void read(ui::View &out) {
  static uint32_t seen = 0, refreshed = 0;
  const uint32_t up = millis();
  xSemaphoreTake(lock, portMAX_DELAY);
  // Uma vez por segundo mesmo sem novidade: sessões de um computador desligado saem com o tempo.
  if (seen != version || up - refreshed > 1000) {
    out = shared;
    out.snap.sessions = fleet.sessions(up);
    out.computers = fleet.computers();
    out.online = fleet.online();
    seen = version;
    refreshed = up;
  }
  const int64_t wall = fleet.wallClock(up);
  xSemaphoreGive(lock);
  out.now = up;
  if (!wall) return;
  const time_t secs = wall / 1000;
  struct tm tm;
  localtime_r(&secs, &tm);
  char text[8];
  strftime(text, sizeof(text), "%H:%M", &tm);
  out.clock = text;
}

void handle(ui::Request request) {
  switch (request) {
    case ui::Request::None: return;
    case ui::Request::AddComputer: wantAdd = true; break;
    case ui::Request::SetupWifi: wantSetup = true; break;
    case ui::Request::ForgetAll: wantForget = true; break;
    case ui::Request::Cancel: wantCancel = true; break;
    case ui::Request::NextComputer: wantNext = true; break;
  }
  idle = false;
}

}  // namespace link_
