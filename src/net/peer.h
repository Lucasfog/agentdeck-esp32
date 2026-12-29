#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>

// Conexão TLS com a ponte de um computador.
class Peer {
 public:
  String host, token, name;
  uint16_t port = 0;
  uint8_t pin[32] = {0};
  bool paired = false;

  // Só devolve true com o certificado conferido: o token nunca sai antes disso. Sem par ainda,
  // guarda o certificado visto, que a pessoa confirma pelo código.
  bool connect();
  bool connected() { return tls_.connected(); }
  void close() { tls_.stop(); }
  // Devolve o status HTTP, ou 0 se a conexão falhou. Desiste assim que `go` ficar falso.
  int request(const char *method, const String &path, const String &payload, uint32_t timeoutMs, const volatile bool &go);
  const char *body() const { return data_; }
  size_t length() const { return len_; }
  // Começo do fingerprint, como no anúncio da rede.
  String fingerprint() const;

 private:
  bool append(const char *p, size_t n);
  WiFiClientSecure tls_;
  char *data_ = nullptr;  // na PSRAM, reaproveitado entre pedidos
  size_t len_ = 0, cap_ = 0;
};
