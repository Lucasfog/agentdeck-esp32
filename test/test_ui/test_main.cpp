#include <unity.h>

#include <algorithm>
#include <vector>

#include "app.h"
#include "text.h"

using namespace core;

static std::vector<uint16_t> fb;
void setUp() { fb.assign(ui::W * ui::H, 0); }
void tearDown() {}

static ui::View live(int n) {
  ui::View v;
  v.screen = ui::Screen::Live;
  v.online = true;
  v.now = 1000000;
  for (int i = 0; i < n; i++) {
    Session s;
    s.id = std::to_string(i);
    s.project = "p" + s.id;
    v.snap.sessions.push_back(s);
  }
  return v;
}

void test_tap_opens_and_closes_detail() {
  ui::App app;
  ui::Canvas c(fb.data());
  ui::View v = live(3);
  app.render(c, v, 100);
  app.tap(240, 120, v, 100);
  TEST_ASSERT_TRUE(app.inDetail());
  app.render(c, v, 200);
  app.tap(10, 10, v, 200);
  TEST_ASSERT_FALSE(app.inDetail());
}

void test_detail_closes_when_session_ends() {
  ui::App app;
  ui::Canvas c(fb.data());
  ui::View v = live(3);
  app.tap(470, 120, v, 100);
  TEST_ASSERT_TRUE(app.inDetail());
  v.snap.sessions.pop_back();
  app.render(c, v, 200);
  TEST_ASSERT_FALSE(app.inDetail());
}

void test_footer_tap_reaches_every_page() {
  ui::App app;
  ui::Canvas c(fb.data());
  ui::View v = live(8);
  app.render(c, v, 100);
  app.tap(240, 100, v, 100);  // segunda coluna, primeira página
  app.render(c, v, 100);
  const std::vector<uint16_t> a = fb;
  app.tap(0, 0, v, 100);
  app.tap(240, 300, v, 100);  // rodapé: página 2, com as sessões 7 e 8
  app.tap(400, 100, v, 100);
  TEST_ASSERT_TRUE(app.inDetail());
  app.render(c, v, 100);
  TEST_ASSERT_TRUE(a != fb);
}

// Todos os estados, quantidades e textos hostis, com guardas em volta do framebuffer.
void test_never_draws_outside_the_screen() {
  std::vector<uint16_t> guarded(ui::W * ui::H + 2000, 0xBEEF);
  ui::Canvas c(guarded.data() + 1000);
  for (int n = 0; n <= 13; n++) {
    ui::View v = live(n);
    for (int i = 0; i < n; i++) {
      Session &s = v.snap.sessions[i];
      s.status = (Status)(i % 7);
      s.name = clean(std::string(300, 'x') + " \xF0\x9F\x9A\x80 \xC3");
      s.project = i % 2 ? s.name : "ção";
      s.statusText = s.lastMessage = s.name;
      s.subagents = i;
      s.hasPending = i % 3 == 0;
      s.pendingDetail = s.name;
      s.actions.resize(10);
      s.online = i % 4 != 3;
      static const char *agents[] = {"claude", "codex", "gemini", "cursor", "grok", "windsurf", "outra"};
      s.agent = agents[(i + n) % 7];
      s.agentName = std::string(14, 'W');
      if (n % 2) s.host = i % 2 ? s.name : "pc";
    }
    for (bool online : {true, false}) {
      v.online = online;
      v.computers.assign(n % 4, {std::string(24, 'w'), n % 3 == 0});
      ui::App app;
      for (uint32_t t = 0; t < 6000; t += 97) app.render(c, v, t);
      app.tap(100, 100, v, 6000);
      for (uint32_t t = 6000; t < 8000; t += 97) app.render(c, v, t);
    }
  }
  for (int i = 0; i < 1000; i++) {
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, guarded[i]);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, guarded[guarded.size() - 1 - i]);
  }
}

void test_menu() {
  ui::App app;
  ui::Canvas c(fb.data());
  ui::View v = live(1);
  v.computers = {{"mac", true}};
  app.hold(v, 0);
  app.render(c, v, 10);
  TEST_ASSERT_TRUE(app.tap(200, 50, v, 10) == ui::Request::AddComputer);
  TEST_ASSERT_FALSE(app.inMenu());
  app.hold(v, 0);
  TEST_ASSERT_TRUE(app.tap(200, 100, v, 10) == ui::Request::SetupWifi);
  app.hold(v, 0);
  TEST_ASSERT_TRUE(app.tap(200, 155, v, 10) == ui::Request::None);  // pede confirmação
  TEST_ASSERT_TRUE(app.tap(200, 155, v, 20) == ui::Request::ForgetAll);
  app.hold(v, 0);
  app.tap(200, 155, v, 10);
  TEST_ASSERT_TRUE(app.tap(200, 205, v, 20) == ui::Request::None);  // voltar desiste
  TEST_ASSERT_FALSE(app.inMenu());
  v.computers.resize(3);
  app.hold(v, 0);
  TEST_ASSERT_TRUE(app.tap(200, 50, v, 10) == ui::Request::None);  // cheio
  app.render(c, v, 60000);
  TEST_ASSERT_FALSE(app.inMenu());  // fecha sozinho
}

// A busca de glifos é binária: um símbolo fora de ordem some sem avisar.
void test_every_symbol_is_drawn() {
  ui::Canvas c(fb.data());
  for (const char *g : {"A", "ç", "Ã", "…", "→", "─", "█", "●", "✓", "✗", "❯"}) {
    std::fill(fb.begin(), fb.end(), 0);
    c.text(50, 50, g, ui::fonts::bold, 0xFFFFFF);
    TEST_ASSERT_TRUE_MESSAGE(std::any_of(fb.begin(), fb.end(), [](uint16_t p) { return p; }), g);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_tap_opens_and_closes_detail);
  RUN_TEST(test_detail_closes_when_session_ends);
  RUN_TEST(test_footer_tap_reaches_every_page);
  RUN_TEST(test_never_draws_outside_the_screen);
  RUN_TEST(test_menu);
  RUN_TEST(test_every_symbol_is_drawn);
  return UNITY_END();
}
