// Roda a interface no computador e escreve os quadros em RGB24, para virar PNG ou GIF no ffmpeg.
//   sim <cena> <quadros> <fps> [início em ms] > saida.rgb
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "palette.h"
#include "pet.h"

using namespace core;

static const int64_t kNow = 1798486320000LL;

static Session make(const char *id, const char *project, const char *name, uint32_t color, Status st,
                    const char *text, int since, int subagents = 0) {
  Session s;
  s.id = id;
  s.project = project;
  s.name = name;
  s.color = color;
  s.status = st;
  s.statusText = text;
  s.statusSince = kNow - since * 1000LL;
  s.startedAt = kNow - 47 * 60000LL;
  s.subagents = subagents;
  return s;
}

static ui::View live(int n) {
  ui::View v;
  v.screen = ui::Screen::Live;
  v.online = true;
  v.now = kNow;
  v.clock = "14:32";
  std::vector<Session> all = {
      make("s1", "agentdeck", "Tela das sessões", 0xA6D94A, Status::Working, "Editando pet.cpp", 12, 2),
      make("s2", "api-loja", "Corrigir login", 0x4FB3F6, Status::NeedsYou, "Quer permissão", 8),
      make("s3", "portfolio", "Animação da home", 0xA98BFA, Status::Thinking, "Pensando…", 5),
      make("s4", "docs", "Revisar o guia", 0x2FA84F, Status::Done, "Concluído", 3),
      make("s5", "infra", "Subir o deploy", 0xF47FB6, Status::Error, "Erro na API", 30),
      make("s6", "blog", "Post novo", 0x3FD2C7, Status::Idle, "Parado", 1200),
      make("s7", "jogo", "Física do pulo", 0xF2C94C, Status::NoTokens, "Sem tokens", 60),
      make("s8", "lab", "Teste", 0xD9D4C7, Status::Idle, "Parado", 60),
  };
  all[1].hasPending = true;
  all[1].pendingTitle = "Quer permissão";
  all[1].pendingDetail = "npm run migrate -- --env staging";
  const char *acts[] = {"Leu lib/ui/src/pet.cpp", "Buscou \"drawPet\"", "Editou lib/ui/src/pet.cpp",
                        "Rodou pio test -e native", "Editou lib/ui/src/app.cpp", "Rodou ./tools/preview.sh"};
  for (int k : {0, 1})
    for (int i = 0; i < 6; i++) {
      Action a;
      a.text = acts[i];
      a.ok = i != 3;
      a.at = kNow - (6 - i) * 23000LL;
      all[k].actions.push_back(a);
    }
  all[0].lastMessage = "Os braços agora acompanham o teclado. Falta conferir o ritmo na tela de verdade antes de fechar.";
  v.snap.sessions.assign(all.begin(), all.begin() + n);
  return v;
}

