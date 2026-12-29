#pragma once
#include <cstdint>
namespace display {
bool begin();
uint16_t *framebuffer();  // 320x480 nativo, na PSRAM
void push();              // manda o quadro inteiro para o painel
void backlight(uint8_t percent);
}  // namespace display
