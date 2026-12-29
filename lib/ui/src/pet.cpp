#include "pet.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "palette.h"

namespace ui {
using core::Mood;

namespace {
int wave(uint32_t t, int period, int amp) {
  return (int)std::lround(amp * std::sin(t * 6.2831853f / period));
}
uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x45d9f3bu;
  return x ^ (x >> 16);
}

// Corpo, pernas e enfeites de cada espécie, na mesma caixa de 18x10 unidades. (x, top) é o canto
// da caixa e o topo do corpo; `bottom` é onde as pernas começam.
void drawBody(Canvas &c, Species kind, int x, int top, int bottom, int legH, int u, uint32_t body, Mood mood, uint32_t t) {
  const uint32_t light = mix(body, 0xFFFFFF, 90), dark = mix(body, 0x000000, 80);
  const bool still = mood == Mood::Sleep || mood == Mood::Tired;
  auto box = [&](int bx, int by, int bw, int bh, uint32_t color) { c.rect(x + bx * u, top + by * u, bw * u, bh * u, color); };
  auto legs = [&](std::initializer_list<int> at, int w, uint32_t color) {
    int i = 0;
    for (int lx : at) {
      const bool step = mood == Mood::Party && ((t / 130 + i++) % 2);
      c.rect(x + lx * u, bottom, w * u, legH - (step ? u : 0), color);
    }
  };
  switch (kind) {
    case Species::Bunny: {  // orelhas compridas que balançam (e caem no sono), barriga clara e dois pés
      const bool droop = still || mood == Mood::Error;
      const uint32_t inner = mix(body, 0xF7A8C4, 170);
      legs({5, 10}, 3, light);
      box(4, 0, 10, 1, body);
      box(3, 1, 12, 6, body);
      box(4, 7, 10, 1, body);
      box(6, 5, 6, 3, light);
      for (int side : {0, 1}) {
        if (droop) {  // dobradas para os lados
          box(side ? 12 : 3, -1, 3, 1, body);
          box(side ? 15 : 1, -1, 2, 4, body);
          box(side ? 15 : 2, 0, 1, 3, inner);
          continue;
        }
        const int tip = (t / 700 + side) % 3 == 0 ? (side ? 1 : -1) : 0;
        box(side ? 11 : 4, -2, 3, 2, body);
        box((side ? 11 : 4) + tip, -4, 3, 2, body);
        box(side ? 12 : 5, -2, 1, 2, inner);
        box((side ? 12 : 5) + tip, -3, 1, 1, inner);
      }
      c.rect(x + 8 * u + u / 2, top + 4 * u, u, u, 0xF47FB6);
      break;
    }
    case Species::Robot: {  // visor escuro e antena que pisca enquanto trabalha
      legs({4, 11}, 3, dark);
      box(3, 0, 12, 8, body);
      box(4, 1, 10, 4, 0xE3E9EC);
      box(6, 6, 6, 1, dark);
      const bool on = (mood == Mood::Type || mood == Mood::Think) && (t / 300) % 2;
      c.rect(x + 8 * u + u / 2, top - u, u, u, dark);
      box(8, -2, 2, 1, on ? pal::yellow : still ? dark : light);
      break;
    }
    case Species::Chick:  // cantos arredondados, topete e bico
      legs({6, 11}, 1, pal::yellow);
      box(4, 0, 10, 8, body);
      box(3, 1, 12, 6, body);
      box(5, 6, 8, 2, light);
      box(8, -1, 1, 1, body);
      box(9, -2, 1, 2, body);
      box(8, 4, 2, 1, pal::yellow);
      break;
    case Species::Cat:  // orelhas, focinho e rabo que balança
      legs({4, 6, 11, 13}, 1, body);
      box(3, 0, 12, 8, body);
      for (int side : {0, 1}) {
        box(side ? 12 : 3, -1, 3, 1, body);
        box(side ? 14 : 3, -2, 1, 1, body);
        box(side ? 13 : 4, -1, 1, 1, light);
      }
      box(7, 4, 4, 2, light);
      c.rect(x + 8 * u + u / 2, top + 4 * u, u, u, dark);
      box(15, 7, 2, 1, body);
      box(!still && (t / 600) % 2 ? 17 : 16, 6, 1, 1, body);
      break;
    case Species::Alien:  // cabeça que afina para baixo, duas antenas e três pernas
      legs({5, 8, 12}, 1, body);
      box(3, 0, 12, 5, body);
      box(4, 5, 10, 2, body);
      box(5, 7, 8, 1, body);
      for (int side : {0, 1}) {
        const int sway = !still && (t / 450 + side) % 2 ? 1 : 0;
        box(side ? 12 : 5, -1, 1, 1, body);
        box((side ? 12 : 5) + (side ? sway : -sway), -2, 1, 1, light);
      }
      break;
    case Species::Jelly: {  // cúpula com pintas e tentáculos que ondulam
      box(6, 0, 6, 1, body);
      box(4, 1, 10, 1, body);
      box(3, 2, 12, 5, body);
      box(7, 1, 1, 1, light);
      box(10, 1, 1, 1, light);
      for (int i = 0; i < 6; i++) {
        const int wave = !still && (t / 260 + i) % 2 ? u : 0;
        c.rect(x + (3 + i * 2) * u + u / 2, top + 7 * u, u, std::max(u, bottom + legH - top - 7 * u - wave), i % 2 ? light : body);
      }
      break;
    }
  }
}
}  // namespace

