#include "text.h"

namespace core {

uint32_t nextCodepoint(const std::string &s, size_t &i) {
  const uint8_t b = s[i++];
  if (b < 0x80) return b;
  int extra = b >= 0xF0 && b < 0xF8 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
  if (!extra) return 0;
  uint32_t cp = b & (0x3F >> extra);
  while (extra--) {
    if (i >= s.size() || ((uint8_t)s[i] & 0xC0) != 0x80) return 0;
    cp = (cp << 6) | (s[i++] & 0x3F);
  }
  return cp;
}

size_t length(const std::string &s) {
  size_t n = 0;
  for (size_t i = 0; i < s.size(); n++) nextCodepoint(s, i);
  return n;
}

// Faixas presentes na fonte gerada por tools/make_font.py.
static bool drawable(uint32_t cp) {
  return (cp > 0x20 && cp < 0x7F) || (cp > 0xA0 && cp < 0x180 && cp != 0xAD) || (cp >= 0x2010 && cp <= 0x2026) ||
         (cp >= 0x2190 && cp <= 0x2193) || (cp >= 0x2500 && cp <= 0x259F) || cp == 0x25CF || cp == 0x276F ||
         cp == 0x2713 || cp == 0x2717;
}

std::string clean(const std::string &s) {
  std::string out;
  bool space = false;
  for (size_t i = 0; i < s.size();) {
    const size_t start = i;
    uint32_t cp = nextCodepoint(s, i);
    if (cp == ' ' || cp == '\n' || cp == '\t' || cp == '\r' || cp == 0xA0) {
      space = true;
      continue;
    }
    std::string glyph = s.substr(start, i - start);
    if (cp == 0x21B3) glyph = "└";  // "↳": ação de subagente
    else if (!drawable(cp)) continue;
    if (space && !out.empty()) out += ' ';
    space = false;
    out += glyph;
  }
  return out;
}

static std::string head(const std::string &s, int cols) {
  size_t i = 0;
  while (cols-- > 0 && i < s.size()) nextCodepoint(s, i);
  return s.substr(0, i);
}

std::string fit(const std::string &s, int cols) {
  if (cols <= 0) return "";
  if ((int)length(s) <= cols) return s;
  return head(s, cols - 1) + "…";
}

std::vector<std::string> wrap(const std::string &text, int cols, int maxLines) {
  std::vector<std::string> lines;
  std::string rest = text;
  while (!rest.empty() && cols > 0 && (int)lines.size() < maxLines) {
    if ((int)length(rest) <= cols || (int)lines.size() == maxLines - 1) {
      lines.push_back(fit(rest, cols));
      break;
    }
    std::string line = head(rest, cols);
    size_t cut = line.size();
    if (rest[cut] != ' ') {
      const size_t space = line.rfind(' ');
      if (space != std::string::npos && space > 0) cut = space;
    }
    lines.push_back(rest.substr(0, cut));
    while (cut < rest.size() && rest[cut] == ' ') cut++;
    rest = rest.substr(cut);
  }
  return lines;
}

std::string ago(int64_t ms) {
  const long s = ms < 0 ? 0 : (long)(ms / 1000);
  if (s < 60) return std::to_string(s) + "s";
  if (s < 3600) return std::to_string(s / 60) + "m";
  if (s < 86400) return std::to_string(s / 3600) + "h";
  return std::to_string(s / 86400) + "d";
}

}  // namespace core
