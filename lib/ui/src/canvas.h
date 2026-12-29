#pragma once
#include <cstdint>
#include <string>

namespace ui {

constexpr int W = 480, H = 320;  // paisagem; o painel é retrato (320x480)

constexpr uint16_t rgb(uint32_t c) {
  return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F);
}
uint32_t mix(uint32_t a, uint32_t b, int t);  // t de 0 (a) a 255 (b)

struct Font {
  uint8_t w, h;
  uint16_t count;
  const uint16_t *cps;
  const uint8_t *px;
};
namespace fonts {
extern const Font &small, &body, &bold, &title, &huge;
}

// Desenha em coordenadas de paisagem num framebuffer na orientação nativa do painel, então o
// quadro sai para a tela sem cópia nem rotação. Tudo é recortado nas bordas.
class Canvas {
 public:
  explicit Canvas(uint16_t *fb) : fb_(fb) {}
  void clear(uint32_t color);
  void rect(int x, int y, int w, int h, uint32_t color);
  void pixel(int x, int y, uint32_t color) { rect(x, y, 1, 1, color); }
  void frame(int x, int y, int w, int h, uint32_t color);  // borda de 1 px com cantos redondos, como ╭─╮
  // Devolve o x logo depois do texto.
  int text(int x, int y, const std::string &s, const Font &f, uint32_t color);
  void textCenter(int cx, int y, const std::string &s, const Font &f, uint32_t color);
  void textRight(int right, int y, const std::string &s, const Font &f, uint32_t color);
  // Brilho que corre pelo texto, como o do CLI enquanto pensa.
  int shimmer(int x, int y, const std::string &s, const Font &f, uint32_t color, uint32_t t);
  // Roda de oito pontos girando, centrada em (cx, cy).
  void spinner(int cx, int cy, int r, uint32_t color, uint32_t t);
  uint16_t at(int x, int y) const { return fb_[x * H + (H - 1 - y)]; }

 private:
  void glyph(int x, int y, uint32_t cp, const Font &f, uint32_t color);
  void blend(int x, int y, uint32_t color, int a);
  uint16_t *fb_;
};

int width(const std::string &s, const Font &f);

}  // namespace ui
