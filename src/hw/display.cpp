#include "hw/display.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#include "config.h"

namespace {
Arduino_GFX *panel = nullptr;
uint16_t *fb = nullptr;
}  // namespace

namespace display {

bool begin() {
  fb = (uint16_t *)heap_caps_calloc(PANEL_W * PANEL_H, 2, MALLOC_CAP_SPIRAM);
  auto *bus = new Arduino_ESP32QSPI(PIN_TFT_CS, PIN_TFT_SCK, PIN_TFT_D0, PIN_TFT_D1, PIN_TFT_D2, PIN_TFT_D3);
  panel = new Arduino_AXS15231B(bus, GFX_NOT_DEFINED, 0, false, PANEL_W, PANEL_H);
  if (!fb || !panel->begin(QSPI_HZ)) return false;
  push();
  pinMode(PIN_TFT_BL, OUTPUT);
  backlight(100);
  return true;
}

uint16_t *framebuffer() { return fb; }

// Alguns lotes deste painel ignoram janelas parciais, então vai sempre o quadro todo.
void push() { panel->draw16bitRGBBitmap(0, 0, fb, PANEL_W, PANEL_H); }

void backlight(uint8_t percent) { analogWrite(PIN_TFT_BL, percent * 255 / 100); }

}  // namespace display
