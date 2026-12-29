#include "net/peer.h"

#include "http_reader.h"

namespace {
constexpr size_t kMaxBody = 1024 * 1024;
}

bool Peer::append(const char *p, size_t n) {
  if (len_ + n > kMaxBody) return false;
  if (len_ + n > cap_) {
    const size_t want = max((len_ + n) * 2, (size_t)16384);
    char *grown = (char *)ps_realloc(data_, want);
    if (!grown) return false;
    data_ = grown;
    cap_ = want;
  }
  memcpy(data_ + len_, p, n);
  len_ += n;
  return true;
}

String Peer::fingerprint() const {
  char text[17];
  for (int i = 0; i < 8; i++) snprintf(text + i * 2, 3, "%02x", pin[i]);
  return text;
}

bool Peer::connect() {
  if (tls_.connected()) return true;
  tls_.stop();
  tls_.setInsecure();  // a confiança vem do fingerprint abaixo, não de uma autoridade
  tls_.setHandshakeTimeout(10);
  if (!tls_.connect(host.c_str(), port, 6000)) return false;
  uint8_t seen[32];
  if (!tls_.getFingerprintSHA256(seen)) {
    tls_.stop();
    return false;
  }
  if (!paired) {
    memcpy(pin, seen, sizeof(pin));
  } else if (memcmp(pin, seen, sizeof(pin)) != 0) {
    Serial.println("[ponte] certificado diferente do pareado, conexão recusada");
    tls_.stop();
    return false;
  }
  return true;
}

int Peer::request(const char *method, const String &path, const String &payload, uint32_t timeoutMs, const volatile bool &go) {
  len_ = 0;
  if (!connect()) return 0;
  String head = String(method) + " " + path + " HTTP/1.1\r\nHost: agentdeck\r\nConnection: keep-alive\r\n";
  if (paired) head += "Authorization: Bearer " + token + "\r\n";
  if (payload.length()) head += "Content-Type: application/json\r\nContent-Length: " + String(payload.length()) + "\r\n";
  head += "\r\n" + payload;
  if (tls_.write((const uint8_t *)head.c_str(), head.length()) != head.length()) {
    tls_.stop();
    return 0;
  }
  core::HttpReader reader([this](const char *p, size_t n) { return append(p, n); });
  uint8_t buf[1024];
  uint32_t last = millis();
  while (!reader.done() && !reader.failed()) {
    const int n = tls_.available() > 0 ? tls_.read(buf, sizeof(buf)) : 0;
    if (n > 0) {
      reader.feed((const char *)buf, n);
      last = millis();
    } else if (!tls_.connected() || millis() - last > timeoutMs || !go) {
      break;
    } else {
      delay(8);
    }
  }
  if (!reader.done()) {
    tls_.stop();
    return 0;
  }
  if (!reader.keepAlive()) tls_.stop();
  return reader.status();
}
