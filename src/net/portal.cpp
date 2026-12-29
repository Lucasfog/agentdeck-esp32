#include "net/portal.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

namespace {

DNSServer dns;
WebServer *server = nullptr;
String options, newSsid, newPass;
bool sent = false;

String escape(const String &s) {
  String out;
  for (char c : s) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

const char kHead[] = R"(<!doctype html><html lang="pt-BR"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Agentdeck</title><style>
body{background:#0f1417;color:#e3e9ec;font:16px ui-monospace,Menlo,monospace;margin:0;padding:24px;max-width:420px}
h1{font-size:18px}h1:before{content:"◆ ";color:#35c9b8}label{display:block;margin:18px 0 6px;color:#aeb8be}
input,select,button{box-sizing:border-box;width:100%;font:inherit;padding:12px;border-radius:8px;border:1px solid #3f4a52;background:#1a2126;color:inherit}
button{margin-top:22px;background:#35c9b8;color:#0f1417;border:0;font-weight:700}</style><h1>Agentdeck</h1>)";

void page() {
  String html = kHead;
  html += "<form method=post action=/salvar><label for=s>Rede Wi-Fi (2,4 GHz)</label><select id=s name=s>" + options +
          "</select><label for=o>Ou digite o nome da rede</label><input id=o name=o maxlength=32 autocapitalize=none>"
          "<label for=p>Senha</label><input id=p name=p type=password maxlength=63>"
          "<button>Conectar</button></form>";
  server->sendHeader("Cache-Control", "no-store");
  server->send(200, "text/html; charset=utf-8", html);
}

void save() {
  newSsid = server->arg("o").length() ? server->arg("o") : server->arg("s");
  newPass = server->arg("p");
  if (!newSsid.length()) return page();
  server->send(200, "text/html; charset=utf-8", String(kHead) + "<p>Pronto! Pode fechar esta página e olhar para a telinha.</p>");
  sent = true;
}

}  // namespace

namespace portal {

void start(String &ssid, String &pass) {
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);
  options = "";
  const int n = WiFi.scanNetworks(false, false, false, 200);
  for (int i = 0; i < n; i++) {
    const String name = escape(WiFi.SSID(i));
    const String option = "<option value=\"" + name + "\">" + name + "</option>";
    if (name.length() && options.indexOf(option) < 0) options += option;
  }
  WiFi.scanDelete();

  // Sem caracteres que se confundem na tela (0/o, 1/l).
  static const char kAlphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";
  pass = "";
  for (int i = 0; i < 10; i++) pass += kAlphabet[esp_random() % (sizeof(kAlphabet) - 1)];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char name[20];
  snprintf(name, sizeof(name), "Agentdeck-%02X%02X", mac[4], mac[5]);
  ssid = name;
  WiFi.softAP(name, pass.c_str());

  sent = false;
  server = new WebServer(80);
  server->on("/salvar", HTTP_POST, save);
  server->onNotFound([] {  // qualquer endereço cai na página, o que faz o celular abri-la sozinho
    if (server->uri() == "/") return page();
    server->sendHeader("Location", "http://192.168.4.1/");
    server->send(302, "text/plain", "");
  });
  server->begin();
  dns.start(53, "*", WiFi.softAPIP());
}

bool poll(String &ssid, String &pass) {
  dns.processNextRequest();
  server->handleClient();
  if (!sent) return false;
  ssid = newSsid;
  pass = newPass;
  newPass = "";
  return true;
}

int clients() { return WiFi.softAPgetStationNum(); }

void stop() {
  dns.stop();
  server->stop();
  delete server;
  server = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
}

}  // namespace portal