Species speciesOf(const std::string &agent) {
  if (agent == "claude") return Species::Bunny;
  if (agent == "gemini") return Species::Chick;
  if (agent == "cursor") return Species::Cat;
  if (agent == "grok") return Species::Alien;
  if (agent == "windsurf") return Species::Jelly;
  return Species::Robot;  // codex, e as que vierem depois
}

// Parte comum a todas as espécies: movimento, braços, olhos e adereços de cada estado.
void drawPet(Canvas &c, int cx, int floor, int u, Mood mood, uint32_t color, uint32_t t, uint32_t seed, Species kind) {
  t += hash(seed) % 5000;
  const uint32_t ink = 0x1A1917;
  int dx = 0, lift = 0, squash = 0;  // em pixels
  int armL = 0, armR = 0;            // em unidades; positivo = para cima
  int look = 0, lookY = 0;
  bool closed = t % 3700 < 130;
  uint32_t body = color;

  switch (mood) {
    case Mood::Idle:
      squash = (t / 900) % 2 ? u / 2 : 0;
      look = (t / 2600) % 4 == 1 ? 1 : (t / 2600) % 4 == 3 ? -1 : 0;
      break;
    case Mood::Think:
      squash = (t / 500) % 2 ? u / 2 : 0;
      look = (t / 1400) % 2 ? 1 : -1;
      lookY = -1;
      break;
    case Mood::Type:
      armL = (t / 110) % 2 ? 1 : 0;
      armR = 1 - armL;
      look = (t / 700) % 3 - 1;
      squash = (t / 220) % 2 ? u / 3 : 0;
      break;
    case Mood::Alert: {
      const uint32_t p = t % 900;
      if (p < 450) lift = (int)(u * 3 * std::sin(p * 3.1415926f / 450));
      else if (p < 540) squash = u;
      armL = armR = 3;
      closed = false;
      break;
    }
    case Mood::Party: {
      const uint32_t p = t % 520;
      lift = (int)(u * 2 * std::sin(p * 3.1415926f / 520));
      armL = (t / 260) % 2 ? 4 : 1;
      armR = 5 - armL;
      dx = wave(t, 1040, u);
      break;
    }
    case Mood::Error:
      dx = t % 1600 < 420 ? ((t / 60) % 2 ? u / 2 + 1 : -u / 2 - 1) : 0;
      armL = armR = -1;
      body = mix(color, pal::red, 90);
      break;
    case Mood::Tired:
      squash = u;
      armL = armR = -1;
      body = mix(color, pal::bg, 90);
      break;
    case Mood::Sleep:
      squash = u + wave(t, 3600, u / 2);
      armL = armR = -1;
      closed = true;
      body = mix(color, pal::bg, 120);
      break;
  }

  const int x = cx - 9 * u + dx;
  const int feet = floor - lift;
  const int legH = 2 * u - squash;
  const int bodyBottom = feet - (legH > 0 ? legH : 0);
  const int top = bodyBottom - 8 * u;

  // sombra
  const int sw = 12 * u - lift;
  c.rect(cx + dx - sw / 2, floor + u / 2, sw, u > 3 ? u / 2 : 1, mix(pal::bg, 0xFFFFFF, 22));

  drawBody(c, kind, x, top, bodyBottom, legH, u, body, mood, t);
  c.rect(x + u, top + (4 - armL) * u, 2 * u, 2 * u, body);
  c.rect(x + 15 * u, top + (4 - armR) * u, 2 * u, 2 * u, body);

  // olhos
  for (int side = 0; side < 2; side++) {
    const int ex = x + (side ? 12 : 5) * u + look * u / 2, ey = top + 2 * u + lookY * u / 2;
    const int half = u / 2 ? u / 2 : 1;
    if (mood == Mood::Error) {  // x x
      for (int k = -1; k <= 1; k++) {
        c.rect(ex + k * half + u / 4, ey + (k + 1) * half, half, half, ink);
        c.rect(ex + k * half + u / 4, ey + (1 - k) * half, half, half, ink);
      }
    } else if (mood == Mood::Party) {  // ^ ^
      c.rect(ex - half, ey + half * 2, half, half, ink);
      c.rect(ex, ey + half, u, half, ink);
      c.rect(ex + u, ey + half * 2, half, half, ink);
    } else if (closed) {
      c.rect(ex - half / 2, ey + u + half / 2, u + half, half, ink);
    } else if (mood == Mood::Tired) {
      c.rect(ex, ey + u, u, u, ink);
    } else {
      c.rect(ex, ey, u, 2 * u, ink);
    }
  }

  // adereços
  const int right = x + 15 * u;
  switch (mood) {
    case Mood::Think: {
      const int k = (t / 350) % 4;
      if (k > 0) c.rect(right + u / 2, top - u, u, u, pal::dim);
      if (k > 1) c.rect(right + 2 * u, top - 2 * u - u / 2, u + u / 3, u + u / 3, pal::dim);
      c.spinner(right + 2 * u, top - 5 * u, 2 * u + 1, pal::accent, t);
      break;
    }
    case Mood::Type: {  // notebook visto por trás
      const int lw = 10 * u, lx = cx + dx - lw / 2, ly = feet - 5 * u;
      c.rect(lx, ly, lw, 4 * u, 0xB9B6AC);
      c.rect(lx + u / 2, ly + u / 2, lw - u, 3 * u, 0x8F8C83);
      c.rect(cx + dx - u / 2, ly + u + u / 2, u, u, 0xE3E9EC);
      c.rect(lx - u, ly + 4 * u, lw + 2 * u, u, 0xD4D1C7);
      for (int i = 0; i < 3; i++) {  // linhas de código subindo
        const int p = (int)((t + i * 500) % 1500);
        const int w = (int)(2 + hash(t / 1500 + i * 7 + (p > (int)(t % 1500) ? 1 : 0)) % 3) * u;
        c.rect(cx - 5 * u + i * 4 * u, top - u - p * 4 * u / 1500, w, u > 4 ? u / 2 : u > 1 ? u / 2 : 1,
               mix(i == 1 ? pal::accent : i ? pal::green : pal::blue, pal::bg, p * 255 / 1500));
      }
      break;
    }
    case Mood::Alert:
      if (t % 900 < 640) {
        c.rect(cx - u, floor - 10 * u - 9 * u, 2 * u, 3 * u + u / 2, pal::yellow);
        c.rect(cx - u, floor - 10 * u - 4 * u - u / 2, 2 * u, u + u / 2, pal::yellow);
      }
      break;
    case Mood::Party:
      for (int i = 0; i < 14; i++) {
        const uint32_t h = hash(seed * 31 + i * 977);
        const int p = (int)((t + h % 1400) % 1400);
        static const uint32_t col[] = {pal::accent, pal::yellow, pal::green, pal::blue, 0xF47FB6};
        c.rect(cx + (int)(h >> 8) % (10 * u) * ((h & 1) ? 1 : -1) + wave(t + h % 900, 700, u),
               floor - 16 * u + p * 16 * u / 1400, u * 2 / 3 + 1, u * 2 / 3 + 1, col[i % 5]);
      }
      break;
    case Mood::Tired: {  // bateria no fim
      const int bx = cx - 3 * u, by = top - 5 * u;
      c.rect(bx, by, 6 * u, 3 * u, pal::dim);
      c.rect(bx + 6 * u, by + u, u / 2 + 1, u, pal::dim);
      c.rect(bx + u / 2, by + u / 2, 5 * u, 2 * u, pal::bg);
      if ((t / 500) % 2) c.rect(bx + u / 2, by + u / 2, u + 1, 2 * u, pal::red);
      break;
    }
    case Mood::Sleep:
      for (int i = 0; i < 2; i++) {
        const int p = (int)((t + i * 1300) % 2600);
        const int s = i ? (u > 2 ? u / 2 : 1) : (u > 3 ? u * 2 / 3 : 1);
        const int zx = right + p * 3 * u / 2600 + i * u, zy = top - p * 5 * u / 2600 - 2 * s;
        const uint32_t zc = mix(pal::text, pal::bg, 60 + p * 190 / 2600);
        c.rect(zx, zy - 2 * s, 4 * s, s, zc);
        c.rect(zx + 2 * s, zy - s, s, s, zc);
        c.rect(zx + s, zy, s, s, zc);
        c.rect(zx, zy + s, 4 * s, s, zc);
      }
      break;
    default: break;
  }
}

}  // namespace ui
