#include "hw/touch.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace touch {

bool begin() { return Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, 400000); }

bool read(int *x, int *y) {
  static const uint8_t cmd[8] = {0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00, 0x00, 0x08};
  uint8_t b[8] = {0};
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(cmd, sizeof(cmd));
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)sizeof(b)) < sizeof(b)) return false;
  for (uint8_t &v : b) v = Wire.read();
  if (b[1] == 0 || b[1] > 5) return false;
  const int rawX = (b[2] & 0x0F) << 8 | b[3], rawY = (b[4] & 0x0F) << 8 | b[5];
  const int px = constrain(map(rawX, TOUCH_X_MIN, TOUCH_X_MAX, 0, PANEL_W - 1), 0, PANEL_W - 1);
  const int py = constrain(map(rawY, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, PANEL_H - 1), 0, PANEL_H - 1);
  *x = py;
  *y = PANEL_W - 1 - px;
  return true;
}

}  // namespace touch
