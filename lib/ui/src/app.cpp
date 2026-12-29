#include "app.h"

#include <algorithm>

#include "palette.h"
#include "pet.h"
#include "text.h"

extern "C" {
#include "qrcode.h"
}

namespace ui {
using core::Mood;
using core::Session;
using core::Status;

namespace {

constexpr int kPerPage = 6;
constexpr uint32_t kPageMs = 9000, kDetailMs = 45000, kBornMs = 520;
constexpr int kDivider = 266;
constexpr uint32_t kMenuMs = 20000;
constexpr int kMenuTop = 32, kMenuRow = 52;
constexpr size_t kMaxComputers = 3;

uint32_t seedOf(const std::string &id) {
  uint32_t h = 2166136261u;
  for (unsigned char ch : id) h = (h ^ ch) * 16777619u;
  return h;
}

struct Look {
  uint32_t color;
  bool busy;
};
Look lookOf(Mood m) {
  switch (m) {
    case Mood::Think:
    case Mood::Type: return {pal::accent, true};
    case Mood::Alert: return {pal::yellow, false};
    case Mood::Party: return {pal::green, false};
    case Mood::Error:
    case Mood::Tired: return {pal::red, false};
    default: return {pal::dim, false};
  }
}

std::string statusLine(const Session &s, Mood m) {
  if (!s.online) return "sem conexão";
  if (m == Mood::Sleep) return "dormindo";
  if (!s.statusText.empty()) return s.statusText;
  switch (m) {
    case Mood::Think: return "Pensando…";
    case Mood::Type: return "Trabalhando…";
    case Mood::Alert: return "Precisa de você";
    case Mood::Party: return "Pronto!";
    case Mood::Error: return "Deu erro";
    case Mood::Tired: return "Sem tokens";
    default: return "parado";
  }
}

// Moldura com título encaixado na borda, como a caixa de boas-vindas do CLI.
void shell(Canvas &c, const std::string &title, const std::string &right, uint32_t border, uint32_t t, bool spin) {
  c.frame(3, 10, W - 6, H - 13, border);
  c.rect(16, 4, width(title, fonts::bold) + 32, 14, pal::bg);
  c.spinner(27, 11, 6, pal::accent, spin ? t : 600);
  c.text(38, 2, title, fonts::bold, pal::text);
  if (!right.empty()) {
    const int w = width(right, fonts::body);
    c.rect(W - 32 - w, 4, w + 16, 14, pal::bg);
    c.text(W - 24 - w, 2, right, fonts::body, pal::soft);
  }
}

bool mixed(const View &v) {
  for (const Session &s : v.snap.sessions)
    if (s.agent != v.snap.sessions[0].agent) return true;
  return false;
}

}  // namespace

int App::pages(const View &v) const { return std::max(1, ((int)v.snap.sessions.size() + kPerPage - 1) / kPerPage); }

void App::render(Canvas &c, const View &v, uint32_t t) {
  c.clear(pal::bg);
  if (menu_ && (v.screen == Screen::Setup || t - menuAt_ > kMenuMs)) menu_ = false;
  if (menu_) {
    menu(c, v, t);
    return;
  }
  if (v.screen != Screen::Live) detail_.clear();
  switch (v.screen) {
    case Screen::Boot: boot(c, t); return;
    case Screen::Setup: setup(c, v, t); return;
    case Screen::Connecting:
    case Screen::Searching: waiting(c, v, t); return;
    case Screen::Pairing: pairing(c, v, t); return;
    case Screen::Live: break;
  }
  // Esquece quem saiu, para a entrada animar de novo se a sessão voltar.
  for (auto it = born_.begin(); it != born_.end();) {
    const bool alive = std::any_of(v.snap.sessions.begin(), v.snap.sessions.end(),
                                   [&](const Session &s) { return s.id == it->first; });
    it = alive ? std::next(it) : born_.erase(it);
  }
  for (const Session &s : v.snap.sessions) born_.emplace(s.id, t);

  if (!detail_.empty()) {
    for (const Session &s : v.snap.sessions)
      if (s.id == detail_ && t - detailAt_ < kDetailMs) {
        detail(c, v, s, t);
        return;
      }
    detail_.clear();  // terminou ou passou do tempo
  }
  grid(c, v, t);
}

void App::boot(Canvas &c, uint32_t t) {
  const std::string cmd = "agentdeck --watch";
  const int n = std::min<int>(cmd.size(), t / 55);
  c.text(24, 24, "❯", fonts::title, pal::accent);
  const int x = c.text(44, 24, cmd.substr(0, n), fonts::title, pal::text);
  if ((t / 260) % 2 == 0) c.rect(x + 2, 26, 9, 17, pal::soft);
  if (t > 1000) {
    const int rise = t < 1400 ? (int)(1400 - t) / 5 : 0;
    drawPet(c, W / 2, 200 + rise, 8, t < 1400 ? Mood::Idle : Mood::Party, pal::accent, t, 1);
    c.rect(0, 218, W, H - 218, pal::bg);
    c.textCenter(W / 2, 236, "agentdeck", fonts::title, pal::text);
    c.textCenter(W / 2, 262, "suas sessões, na mesa", fonts::body, pal::dim);
  }
}

void App::setup(Canvas &c, const View &v, uint32_t t) {
  shell(c, "Configurar Wi-Fi", "", pal::border, t, true);
  const std::string text = "WIFI:T:WPA;S:" + v.apSsid + ";P:" + v.apPass + ";;";
  if (text != qrText_) {
    QRCode qr;
    uint8_t buf[256];
    qrText_ = text;
    qr_.clear();
    qrSize_ = 0;
    if (qrcode_initText(&qr, buf, 4, ECC_LOW, text.c_str()) == 0) {
      qrSize_ = qr.size;
      for (int y = 0; y < qr.size; y++)
        for (int x = 0; x < qr.size; x++) qr_ += qrcode_getModule(&qr, x, y) ? '1' : '0';
    }
  }
  const int k = 5, side = qrSize_ * k, qx = 34, qy = 70;
  c.rect(qx - 12, qy - 12, side + 24, side + 24, 0xFFFFFF);
  for (int y = 0; y < qrSize_; y++)
    for (int x = 0; x < qrSize_; x++)
      if (qr_[y * qrSize_ + x] == '1') c.rect(qx + x * k, qy + y * k, k, k, 0x000000);

  const int x = 232;
  c.text(x, 42, "1.", fonts::bold, pal::accent);
  c.text(x + 24, 42, "Aponte a câmera do", fonts::body, pal::text);
  c.text(x + 24, 60, "celular para o QR", fonts::body, pal::text);
  c.text(x + 24, 84, core::fit(v.apSsid, 24), fonts::bold, pal::soft);
  c.text(x + 24, 102, "senha " + v.apPass, fonts::body, pal::soft);
  c.text(x, 130, "2.", fonts::bold, pal::accent);
  c.text(x + 24, 130, "Escolha a sua rede na", fonts::body, pal::text);
  c.text(x + 24, 148, "página que abrir", fonts::body, pal::text);
  c.text(x + 24, 168, "ou acesse 192.168.4.1", fonts::small, pal::dim);
  drawPet(c, 340, 258, 5, Mood::Idle, pal::accent, t, 3);
  if (!v.note.empty()) c.textCenter(340, 284, core::fit(v.note, 30), fonts::small, pal::dim);
}

void App::waiting(Canvas &c, const View &v, uint32_t t) {
  const bool wifi = v.screen == Screen::Connecting;
  shell(c, "Agentdeck", "", pal::border, t, true);
  drawPet(c, W / 2, 176, 7, wifi ? Mood::Think : Mood::Type, pal::accent, t, 1);
  const std::string line = wifi ? "Conectando a " + core::fit(v.wifi, 28) + "…" : "Procurando o computador na rede…";
  c.shimmer(W / 2 - width(line, fonts::bold) / 2, 208, line, fonts::bold, pal::accent, t);
  const std::string hint = !v.note.empty() ? v.note
                           : wifi          ? "segure o dedo na tela para abrir o menu"
                                           : "no computador, rode: ./agentdeck install";
  c.textCenter(W / 2, 236, core::fit(hint, 62), fonts::small, v.note.empty() ? pal::dim : pal::yellow);
}

void App::pairing(Canvas &c, const View &v, uint32_t t) {
  shell(c, v.pairName.empty() ? "Parear com o computador" : "Parear com " + core::fit(core::clean(v.pairName), 24), "", pal::border, t, true);
  c.text(28, 40, "❯", fonts::bold, pal::accent);
  c.text(44, 40, "./agentdeck pair", fonts::bold, pal::text);
  c.text(186, 40, "no computador, e confira o código:", fonts::body, pal::soft);
  if (v.code.size() == 6) {
    const std::string code = v.code.substr(0, 3) + " " + v.code.substr(3);
    const int w = width(code, fonts::huge);
    c.frame(W / 2 - w / 2 - 24, 78, w + 48, 78, pal::accent);
    c.textCenter(W / 2, 94, code, fonts::huge, pal::text);
  }
  drawPet(c, W / 2, 246, 5, Mood::Think, pal::accent, t, 2);
  const std::string foot = !v.note.empty() ? v.note : "certificado " + v.cert;
  c.textCenter(W / 2, 272, core::fit(foot, 60), fonts::small, v.note.empty() ? pal::dim : pal::yellow);
  const std::string hint = v.canSwitch && v.canCancel ? "toque: outro computador · canto superior direito: cancelar"
                           : v.canSwitch              ? "toque para escolher outro computador"
                           : v.canCancel              ? "toque para cancelar"
                                                      : "";
  c.textCenter(W / 2, 290, hint, fonts::small, pal::dim);
  if (v.canSwitch && v.canCancel) c.text(W - 28, 22, "✗", fonts::bold, pal::soft);
}

void App::grid(Canvas &c, const View &v, uint32_t t) {
  const int n = (int)v.snap.sessions.size();
  const int total = pages(v);
  if (total > 1 && t - pageAt_ > kPageMs) {
    page_++;
    pageAt_ = t;
  }
  page_ %= total;

  bool alert = false, busy = false;
  for (const Session &s : v.snap.sessions) {
    if (!s.online) continue;
    alert |= s.status == Status::NeedsYou;
    busy |= s.status == Status::Working || s.status == Status::Thinking;
  }
  // A moldura pulsa quando alguém precisa de você: dá para notar de longe.
  const int pulse = (int)(t % 1400) < 700 ? (int)(t % 700) * 255 / 700 : 255 - (int)(t % 700) * 255 / 700;
  std::string title = n == 1 ? "1 sessão" : std::to_string(n) + " sessões";
  if (total > 1) title += " · " + std::to_string(page_ + 1) + "/" + std::to_string(total);
  shell(c, "Agentdeck", title,
        alert ? mix(pal::border, pal::yellow, pulse) : pal::border, t, busy);

  if (!n) {
    drawPet(c, W / 2, 168, 7, Mood::Sleep, pal::accent, t, 1);
    c.textCenter(W / 2, 200, v.online ? "Nenhuma sessão aberta" : "Sem conexão com o computador", fonts::bold, pal::soft);
    c.textCenter(W / 2, 222, v.online ? "abra uma com: claude" : "tentando de novo…", fonts::body, pal::dim);
  }
  const int first = page_ * kPerPage, count = std::min(kPerPage, n - first);
  const int rows = count > 3 ? 2 : 1, cols = rows == 2 ? (count + 1) / 2 : std::max(1, count);
  const int unit = rows == 2 ? 4 : count == 1 ? 8 : count == 2 ? 7 : 6;
  const int cw = (W - 16) / cols, ch = (kDivider - 24) / rows;
  for (int i = 0; i < count; i++) {
    const int row = i / cols, inRow = row == rows - 1 ? count - row * cols : cols;
    const int x = 8 + (cols - inRow) * cw / 2 + (i % cols) * cw;
    cell(c, v, v.snap.sessions[first + i], x, 22 + row * ch, cw, ch, unit, t);
  }
  footer(c, v, t);
}

void App::cell(Canvas &c, const View &v, const Session &s, int x, int y, int w, int h, int unit, uint32_t t) {
  const Mood mood = core::moodOf(s, v.now);
  const Look look = lookOf(mood);
  const bool compact = unit == 4;
  const int cx = x + w / 2, chars = (w - 8) / 8;
  const int textH = compact ? 34 : unit == 6 ? 58 : 62;
  const int floor = compact ? y + h - textH - 12 : y + (h - textH) / 2 + kPetH * unit * 3 / 4;

  const uint32_t age = t - born_[s.id];
  const int drop = age < kBornMs ? (int)((kBornMs - age) * (kBornMs - age) * 60 / (kBornMs * kBornMs)) : 0;
  // Subagentes: ajudantes pequenos ao lado da sessão, só quantos couberem na célula.
  const int mu = unit >= 7 ? 2 : 1, pw = kPetW * unit, step = (kPetW + 3) * mu;
  const int minis = s.online ? std::max(0, std::min({3, s.subagents, (w - pw) / step})) : 0;
  const int px = cx - minis * step / 2;
  const Species kind = speciesOf(s.agent);
  drawPet(c, px, floor - drop, unit, mood, s.color, t, seedOf(s.id), kind);
  for (int i = 0; i < minis; i++)
    drawPet(c, px + pw / 2 + step / 2 + i * step, floor, mu, mood, s.color, t + i * 170, seedOf(s.id) + i, kind);

  const bool tag = mixed(v);
  const std::string who = s.agent == "claude" ? "Claude" : s.agentName;
  if (tag && compact) c.text(x + 6, y + 6, who, fonts::small, pal::dim);

  int ty = floor + unit + 6;
  // Duas sessões na mesma pasta se distinguem pelo título.
  int same = 0;
  for (const Session &o : v.snap.sessions) same += o.project == s.project && o.host == s.host;
  const std::string &label = same > 1 && !s.name.empty() ? s.name : s.project;
  const Font &nameFont = unit >= 7 ? fonts::title : fonts::bold;
  // Com mais de um computador, projeto@computador, como num prompt de terminal.
  const int room = (w - 8) / nameFont.w;
  const std::string at = s.host.empty() ? "" : "@" + core::fit(s.host, std::max(4, room - 2 - std::min((int)core::length(label), room * 3 / 5)));
  const std::string shown = core::fit(label, room - (int)core::length(at));
  const int nx = c.text(cx - (width(shown, nameFont) + width(at, nameFont)) / 2, ty, shown, nameFont, mix(s.color, 0xFFFFFF, 70));
  c.text(nx, ty, at, nameFont, pal::dim);
  ty += nameFont.h;
  if (!compact) {
    std::string sub = label != s.name && !s.name.empty() ? s.name : core::ago(v.now - s.startedAt) + " aberta";
    if (tag) sub = who + " · " + sub;
    c.textCenter(cx, ty + 1, core::fit(sub, (w - 8) / 7), fonts::small, pal::dim);
    ty += 18;
  }
  std::string line = statusLine(s, mood);
  if (mood == Mood::Alert && (int)core::length(line) > chars - 2) line = "Espera você";
  line = core::fit(line, chars - 2);
  const int lx = cx - (width(line, fonts::body) + 16) / 2;
  if (look.busy) {
    c.spinner(lx + 5, ty + 9, 5, look.color, t + seedOf(s.id) % 900);
    c.shimmer(lx + 16, ty, line, fonts::body, look.color, t);
  } else {
    if (mood == Mood::Alert) c.text(lx + 2, ty, "!", fonts::bold, look.color);
    else c.text(lx, ty, "●", fonts::body, look.color);
    c.text(lx + 16, ty, line, fonts::body, look.color);
  }
}

void App::footer(Canvas &c, const View &v, uint32_t t) {
  c.rect(4, kDivider, W - 8, 1, pal::border);
  c.text(14, 272, "❯", fonts::bold, pal::accent);
  const int h = v.online ? core::headline(v.snap) : -1;
  std::string line = v.online ? "tudo quieto por aqui" : "Computador fora do ar, reconectando…";
  uint32_t color = v.online ? pal::dim : pal::yellow;
  if (h >= 0) {
    const Session &s = v.snap.sessions[h];
    std::string what = statusLine(s, core::moodOf(s, v.now));
    if (s.hasPending && !s.pendingDetail.empty()) what = s.pendingDetail;
    else if (s.hasPending && !s.pendingTitle.empty()) what = s.pendingTitle;
    line = (s.host.empty() ? s.project : s.project + "@" + s.host) + ": " + what;
    color = s.status == Status::NeedsYou ? pal::yellow : pal::soft;
  }
  line = core::fit(line, 53);
  const int x = c.text(30, 272, line, fonts::body, color);
  if ((t / 530) % 2 == 0) c.rect(x + 3, 274, 7, 14, pal::soft);

  // Resumo: quantas em cada situação.
  int waiting = 0, busy = 0, rest = 0;
  for (const Session &o : v.snap.sessions) {
    if (!o.online) continue;
    rest++;
    waiting += o.status == Status::NeedsYou;
    busy += o.status == Status::Working || o.status == Status::Thinking;
  }
  rest -= waiting + busy;
  int sx = 14;
  auto count = [&](int n, const char *label, uint32_t dot) {
    if (!n) return;
    c.rect(sx, 299, 5, 5, dot);
    sx = c.text(sx + 10, 293, std::to_string(n) + label, fonts::small, pal::soft) + 14;
  };
  if (v.online) {
    count(waiting, " esperando", pal::yellow);
    count(busy, " trabalhando", pal::accent);
    count(rest, rest == 1 ? " parada" : " paradas", pal::dim);
    count((int)std::count_if(v.computers.begin(), v.computers.end(), [](const core::Computer &pc) { return !pc.online; }), " fora do ar", pal::red);
  }
  c.textRight(W - 14, 292, v.clock, fonts::bold, pal::soft);
}

void App::detail(Canvas &c, const View &v, const Session &s, uint32_t t) {
  const Mood mood = core::moodOf(s, v.now);
  const Look look = lookOf(mood);
  shell(c, core::fit(s.host.empty() ? s.project : s.project + "@" + s.host, 40), v.clock, mix(pal::border, s.color, 130), t, look.busy);

  drawPet(c, 68, 100, 4, mood, s.color, t, seedOf(s.id), speciesOf(s.agent));
  const int x = 134, cols = (W - 14 - x) / 8;
  c.text(x, 34, core::fit(s.name.empty() ? s.project : s.name, cols), fonts::bold, pal::text);
  const std::string st = core::fit(statusLine(s, mood), cols - 8);
  int ex;
  if (look.busy) {
    c.spinner(x + 5, 65, 5, look.color, t);
    ex = c.shimmer(x + 16, 56, st, fonts::body, look.color, t);
  } else {
    c.text(x, 56, mood == Mood::Alert ? "!" : "●", fonts::body, look.color);
    ex = c.text(x + 16, 56, st, fonts::body, look.color);
  }
  c.text(ex + 8, 57, "(" + core::ago(v.now - s.statusSince) + ")", fonts::small, pal::dim);
  std::string meta = s.agentName + " · aberta há " + core::ago(v.now - s.startedAt);
  if (s.subagents) meta += " · " + std::to_string(s.subagents) + (s.subagents == 1 ? " subagente" : " subagentes");
  c.text(x, 78, core::fit(meta, (W - 14 - x) / 7), fonts::small, pal::dim);
  c.rect(4, 112, W - 8, 1, pal::border);

  // Embaixo: o pedido aberto ou a última resposta; o que sobrar é das ações.
  const int wide = (W - 44) / 8;
  int bottom = 294;
  if (s.hasPending) {
    const auto lines = core::wrap(s.pendingDetail, wide - 1, 2);
    const int bh = 26 + (int)lines.size() * 18;
    bottom -= bh + 4;
    c.frame(12, bottom, W - 24, bh, pal::yellow);
    c.text(22, bottom + 5, core::fit(s.pendingTitle.empty() ? "Precisa de você" : s.pendingTitle, wide), fonts::bold, pal::yellow);
    for (size_t i = 0; i < lines.size(); i++) c.text(22, bottom + 23 + (int)i * 18, lines[i], fonts::body, pal::text);
  } else if (!s.lastMessage.empty()) {
    const auto lines = core::wrap(s.lastMessage, wide, 3);
    bottom -= (int)lines.size() * 18 + 6;
    c.text(14, bottom + 4, "●", fonts::body, pal::text);
    for (size_t i = 0; i < lines.size(); i++) c.text(30, bottom + 4 + (int)i * 18, lines[i], fonts::body, pal::text);
  }
  const int rows = std::max(0, (bottom - 118) / 18);
  const int start = std::max(0, (int)s.actions.size() - rows);
  int y = 118;
  for (int i = start; i < (int)s.actions.size(); i++, y += 18) {
    const auto &a = s.actions[i];
    c.text(14, y, "●", fonts::body, a.ok ? pal::green : pal::red);
    c.text(30, y, core::fit(a.text, wide - 5), fonts::body, i + 1 == (int)s.actions.size() ? pal::text : pal::soft);
    c.textRight(W - 14, y + 1, core::ago(v.now - a.at), fonts::small, pal::dim);
  }
  if (s.actions.empty() && rows) c.text(30, y, "nenhuma ação ainda", fonts::body, pal::dim);
  c.textCenter(W / 2, 297, s.online ? "toque para voltar" : "Computador fora do ar, reconectando…", fonts::small, s.online ? pal::dim : pal::yellow);
}

void App::menu(Canvas &c, const View &v, uint32_t t) {
  shell(c, "Menu", v.clock, pal::border, t, true);
  const bool full = v.computers.size() >= kMaxComputers, none = v.computers.empty();
  const struct {
    std::string label, hint;
    bool on;
  } rows[] = {
      {"Adicionar computador", full ? "o limite é de " + std::to_string(kMaxComputers) : "rode ./agentdeck install nele antes", !full},
      {"Trocar o Wi-Fi", core::fit(v.wifi, 24), true},
      {confirm_ ? "Toque de novo para confirmar" : "Esquecer computadores", confirm_ ? "" : "desfaz todos os pareamentos", !none},
      {"Voltar", "", true},
  };
  int y = kMenuTop;
  for (const auto &row : rows) {
    const bool danger = confirm_ && &row == &rows[2];
    c.frame(14, y, W - 28, kMenuRow - 8, danger ? pal::red : pal::border);
    c.text(28, y + 13, "❯", fonts::bold, row.on ? pal::accent : pal::border);
    const int x = c.text(46, y + 13, row.label, fonts::bold, danger ? pal::red : row.on ? pal::text : pal::dim);
    c.text(x + 14, y + 15, row.hint, fonts::small, pal::dim);
    y += kMenuRow;
  }
  int x = 18;
  for (const auto &pc : v.computers) {
    c.text(x, 266, "●", fonts::small, pc.online ? pal::green : pal::dim);
    x = c.text(x + 12, 266, core::fit(pc.name, 17), fonts::small, pal::soft) + 16;
  }
  if (none) c.text(18, 266, "nenhum computador pareado", fonts::small, pal::dim);
}

void App::hold(const View &v, uint32_t t) {
  if (v.screen == Screen::Boot || v.screen == Screen::Setup) return;
  menu_ = true;
  confirm_ = false;
  menuAt_ = t;
}

Request App::tap(int x, int y, const View &v, uint32_t t) {
  if (menu_) {
    const int row = y < kMenuTop ? -1 : (y - kMenuTop) / kMenuRow;
    menuAt_ = t;
    if (row == 2 && !v.computers.empty() && !confirm_) {
      confirm_ = true;
      return Request::None;
    }
    const bool confirmed = confirm_;
    confirm_ = false;
    if (row == 0 && v.computers.size() >= kMaxComputers) return Request::None;
    if (row == 2 && !confirmed) return Request::None;
    if (row < 0 || row > 3) return Request::None;
    menu_ = false;
    return row == 0 ? Request::AddComputer : row == 1 ? Request::SetupWifi : row == 2 ? Request::ForgetAll : Request::None;
  }
  if (v.screen == Screen::Pairing) {
    if (v.canCancel && (!v.canSwitch || (x > W - 70 && y < 60))) return Request::Cancel;
    return v.canSwitch ? Request::NextComputer : Request::None;
  }
  if (v.screen != Screen::Live) return Request::Cancel;  // sem efeito quando não há o que cancelar
  if (!detail_.empty()) {
    detail_.clear();
    return Request::None;
  }
  if (y >= kDivider) {  // rodapé: próxima página
    page_++;
    pageAt_ = t;
    return Request::None;
  }
  const int n = (int)v.snap.sessions.size();
  const int first = (page_ % pages(v)) * kPerPage, count = std::min(kPerPage, n - first);
  if (count <= 0) return Request::None;
  const int rows = count > 3 ? 2 : 1, cols = rows == 2 ? (count + 1) / 2 : count;
  const int cw = (W - 16) / cols, ch = (kDivider - 24) / rows;
  const int row = std::min(rows - 1, std::max(0, (y - 22) / ch));
  const int inRow = row == rows - 1 ? count - row * cols : cols;
  // Toque fora das colunas (bordas) vale para o bichinho mais perto.
  const int rel = std::min(inRow * cw - 1, std::max(0, x - 8 - (cols - inRow) * cw / 2));
  detail_ = v.snap.sessions[first + row * cols + rel / cw].id;
  detailAt_ = t;
  return Request::None;
}

}  // namespace ui
