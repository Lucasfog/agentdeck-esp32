#include <unity.h>

#include <string>

#include "fleet.h"
#include "http_reader.h"
#include "model.h"
#include "text.h"

using namespace core;

void setUp() {}
void tearDown() {}

static const char *kSnap = R"({"rev":7,"server":{"time":1000000},
"sessions":[
 {"id":"b","agent":"codex","agentName":"Codex","name":"Corrigir login","project":"git-why","color":"#4FB3F6","status":"needs_you","statusText":"Precisa de permissão","statusSince":990000,"startedAt":200,"subagents":0,"lastMessage":null,
  "pending":{"title":"Rodar comando","detail":"npm test"},"actions":[{"at":1,"text":"Leu a.ts","ok":true}]},
 {"id":"a","name":"Ajustar","project":"loja","color":"#2FA84F","status":"working","statusText":"Editando auth.ts","statusSince":999000,"startedAt":100,"subagents":2,"lastMessage":"oi","pending":null,"actions":[]}
]})";

static Snapshot snap() {
  Snapshot s;
  TEST_ASSERT_TRUE(parseSnapshot(kSnap, strlen(kSnap), s));
  return s;
}

void test_parse_keeps_start_order() {
  Snapshot s = snap();
  TEST_ASSERT_EQUAL(2, s.sessions.size());
  TEST_ASSERT_EQUAL_STRING("a", s.sessions[0].id.c_str());
  TEST_ASSERT_EQUAL_HEX32(0x2FA84F, s.sessions[0].color);
  TEST_ASSERT_EQUAL(2, s.sessions[0].subagents);
  TEST_ASSERT_TRUE(s.sessions[1].hasPending);
  TEST_ASSERT_EQUAL_STRING("npm test", s.sessions[1].pendingDetail.c_str());
  TEST_ASSERT_EQUAL(7, (int)s.rev);
}

void test_invalid_json_keeps_previous_state() {
  Snapshot s = snap();
  TEST_ASSERT_FALSE(parseSnapshot("{\"rev\":", 7, s));
  TEST_ASSERT_FALSE(parseSnapshot("{\"error\":\"x\"}", 13, s));
  TEST_ASSERT_EQUAL(2, s.sessions.size());
}

void test_headline_prefers_who_needs_you() {
  Snapshot s = snap();
  TEST_ASSERT_EQUAL(1, headline(s));
  s.sessions.clear();
  TEST_ASSERT_EQUAL(-1, headline(s));
}

void test_mood() {
  Session s;
  s.statusSince = 0;
  s.status = Status::Done;
  TEST_ASSERT_TRUE(moodOf(s, 5000) == Mood::Party);
  TEST_ASSERT_TRUE(moodOf(s, 60000) == Mood::Idle);
  TEST_ASSERT_TRUE(moodOf(s, 11 * 60000) == Mood::Sleep);
  s.status = Status::Working;
  TEST_ASSERT_TRUE(moodOf(s, 11 * 60000) == Mood::Type);
  TEST_ASSERT_TRUE(moodOf((s.online = false, s), 5000) == Mood::Sleep);
}

void test_fit_text_is_utf8_safe() {
  TEST_ASSERT_EQUAL_STRING("ação", fit("ação", 4).c_str());
  TEST_ASSERT_EQUAL_STRING("açã…", fit("ação!", 4).c_str());
  TEST_ASSERT_EQUAL_STRING("a b", clean("a\n\tb").c_str());
  TEST_ASSERT_EQUAL_STRING("oi", clean("oi \xF0\x9F\x9A\x80").c_str());  // emoji sai
  TEST_ASSERT_EQUAL_STRING("a", clean("a\xC3").c_str());                  // sequência cortada
  TEST_ASSERT_EQUAL_STRING("", fit("abc", 0).c_str());
}

void test_wrap() {
  auto l = wrap("um dois tres quatro", 8, 2);
  TEST_ASSERT_EQUAL(2, l.size());
  TEST_ASSERT_EQUAL_STRING("um dois", l[0].c_str());
  TEST_ASSERT_EQUAL_STRING("tres qu…", l[1].c_str());
  l = wrap("abcdefghij", 4, 5);
  TEST_ASSERT_EQUAL(3, l.size());
}

void test_ago() {
  TEST_ASSERT_EQUAL_STRING("9s", ago(9500).c_str());
  TEST_ASSERT_EQUAL_STRING("3m", ago(200000).c_str());
  TEST_ASSERT_EQUAL_STRING("2h", ago(7300000).c_str());
  TEST_ASSERT_EQUAL_STRING("0s", ago(-50).c_str());
}

static void feedAll(HttpReader &r, const std::string &s, size_t step) {
  for (size_t i = 0; i < s.size() && !r.done() && !r.failed(); i += step)
    r.feed(s.data() + i, std::min(step, s.size() - i));
}