int main(int argc, char **argv) {
  const std::string scene = argc > 1 ? argv[1] : "3";
  const int frames = argc > 2 ? atoi(argv[2]) : 1, fps = argc > 3 ? atoi(argv[3]) : 15;
  const uint32_t start = argc > 4 ? atoi(argv[4]) : 3000;
  ui::View v;
  ui::App app;
  std::vector<uint16_t> fb(ui::W * ui::H);
  ui::Canvas c(fb.data());
  int open = -1;
  if (scene == "boot") v.screen = ui::Screen::Boot;
  else if (scene == "setup") { v.screen = ui::Screen::Setup; v.apSsid = "Agentdeck-9E84"; v.apPass = "exemplo123"; }
  else if (scene == "wifi") { v.screen = ui::Screen::Connecting; v.wifi = "Minha rede"; }
  else if (scene == "search") v.screen = ui::Screen::Searching;
  else if (scene == "pair") { v.screen = ui::Screen::Pairing; v.code = "482913"; v.cert = "A1:B2:C3:D4"; v.pairName = "macbook"; }
  else if (scene == "pair2") { v.screen = ui::Screen::Pairing; v.code = "482913"; v.cert = "A1:B2:C3:D4"; v.pairName = "macbook"; v.canCancel = v.canSwitch = true; }
  else if (scene == "detail") { v = live(3); open = 0; }
  else if (scene == "pending") { v = live(3); open = 1; }
  else if (scene == "offline") {
    v = live(3);
    v.online = false;
    for (auto &x : v.snap.sessions) x.online = false;
  } else if (scene == "multi" || scene == "menu") {
    v = live(5);
    v.computers = {{"macbook", true}, {"pc-gamer", true}, {"servidor", scene == "menu"}};
    const char *hosts[] = {"macbook", "pc-gamer", "macbook", "pc-gamer", "servidor"};
    for (int i = 0; i < 5; i++) v.snap.sessions[i].host = hosts[i];
    v.snap.sessions[4].online = scene == "menu";
    v.wifi = "Minha rede";
  }
  else if (scene == "ias" || scene == "ias3") {
    v = live(scene == "ias" ? 6 : 3);
    const char *ids[] = {"claude", "codex", "gemini", "cursor", "grok", "windsurf"};
    const char *names[] = {"Claude Code", "Codex", "Gemini", "Cursor", "Grok", "Windsurf"};
    for (size_t i = 0; i < v.snap.sessions.size(); i++) {
      v.snap.sessions[i].agent = ids[i];
      v.snap.sessions[i].agentName = names[i];
    }
  }
  else v = live(scene == "demo" ? 1 : atoi(scene.c_str()));

  const bool solo = scene.rfind("pet", 0) == 0;  // pet0..pet7: um estado só, para o README
  if (scene != "boot") app.render(c, v, 0);
  if (scene == "menu") app.hold(v, start);
  if (open >= 0) app.tap(80 + open * 160, 120, v, start);
  for (int f = 0; f < frames; f++) {
    const uint32_t t = (scene == "boot" ? 0 : start) + f * 1000 / fps;
    ui::View now = v;
    now.now += t - start;
    if (scene == "demo") {  // história do README: 1 → 3 sessões, pedido, pronto
      now = live(t < start + 2500 ? 1 : t < start + 4500 ? 2 : 3);
      const uint32_t e = t - start;
      auto &ss = now.snap.sessions;
      if (ss.size() > 1 && e < 6500) { ss[1].status = Status::Thinking; ss[1].statusText = "Pensando…"; ss[1].hasPending = false; }
      if (ss.size() > 1 && e > 9500) { ss[1].status = Status::Working; ss[1].statusText = "Rodando npm test"; ss[1].hasPending = false; }
      if (e > 11000) { ss[0].status = Status::Done; ss[0].statusText = "Concluído"; ss[0].statusSince = kNow; ss[0].subagents = 0; }
    }
    app.render(c, now, t);
    if (solo) {
      static const uint32_t colors[] = {0x3FD2C7, 0xA98BFA, 0xA6D94A, 0x4FB3F6, 0x2FA84F, 0xF47FB6, 0xF2C94C, 0xD9D4C7};
      const int m = scene[3] - '0';
      c.clear(pal::bg);
      ui::drawPet(c, 240, 210, 6, (Mood)m, colors[m], t, 1);
    }
    if (scene == "especies") {  // os seis lado a lado, para o README
      static const uint32_t colors[] = {0xA6D94A, 0x4FB3F6, 0xF2C94C, 0xA98BFA, 0x2FA84F, 0xF47FB6};
      static const char *names[] = {"Claude Code", "Codex", "Gemini", "Cursor", "Grok", "Windsurf"};
      static const Mood moods[] = {Mood::Type, Mood::Think, Mood::Idle, Mood::Party, Mood::Alert, Mood::Idle};
      c.clear(pal::bg);
      for (int i = 0; i < 6; i++) {
        const int cx = 80 + (i % 3) * 160, floor = 118 + (i / 3) * 154;
        ui::drawPet(c, cx, floor, 5, moods[i], colors[i], t, i + 1, (ui::Species)i);
        c.textCenter(cx, floor + 12, names[i], ui::fonts::bold, pal::soft);
      }
    }
    for (int y = 0; y < ui::H; y++)
      for (int x = 0; x < ui::W; x++) {
        const uint16_t p = c.at(x, y);
        const uint8_t px[3] = {(uint8_t)((p >> 11) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63), (uint8_t)((p & 31) * 255 / 31)};
        fwrite(px, 1, 3, stdout);
      }
  }
}
