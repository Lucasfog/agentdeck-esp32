#pragma once
#include "app.h"

// Cuida da rede: Wi-Fi, busca e pareamento de computadores, e o estado das sessões de cada um.
namespace link_ {
void begin();
// Copia o estado atual para a interface. Barato quando nada mudou.
void read(ui::View &out);
// Pedido feito pela tela.
void handle(ui::Request request);
}  // namespace link_
