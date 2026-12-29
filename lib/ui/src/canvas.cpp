#include "canvas.h"

#include <algorithm>
#include <cmath>

#include "palette.h"
#include "text.h"

namespace ui {
namespace data {
#include "font_data.h"
}
namespace fonts {
const Font &small = data::small, &body = data::body, &bold = data::bold, &title = data::title, &huge = data::huge;
}

uint32_t mix(uint32_t a, uint32_t b, int t) {
  t = std::max(0, std::min(255, t));
  uint32_t out = 0;
  for (int s = 0; s <= 16; s += 8) {
    const int ca = (a >> s) & 255, cb = (b >> s) & 255;
    out |= (uint32_t)(ca + (cb - ca) * t / 255) << s;
  }
  return out;
}

int width(const std::string &s, const Font &f) { return (int)core::length(s) * f.w; }

void Canvas::clear(uint32_t color) { std::fill(fb_, fb_ + W * H, rgb(color)); }

void Canvas::rect(int x, int y, int w, int h, uint32_t color) {
  const int x0 = std::max(0, x), x1 = std::min(W, x + w);
  const int y0 = std::max(0, y), y1 = std::min(H, y + h);
  if (y1 <= y0) return;
  const uint16_t c = rgb(color);
  for (int i = x0; i < x1; i++) std::fill(fb_ + i * H + (H - y1), fb_ + i * H + (H - y0), c);
}

void Canvas::blend(int x, int y, uint32_t color, int a) {
  if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
  uint16_t &p = fb_[x * H + (H - 1 - y)];
  const int r = (p >> 11) << 3, g = ((p >> 5) & 63) << 2, b = (p & 31) << 3;
  p = rgb(mix((uint32_t)(r << 16 | g << 8 | b), color, a));
}

void Canvas::frame(int x, int y, int w, int h, uint32_t c) {
  constexpr int r = 7;
  rect(x + r, y, w - 2 * r, 1, c);
  rect(x + r, y + h - 1, w - 2 * r, 1, c);
  rect(x, y + r, 1, h - 2 * r, c);
  rect(x + w - 1, y + r, 1, h - 2 * r, c);
  for (int i = 0; i <= r; i++)
    for (int j = 0; j <= r; j++) {
      const float d = std::fabs(std::sqrt((float)(i * i + j * j)) - r);
      if (d >= 1) continue;
      const int a = (int)(255 * (1 - d));
      const int l = x + r - i, rr = x + w - 1 - r + i, t = y + r - j, b = y + h - 1 - r + j;
      if (!i || !j) continue;  // já coberto pelas retas
      blend(l, t, c, a);
      blend(rr, t, c, a);
      blend(l, b, c, a);
      blend(rr, b, c, a);
    }
}

void Canvas::glyph(int x, int y, uint32_t cp, const Font &f, uint32_t color) {
  if (cp == ' ') return;
  const uint16_t *end = f.cps + f.count;
  const uint16_t *it = std::lower_bound(f.cps, end, cp);
  if (it == end || *it != cp) return;
  const int stride = (f.w + 1) / 2;
  const uint8_t *px = f.px + (size_t)(it - f.cps) * stride * f.h;
  for (int j = 0; j < f.h; j++)
    for (int i = 0; i < f.w; i++) {
      const uint8_t b = px[j * stride + i / 2];
      const int a = (i & 1) ? (b & 15) : (b >> 4);
      if (a) blend(x + i, y + j, color, a * 17);
    }
}

int Canvas::text(int x, int y, const std::string &s, const Font &f, uint32_t color) {
  for (size_t i = 0; i < s.size(); x += f.w) glyph(x, y, core::nextCodepoint(s, i), f, color);
  return x;
}

void Canvas::textCenter(int cx, int y, const std::string &s, const Font &f, uint32_t color) {
  text(cx - width(s, f) / 2, y, s, f, color);
}

void Canvas::textRight(int right, int y, const std::string &s, const Font &f, uint32_t color) {
  text(right - width(s, f), y, s, f, color);
}

int Canvas::shimmer(int x, int y, const std::string &s, const Font &f, uint32_t color, uint32_t t) {
  const int n = (int)core::length(s);
  const int pos = (int)(t / 70) % (n + 14) - 3;
  int k = 0;
  for (size_t i = 0; i < s.size(); x += f.w, k++) {
    const int d = std::abs(k - pos);
    glyph(x, y, core::nextCodepoint(s, i), f, d < 3 ? mix(color, 0xFFFFFF, 150 - d * 50) : color);
  }
  return x;
}

void Canvas::spinner(int cx, int cy, int r, uint32_t color, uint32_t t) {
  const int head = (int)(t / 110) % 8, dot = std::max(2, r / 3);
  for (int i = 0; i < 8; i++) {
    const float ang = i * 0.7853982f - 1.5707963f;
    const int x = cx + (int)std::lround(std::cos(ang) * (r - dot / 2)), y = cy + (int)std::lround(std::sin(ang) * (r - dot / 2));
    const int age = (head - i + 8) % 8;  // 0 é o ponto da frente; os outros vão apagando
    rect(x - dot / 2, y - dot / 2, dot, dot, mix(color, pal::bg, std::min(210, age * 36)));
  }
}

}  // namespace ui
