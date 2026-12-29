#pragma once
namespace touch {
bool begin();
bool read(int *x, int *y);  // true com o dedo na tela; coordenadas em paisagem
}  // namespace touch