void test_http_chunked_and_length() {
  const std::string chunked = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nabcd\r\n2;x=1\r\nef\r\n0\r\n\r\n";
  const std::string plain = "HTTP/1.1 401 Unauthorized\r\ncontent-length: 3\r\nConnection: close\r\n\r\nabc";
  for (size_t step : {1, 3, 500}) {
    std::string body;
    HttpReader r([&](const char *p, size_t n) { body.append(p, n); return true; });
    feedAll(r, chunked, step);
    TEST_ASSERT_TRUE(r.done());
    TEST_ASSERT_EQUAL(200, r.status());
    TEST_ASSERT_TRUE(r.keepAlive());
    TEST_ASSERT_EQUAL_STRING("abcdef", body.c_str());
    body.clear();
    HttpReader q([&](const char *p, size_t n) { body.append(p, n); return true; });
    feedAll(q, plain, step);
    TEST_ASSERT_TRUE(q.done());
    TEST_ASSERT_EQUAL(401, q.status());
    TEST_ASSERT_FALSE(q.keepAlive());
    TEST_ASSERT_EQUAL_STRING("abc", body.c_str());
  }
}

void test_http_garbage_fails() {
  HttpReader r([](const char *, size_t) { return true; });
  r.feed("lixo\r\n\r\n", 8);
  TEST_ASSERT_TRUE(r.failed());
}

void test_agent_of_each_session() {
  Snapshot s;
  const char json[] = R"({"rev":1,"sessions":[{"id":"1"},{"id":"2","agent":"codex","agentName":"Codex"},{"id":"3","agent":"nova-ia-de-nome-longo"}]})";
  TEST_ASSERT_TRUE(parseSnapshot(json, sizeof(json) - 1, s));
  TEST_ASSERT_EQUAL_STRING("claude", s.sessions[0].agent.c_str());  // ponte antiga
  TEST_ASSERT_EQUAL_STRING("Codex", s.sessions[1].agentName.c_str());
  TEST_ASSERT_EQUAL(14, core::length(s.sessions[2].agentName));
}

static Snapshot from(const char *name, int64_t clock, std::initializer_list<const char *> ids) {
  Snapshot s;
  s.name = name;
  s.serverTime = clock;
  for (const char *id : ids) {
    Session x;
    x.id = id;
    x.color = 0xA6D94A;
    x.startedAt = x.statusSince = clock - 1000;
    s.sessions.push_back(x);
  }
  return s;
}

void test_fleet_merges_computers() {
  Fleet f;
  f.add("A", "mac");
  f.received("A", from("mac", 5000000, {"1"}), 10000);
  TEST_ASSERT_EQUAL_STRING("", f.sessions(10000)[0].host.c_str());
  f.add("B", "pc");
  f.received("B", from("pc", 9000000, {"1", "2"}), 10500);  // relógio adiantado, mesmo id
  auto s = f.sessions(10500);
  TEST_ASSERT_EQUAL(3, s.size());
  TEST_ASSERT_EQUAL_STRING("mac", s[0].host.c_str());
  TEST_ASSERT_EQUAL_STRING("pc", s[1].host.c_str());
  TEST_ASSERT_EQUAL(9000, (int)s[0].statusSince);
  TEST_ASSERT_EQUAL(9500, (int)s[1].statusSince);
  TEST_ASSERT_TRUE(s[0].id != s[1].id);
  TEST_ASSERT_EQUAL_HEX32(0xA6D94A, s[0].color);
  TEST_ASSERT_TRUE(s[0].color != s[1].color && s[1].color != s[2].color && s[0].color != s[2].color);
  TEST_ASSERT_EQUAL_HEX32(s[2].color, f.sessions(10600)[2].color);
  TEST_ASSERT_EQUAL(5000500, (int)f.wallClock(10500));  // vale o relógio do primeiro
}

void test_fleet_offline_computer() {
  Fleet f;
  f.add("A", "mac");
  f.add("B", "pc");
  f.received("A", from("mac", 5000000, {"1"}), 1000);
  f.received("B", from("pc", 5000000, {"2"}), 1000);
  f.lost("B", 2000);
  TEST_ASSERT_TRUE(f.online());
  Snapshot v;
  v.sessions = f.sessions(3000);
  TEST_ASSERT_EQUAL(2, v.sessions.size());
  TEST_ASSERT_TRUE(moodOf(v.sessions[1], 3000) == Mood::Sleep);
  v.sessions[1].status = Status::NeedsYou;
  TEST_ASSERT_EQUAL(0, headline(v));                      // quem está fora do ar não chama atenção
  TEST_ASSERT_EQUAL(1, f.sessions(2000 + 601000).size());  // some depois de 10 min
  f.lost("A", 700000);
  TEST_ASSERT_EQUAL(2, f.sessions(2000000).size());  // tudo fora: mostra todos dormindo
  f.remove("B");
  TEST_ASSERT_EQUAL(1, f.computers().size());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_parse_keeps_start_order);
  RUN_TEST(test_invalid_json_keeps_previous_state);
  RUN_TEST(test_headline_prefers_who_needs_you);
  RUN_TEST(test_mood);
  RUN_TEST(test_fit_text_is_utf8_safe);
  RUN_TEST(test_wrap);
  RUN_TEST(test_ago);
  RUN_TEST(test_http_chunked_and_length);
  RUN_TEST(test_http_garbage_fails);
  RUN_TEST(test_agent_of_each_session);
  RUN_TEST(test_fleet_merges_computers);
  RUN_TEST(test_fleet_offline_computer);
  return UNITY_END();
}
