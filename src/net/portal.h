#pragma once
#include <Arduino.h>

// Rede própria e página para escolher o Wi-Fi pelo celular.
namespace portal {
void start(String &ssid, String &pass);
// true quando a pessoa enviou o formulário.
bool poll(String &ssid, String &pass);
int clients();
void stop();
}  // namespace portal
