#include <Arduino.h>

#include "app.h"
#include "config.h"
#include "hw/display.h"
#include "hw/touch.h"
#include "net/link.h"

namespace {

constexpr uint32_t kBootMs = 2600;
constexpr uint32_t kHoldMs = 4000;

ui::App app;
ui::View view;
uint32_t lastActive = 0, pressedAt = 0;
int pressX = 0, pressY = 0;
bool held = false;
uint32_t frames = 0, renderUs = 0, pushUs = 0, statsAt = 0;

void pollTouch(uint32_t now) {
  int x, y;
  static uint32_t lastSeen = 0;
  if (touch::read(&x, &y)) {
    lastSeen = now;
    if (!pressedAt) {
      pressedAt = now;
      pressX = x;
      pressY = y;
      held = false;
    } else if (!held && now - pressedAt > kHoldMs) {
      held = true;
      app.hold(view, now);
    }
    return;
  }
  // O controlador solta quadros vazios no meio do toque; só vale como solto depois de 80 ms.
  if (!pressedAt || now - lastSeen < 80) return;
  pressedAt = 0;
  const bool wasDim = now - lastActive > DIM_AFTER_MS;
  lastActive = now;
  if (!held && !wasDim) link_::handle(app.tap(pressX, pressY, view, now));  // no escuro, o toque só acende
}

// Console USB: s = captura da tela, i = números, t X Y = toque, m = menu.
void pollConsole(uint32_t now) {
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 's': {
      const uint16_t *fb = display::framebuffer();
      Serial.print("\nSHOT\n");
      for (int i = 0; i < PANEL_W * PANEL_H;) {  // RLE: contagem e cor, 16 bits cada
        uint16_t run[2] = {1, fb[i]};
        while (i + run[0] < PANEL_W * PANEL_H && run[0] < 65535 && fb[i + run[0]] == run[1]) run[0]++;
        Serial.write((const uint8_t *)run, 4);
        i += run[0];
      }
      break;
    }
    case 'i': {
      const uint32_t ms = max<uint32_t>(1, now - statsAt), n = max<uint32_t>(1, frames);
      Serial.printf("agentdeck %s | %.1f fps, desenho %.1f ms, painel %.1f ms | RAM %u (min %u) PSRAM %u | %u sessoes, %u computadores, online %d, tela %d\n",
                    FW_VERSION, frames * 1000.0f / ms, renderUs / 1000.0f / n, pushUs / 1000.0f / n, ESP.getFreeHeap(),
                    ESP.getMinFreeHeap(), ESP.getFreePsram(), (unsigned)view.snap.sessions.size(), (unsigned)view.computers.size(), view.online, (int)view.screen);
      frames = renderUs = pushUs = 0;
      statsAt = now;
      break;
    }
    case 't': {
      const int x = Serial.parseInt(), y = Serial.parseInt();
      link_::handle(app.tap(x, y, view, now));
      break;
    }
    case 'm': app.hold(view, now); break;
    default: break;
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(50);
  if (!display::begin()) {
    Serial.println("[tela] falha ao iniciar o painel");
    return;
  }
  if (!touch::begin()) Serial.println("[toque] sem resposta");
  link_::begin();
}

void loop() {
  static uint32_t next = 0;
  static uint8_t light = 100;
  const uint32_t now = millis();
  if (!display::framebuffer()) return delay(1000);
  if ((int32_t)(now - next) < 0) return delay(1);
  next = now + FRAME_MS;

  link_::read(view);
  pollTouch(now);
  pollConsole(now);

  const bool idle = view.screen == ui::Screen::Live && (!view.online || view.snap.sessions.empty());
  if (!idle) lastActive = now;
  const uint8_t target = now - lastActive > DIM_AFTER_MS ? 12 : 100;
  if (light != target) {
    light += light < target ? min(8, target - light) : -min(2, light - target);
    display::backlight(light);
  }

  const uint32_t t0 = micros();
  ui::Canvas canvas(display::framebuffer());
  if (now < kBootMs) {
    static const ui::View boot;
    app.render(canvas, boot, now);
  } else {
    // A tela inicial do estado compartilhado também é Boot; até a rede decidir, mostra a conexão.
    if (view.screen == ui::Screen::Boot) view.screen = ui::Screen::Connecting;
    app.render(canvas, view, now);
  }
  const uint32_t t1 = micros();
  display::push();
  renderUs += t1 - t0;
  pushUs += micros() - t1;
  frames++;
}
