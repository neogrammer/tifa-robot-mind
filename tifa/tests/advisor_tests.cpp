// The advisor's tests (the world model, phase 1). Each test is a claim from
// advisor/advisor.h or include/tifa/advisor_c_api.h: first the request it
// makes and the answers it reads, then the advisor itself against a stand-in
// for llama-server (a thread answering on a port of this machine), then the
// C API through the shared library, as the Unity app uses it.
//
// The last test asks the real server: set TIFA_ADVISOR_LIVE=host:port (the
// Pi 5 is 192.168.0.7:8080, or 127.0.0.1:8080 on the Pi itself) and
// TIFA_ADVISOR_KEY_FILE to a file holding its key. Without them it is
// skipped. With them it takes two or three minutes: the Pi writes about three
// tokens a second.
// Run: ./tifa_advisor_tests
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "advisor.h"
#include "understand.h"
#include "net.h"
#include "tifa/advisor_c_api.h"
#include "tifa/json_min.h"

namespace {

int g_failures = 0;
int g_checks = 0;
int g_skipped = 0;

#define CHECK(cond)                                                                     \
  do {                                                                                  \
    ++g_checks;                                                                         \
    if (!(cond)) {                                                                      \
      ++g_failures;                                                                     \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                     \
    }                                                                                   \
  } while (0)

#define CHECK_MSG(cond, msg)                                                            \
  do {                                                                                  \
    ++g_checks;                                                                         \
    if (!(cond)) {                                                                      \
      ++g_failures;                                                                     \
      std::printf("  FAIL %s:%d  %s  (%s)\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); \
    }                                                                                   \
  } while (0)

struct Test {
  const char* name;
  std::function<void()> fn;
};
std::vector<Test>& tests() {
  static std::vector<Test> t;
  return t;
}
struct Register {
  Register(const char* name, std::function<void()> fn) { tests().push_back({name, std::move(fn)}); }
};
#define TEST(name)                         \
  void test_##name();                      \
  Register reg_##name(#name, test_##name); \
  void test_##name()

using tifa::advisor::Advisor;
using tifa::advisor::Context;
using tifa::advisor::Options;
using tifa::advisor::Status;
using tifa::advisor::Suggestion;
using tifa::advisor::parse_answer;
using tifa::advisor::request_body;
using tifa::json::Value;
namespace net = tifa::net;

constexpr size_t npos = std::string::npos;

std::int64_t now() { return net::now_ms(); }
void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// True as soon as cond() is, false if it is not within ms.
bool soon(const std::function<bool()>& cond, int ms) {
  const std::int64_t until = now() + ms;
  while (!cond()) {
    if (now() > until) return false;
    sleep_ms(10);
  }
  return true;
}

Value parse(const std::string& text) {
  Value v;
  std::string err;
  Value::parse(text, v, err);
  return v;
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != npos; }

std::string message_of(const std::string& body, size_t i) {
  const Value v = parse(body);
  return v["messages"][i]["content"].as_string();
}
std::string system_of(const std::string& body) { return message_of(body, 0); }
std::string user_of(const std::string& body) { return message_of(body, 1); }

// A chat completion answer from llama-server, with `content` as the model's words.
std::string answer_content(const std::string& content, const std::string& finish = "stop", const std::string& reasoning = "") {
  Value message = Value::object();
  message.set("role", "assistant").set("content", content);
  if (!reasoning.empty()) message.set("reasoning_content", reasoning);
  Value choice = Value::object();
  choice.set("index", 0).set("finish_reason", finish).set("message", message);
  Value choices = Value::array();
  choices.push(choice);
  Value timings = Value::object();
  timings.set("prompt_n", 40).set("cache_n", 900).set("predicted_n", 30).set("predicted_per_second", 2.9);
  Value usage = Value::object();
  usage.set("prompt_tokens", 940).set("completion_tokens", 30).set("total_tokens", 970);
  Value b = Value::object();
  b.set("choices", choices).set("timings", timings).set("usage", usage).set("object", "chat.completion").set("model", "qwen3");
  return b.dump();
}

// The same, with a suggestion as the words.
std::string answer_with(const std::string& action, int confidence = 80, const std::string& reason = "it is close") {
  Value a = Value::object();
  a.set("action", action).set("confidence", confidence).set("reason", reason);
  return answer_content(a.dump());
}

Options local(int port) {
  Options o;
  o.host = "127.0.0.1";
  o.port = port;
  o.key = "sekrit";
  o.connect_ms = 1000;
  o.answer_ms = 10000;
  o.retry_ms = 200;
  return o;
}

Context kitchen() {
  Context c;
  c.persona = "Tifa is a young mind in a small robot body: curious, careful, and slow to trust a thing that once hurt her.";
  c.area = "The kitchen. The stove is by the left wall, the sink under the window, a table with two chairs in the middle.";
  c.working = "On the table, a red cup and a plate of cookies. On the stove, the silver kettle, steaming. Jay sits at the table, reading.";
  c.focus = "The silver kettle. It looks like the thing that burned her hand last week, and it has started to whistle.";
  c.question = "What could she do next?";
  return c;
}

// The stand-in for llama-server: one connection at a time, each answered by
// the next canned answer (the last one again when they run out).
struct Canned {
  int status = 200;
  std::string body;
  int delay_ms = 0;      // before answering; a client that hangs up meanwhile is noted
  bool chunked = false;  // Transfer-Encoding: chunked
  bool hang_up = false;  // close without a word
};

Canned ok(const std::string& action, int delay_ms = 0) {
  Canned c;
  c.body = answer_with(action);
  c.delay_ms = delay_ms;
  return c;
}

struct Seen {
  std::string head;  // the request line and the headers
  std::string body;
  bool left_early = false;  // the client hung up before the answer
  std::int64_t left_at = 0;
};

class FakeServer {
 public:
  explicit FakeServer(int port = 0) {
    std::string err;
    int bound = 0;
    listener_ = net::listen_on(port, bound, err);
    port_ = bound;
    if (listener_ != net::kNoSocket) thread_ = std::thread([this] { run(); });
  }
  ~FakeServer() {
    quit_ = true;
    if (thread_.joinable()) thread_.join();
    net::close_socket(listener_);
  }
  bool up() const { return listener_ != net::kNoSocket; }
  int port() const { return port_; }
  void script(std::vector<Canned> answers) {
    std::lock_guard<std::mutex> lk(mu_);
    answers_ = std::move(answers);
  }
  std::vector<Seen> seen() {
    std::lock_guard<std::mutex> lk(mu_);
    return seen_;
  }
  size_t count() {
    std::lock_guard<std::mutex> lk(mu_);
    return seen_.size();
  }
  bool holding() const { return holding_; }  // a request read and its answer not yet sent

 private:
  void run() {
    while (!quit_) {
      if (!net::readable_within(listener_, 20)) continue;
      const net::sock_t c = net::accept_one(listener_);
      if (c == net::kNoSocket) continue;
      serve(c);
      net::close_socket(c);
    }
  }

  static size_t content_length(const std::string& head) {
    std::string low = head;
    for (char& ch : low)
      if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    const size_t at = low.find("content-length:");
    return at == npos ? 0 : static_cast<size_t>(std::strtoul(low.c_str() + at + 15, nullptr, 10));
  }

  static const char* reason_for(int status) {
    switch (status) {
      case 200: return "OK";
      case 401: return "Unauthorized";
      case 500: return "Internal Server Error";
      case 503: return "Service Unavailable";
      default: return "Whatever";
    }
  }

  void serve(net::sock_t c) {
    std::string in;
    char buf[8192];
    size_t head_end = npos;
    size_t length = 0;
    const std::int64_t give_up = now() + 5000;
    for (;;) {
      if (head_end == npos) {
        head_end = in.find("\r\n\r\n");
        if (head_end != npos) length = content_length(in.substr(0, head_end));
      }
      if (head_end != npos && in.size() >= head_end + 4 + length) break;
      if (quit_ || now() > give_up) return;
      if (!net::readable_within(c, 20)) continue;
      const int n = static_cast<int>(recv(c, buf, static_cast<int>(sizeof buf), 0));
      if (n <= 0) return;
      in.append(buf, static_cast<size_t>(n));
    }
    Canned a;
    size_t mine = 0;
    {
      std::lock_guard<std::mutex> lk(mu_);
      if (!answers_.empty()) a = answers_[std::min(next_, answers_.size() - 1)];
      next_++;
      Seen s;
      s.head = in.substr(0, head_end);
      s.body = in.substr(head_end + 4, length);
      seen_.push_back(s);
      mine = seen_.size() - 1;
    }
    holding_ = true;
    bool left = false;
    const std::int64_t until = now() + a.delay_ms;
    while (now() < until && !quit_ && !left) {
      if (!net::readable_within(c, 10)) continue;
      const int n = static_cast<int>(recv(c, buf, static_cast<int>(sizeof buf), 0));
      if (n <= 0) {
        left = true;
        std::lock_guard<std::mutex> lk(mu_);
        seen_[mine].left_early = true;
        seen_[mine].left_at = now();
      }
    }
    holding_ = false;
    if (left || a.hang_up) return;
    std::string head = "HTTP/1.1 " + std::to_string(a.status) + " " + reason_for(a.status) + "\r\n";
    head += "Content-Type: application/json; charset=utf-8\r\nServer: llama.cpp (a stand-in)\r\n";
    std::string body = a.body;
    if (a.chunked) {
      head += "Transfer-Encoding: chunked\r\n";
      std::string out;
      const size_t third = body.size() / 3 + 1;
      for (size_t at = 0; at < body.size(); at += third) {
        const std::string part = body.substr(at, third);
        char size[24];
        std::snprintf(size, sizeof size, "%lx", static_cast<unsigned long>(part.size()));
        out += std::string(size) + ";a=b\r\n" + part + "\r\n";
      }
      out += "0\r\n\r\n";
      body = out;
    } else {
      head += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    }
    head += "Connection: close\r\n\r\n";
    net::Conn conn(c);
    conn.send_all(head + body);
  }

  net::sock_t listener_ = net::kNoSocket;
  int port_ = 0;
  std::thread thread_;
  std::atomic<bool> quit_{false};
  std::atomic<bool> holding_{false};
  std::mutex mu_;
  std::vector<Canned> answers_;
  size_t next_ = 0;
  std::vector<Seen> seen_;
};

// Takes what the advisor has until there are n, for at most ms; the takes
// that brought something are counted in `handed`.
std::vector<Suggestion> gather(Advisor& adv, size_t n, int ms, int* handed = nullptr) {
  std::vector<Suggestion> got;
  soon(
      [&] {
        const auto t = adv.take();
        if (!t.empty() && handed) ++*handed;
        got.insert(got.end(), t.begin(), t.end());
        return got.size() >= n;
      },
      ms);
  return got;
}

// The request.

TEST(request_layers_steadiest_first) {
  const Options o;
  const Context c = kitchen();
  const std::string body = request_body(c, {}, o);
  const Value v = parse(body);
  const Value& messages = v["messages"];
  CHECK(messages.size() == 2);
  CHECK(messages[0]["role"].as_string() == "system");
  CHECK(messages[1]["role"].as_string() == "user");
  const std::string sys = system_of(body);
  const size_t i = sys.find("You advise Tifa"), p = sys.find(c.persona), a = sys.find(c.area), w = sys.find(c.working),
               f = sys.find(c.focus);
  CHECK(i == 0);
  CHECK(p != npos && a != npos && w != npos && f != npos);
  CHECK(i < p && p < a && a < w && w < f);
  CHECK(user_of(body) == c.question);  // the question last, in a message of its own
  CHECK(v["temperature"].is_number() && v["temperature"].as_number(-1) == 0);
  CHECK(v["cache_prompt"].as_bool(false));
  CHECK(v["max_tokens"].as_number() == o.max_tokens);
  CHECK(v["stream"].type() == Value::Bool && !v["stream"].as_bool(true));
  CHECK(v["chat_template_kwargs"]["enable_thinking"].type() == Value::Bool && !v["chat_template_kwargs"]["enable_thinking"].as_bool(true));
  CHECK(!v.has("model"));
  const Value& format = v["response_format"];
  CHECK(format["type"].as_string() == "json_schema");
  const Value& schema = format["json_schema"]["schema"];
  CHECK(schema["type"].as_string() == "object");
  CHECK(schema["properties"]["action"]["type"].as_string() == "string");
  CHECK(schema["properties"]["action"]["maxLength"].as_number() == o.action_chars);
  CHECK(schema["properties"]["confidence"]["type"].as_string() == "integer");
  CHECK(schema["properties"]["confidence"]["minimum"].as_number(-1) == 0 && schema["properties"]["confidence"]["maximum"].as_number() == 100);
  CHECK(schema["properties"]["reason"]["maxLength"].as_number() == o.reason_chars);
  // llama-server's grammar writes the properties in the order the request
  // lists them: the action first, then how sure, then why.
  const size_t props = body.find("\"properties\":{");
  const size_t pa = body.find("\"action\":", props), pc = body.find("\"confidence\":", props), pr = body.find("\"reason\":", props);
  CHECK(props != npos && pa < pc && pc < pr && pr != npos);
  const Value& required = schema["required"];
  CHECK(required.size() == 3 && required[0].as_string() == "action" && required[1].as_string() == "confidence" &&
        required[2].as_string() == "reason");
}

TEST(request_leaves_out_empty_layers) {
  Context c;
  c.persona = "persona text 1234";
  c.focus = "  focus text 5678\n";
  const std::string body = request_body(c, {}, Options());
  const std::string sys = system_of(body);
  CHECK(has(sys, "persona text 1234") && has(sys, "focus text 5678"));
  CHECK(!has(sys, "This area") && !has(sys, "Around her now"));
  CHECK(user_of(body) == "What could she do next?");  // no question: the usual one
  Options own;
  own.instructions = "Be brief.";
  CHECK(system_of(request_body(c, {}, own)).find("Be brief.") == 0);
}

TEST(request_names_what_was_suggested) {
  const Options o;
  const Context c = kitchen();
  const std::string b1 = request_body(c, {}, o);
  const std::string b2 = request_body(c, {"step back from the stove"}, o);
  const std::string b3 = request_body(c, {"step back from the stove", "ask Jay to move the kettle"}, o);
  // The layers are the same each time, so the server reads them once.
  CHECK(system_of(b1) == system_of(b2) && system_of(b2) == system_of(b3));
  CHECK(user_of(b2).find(c.question) == 0);  // and the question too
  CHECK(has(user_of(b2), "Already suggested:\n- step back from the stove\n"));
  CHECK(has(user_of(b2), "Suggest something different."));
  CHECK(has(user_of(b3), "- step back from the stove\n- ask Jay to move the kettle\n"));
}

TEST(request_choices_are_the_only_answers) {
  Context c = kitchen();
  c.choices = {"look at the kettle", "go to Jay", "leave the kitchen"};
  const std::string b = request_body(c, {"go to Jay"}, Options());
  const Value v = parse(b);
  const Value& action = v["response_format"]["json_schema"]["schema"]["properties"]["action"];
  const Value& list = action["enum"];
  CHECK(list.size() == 2 && list[0].as_string() == "look at the kettle" && list[1].as_string() == "leave the kitchen");
  CHECK(!action.has("maxLength"));
  const std::string u = user_of(b);
  CHECK(has(u, "Already suggested:\n- go to Jay"));
  CHECK(has(u, "Choose one of the rest:\n- look at the kettle\n- leave the kitchen"));
  CHECK(has(user_of(request_body(c, {}, Options())), "Choose one of:\n- look at the kettle\n- go to Jay\n- leave the kitchen"));
}

TEST(request_without_a_reason) {
  Options o;
  o.reason_chars = 0;
  o.model = "qwen3-8b";
  const Value v = parse(request_body(kitchen(), {}, o));
  const Value& schema = v["response_format"]["json_schema"]["schema"];
  CHECK(!schema["properties"].has("reason"));
  CHECK(schema["required"].size() == 2);
  CHECK(!has(v["messages"][0]["content"].as_string(), "reason"));
  CHECK(v["model"].as_string() == "qwen3-8b");
}

// The answer.

TEST(parse_reads_a_suggestion) {
  Suggestion s;
  std::string err;
  CHECK(parse_answer(answer_with("step back from the stove", 85, "it burned her before"), s, err));
  CHECK(s.action == "step back from the stove" && s.confidence == 85 && s.reason == "it burned her before");
  CHECK(s.read == 40 && s.cached == 900 && s.tokens == 30);
  // Without llama-server's timings, its usage.
  Value message = Value::object();
  message.set("content", "{\"action\":\"wave\",\"confidence\":60,\"reason\":\"hello\"}");
  Value choice = Value::object();
  choice.set("message", message).set("finish_reason", "stop");
  Value details = Value::object();
  details.set("cached_tokens", 900);
  Value usage = Value::object();
  usage.set("prompt_tokens", 1000).set("completion_tokens", 20).set("prompt_tokens_details", details);
  Value b = Value::object();
  b.set("choices", Value::array().push(choice)).set("usage", usage);
  Suggestion t;
  CHECK(parse_answer(b.dump(), t, err));
  CHECK(t.action == "wave" && t.read == 100 && t.cached == 900 && t.tokens == 20);
}

TEST(parse_mends_the_percent) {
  auto percent = [](const std::string& c) {
    Suggestion s;
    std::string err;
    parse_answer(answer_content("{\"action\":\"wave\",\"confidence\":" + c + ",\"reason\":\"r\"}"), s, err);
    return s.confidence;
  };
  CHECK(percent("85") == 85);
  CHECK(percent("0.85") == 85);  // a fraction given for a percent
  CHECK(percent("1") == 1);
  CHECK(percent("150") == 100);
  CHECK(percent("-3") == 0);
  CHECK(percent("\"70%\"") == 70);
  CHECK(percent("\"high\"") == 0);
}

TEST(parse_says_why_not) {
  Suggestion s;
  std::string err;
  CHECK(!parse_answer(answer_content("", "stop", "Let me think about the kettle..."), s, err));
  CHECK_MSG(has(err, "--reasoning off"), err);
  CHECK(!parse_answer(answer_content("{\"action\":\"step ba", "length"), s, err));
  CHECK_MSG(has(err, "max_tokens"), err);
  CHECK(!parse_answer("{\"error\":{\"code\":400,\"message\":\"the request exceeds the available context size\"}}", s, err));
  CHECK_MSG(has(err, "exceeds the available context size"), err);
  CHECK(!parse_answer("<html>Bad Gateway</html>", s, err));
  CHECK_MSG(has(err, "not JSON"), err);
  CHECK(!parse_answer(answer_content("{\"confidence\":50}"), s, err));
  CHECK_MSG(has(err, "no action"), err);
  CHECK(!parse_answer(answer_content("I would step back."), s, err));
  CHECK_MSG(has(err, "not the JSON asked for"), err);
  // A server without the grammar, or a model that thinks aloud.
  CHECK(parse_answer(answer_content("```json\n{\"action\":\"wave\",\"confidence\":60,\"reason\":\"hi\"}\n```"), s, err));
  CHECK(s.action == "wave");
  CHECK(parse_answer(answer_content("<think>the kettle...</think>\n{\"action\":\"look\",\"confidence\":70,\"reason\":\"r\"}"), s, err));
  CHECK(s.action == "look" && s.confidence == 70);
}

// The advisor, against the stand-in.

TEST(suggestions_come_one_at_a_time) {
  FakeServer server;
  CHECK(server.up());
  server.script({ok("step back from the stove", 300), ok("ask Jay to move the kettle", 300), ok("watch the kettle from the door", 300)});
  Advisor adv(local(server.port()));
  const std::uint64_t id = adv.ask(kitchen());
  CHECK(id != 0);
  int handed = 0;
  const auto got = gather(adv, 3, 10000, &handed);
  CHECK(got.size() == 3);
  CHECK_MSG(handed == 3, std::to_string(handed));  // each handed over as it came, not all at the end
  if (got.size() == 3) {
    CHECK(got[0].action == "step back from the stove" && got[1].action == "ask Jay to move the kettle" &&
          got[2].action == "watch the kettle from the door");
    for (size_t i = 0; i < 3; ++i) CHECK(got[i].context == id && got[i].index == static_cast<int>(i) + 1);
    CHECK(got[0].confidence == 80 && got[0].reason == "it is close" && got[0].read == 40 && got[0].cached == 900);
    CHECK(got[0].seconds >= 0.25);
  }
  const auto seen = server.seen();
  CHECK(seen.size() == 3);
  if (seen.size() == 3) {
    CHECK(seen[0].head.find("POST /v1/chat/completions HTTP/1.1\r\n") == 0);
    CHECK(has(seen[0].head, "\r\nAuthorization: Bearer sekrit\r\n"));
    CHECK(has(seen[0].head, "\r\nContent-Type: application/json\r\n"));
    CHECK(user_of(seen[0].body) == "What could she do next?");
    CHECK(has(user_of(seen[1].body), "- step back from the stove"));
    CHECK(has(user_of(seen[2].body), "- step back from the stove\n- ask Jay to move the kettle"));
    CHECK(system_of(seen[0].body) == system_of(seen[2].body));
  }
  CHECK(soon([&] { return !adv.status().busy; }, 2000));
  const Status st = adv.status();
  CHECK(st.context == id && st.given == 3 && st.wanted == 3 && st.requests == 3 && st.failed == 0);
  CHECK(st.reachable && st.error.empty());
  CHECK(adv.take().empty());
  const std::string log = adv.take_log();
  CHECK_MSG(has(log, "context " + std::to_string(id) + ", 1 of 3: \"step back from the stove\" 80%"), log);
  CHECK(adv.take_log().empty());
}

TEST(a_new_situation_supersedes_the_old) {
  FakeServer server;
  server.script({ok("step back from the stove", 8000), ok("say hello to Jay"), ok("sit down at the table"), ok("ask Jay what he reads")});
  Advisor adv(local(server.port()));
  const auto first = adv.ask(kitchen());
  CHECK(soon([&] { return server.holding(); }, 3000));  // the first request is with the server
  Context jay = kitchen();
  jay.focus = "Jay, reading at the table. He looks up and smiles at her.";
  const std::int64_t asked = now();
  const auto second = adv.ask(jay);
  CHECK(second != first);
  // The first request is dropped at once, so the server stops working on it.
  CHECK(soon([&] { const auto s = server.seen(); return !s.empty() && s[0].left_early; }, 2000));
  const auto seen0 = server.seen().front();
  CHECK_MSG(seen0.left_at - asked < 1000, std::to_string(seen0.left_at - asked) + " ms");
  const auto got = gather(adv, 3, 10000);
  CHECK(got.size() == 3);
  for (const auto& s : got) CHECK(s.context == second);
  if (!got.empty()) CHECK(got[0].action == "say hello to Jay" && got[0].index == 1);
  const auto seen = server.seen();
  CHECK(seen.size() == 4);
  if (seen.size() == 4) CHECK(has(system_of(seen[1].body), jay.focus) && user_of(seen[1].body) == jay.question);
}

TEST(what_is_queued_for_an_old_situation_is_let_go) {
  FakeServer server;
  server.script({ok("step back from the stove"), ok("ask Jay to move the kettle", 3000)});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(soon([&] { return adv.status().given == 1; }, 5000));  // one queued, not taken
  Context jay = kitchen();
  jay.focus = "Jay.";
  const auto second = adv.ask(jay);
  sleep_ms(100);
  for (const auto& s : adv.take()) CHECK(s.context == second);
}

TEST(the_same_situation_keeps_its_number) {
  FakeServer server;
  server.script({ok("step back", 200), ok("call Jay", 200), ok("leave the kitchen", 200)});
  Advisor adv(local(server.port()));
  const auto first = adv.ask(kitchen());
  for (int i = 0; i < 20; ++i) {  // every frame, as an app may
    CHECK(adv.ask(kitchen()) == first);
    sleep_ms(10);
  }
  CHECK(gather(adv, 3, 10000).size() == 3);
  CHECK(adv.ask(kitchen()) == first);
  sleep_ms(300);
  CHECK(server.count() == 3);  // never asked again
  adv.stop();
  CHECK(adv.ask(kitchen()) != first);  // after a stop the same situation is a new one
}

TEST(stop_drops_the_request) {
  FakeServer server;
  server.script({ok("step back", 8000)});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(soon([&] { return server.holding(); }, 3000));
  const std::int64_t stopped = now();
  adv.stop();
  CHECK(!adv.status().busy);
  CHECK(soon([&] { const auto s = server.seen(); return !s.empty() && s[0].left_early; }, 2000));
  CHECK(server.seen().front().left_at - stopped < 1000);
  sleep_ms(300);
  CHECK(adv.take().empty());
  CHECK(server.count() == 1);
}

TEST(an_unreachable_server_is_tried_again) {
  int port = 0;
  {
    FakeServer probe;  // a free port, closed again: nothing listens on it now
    port = probe.port();
  }
  Options o = local(port);
  o.connect_ms = 500;
  Advisor adv(o);
  const auto id = adv.ask(kitchen());
  CHECK(soon([&] { return adv.status().failed >= 2; }, 6000));  // tried, and tried again
  Status st = adv.status();
  CHECK(st.busy && !st.reachable && st.given == 0);
  CHECK_MSG(has(st.error, "cannot connect to 127.0.0.1:" + std::to_string(port)) && has(st.error, "trying again in 0.2 s"), st.error);
  FakeServer server(port);
  CHECK(server.up());
  server.script({ok("step back"), ok("call Jay"), ok("leave the kitchen")});
  const auto got = gather(adv, 3, 6000);
  CHECK(got.size() == 3);
  if (!got.empty()) CHECK(got[0].context == id);
  st = adv.status();
  CHECK(st.reachable && st.error.empty() && st.given == 3);
}

TEST(a_wrong_key_is_given_up) {
  FakeServer server;
  Canned no;
  no.status = 401;
  no.body = "{\"error\":{\"code\":401,\"message\":\"Invalid API Key\",\"type\":\"authentication_error\"}}";
  server.script({no});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(soon([&] { return !adv.status().busy; }, 3000));
  sleep_ms(500);  // time to try again, were it to
  const Status st = adv.status();
  CHECK(server.count() == 1);
  CHECK_MSG(has(st.error, "said 401: Invalid API Key") && has(st.error, "given up"), st.error);
  CHECK(st.reachable && st.given == 0 && st.failed == 1 && st.requests == 1);
  CHECK(adv.take().empty());
}

TEST(a_loading_server_is_waited_for) {
  FakeServer server;
  Canned loading;
  loading.status = 503;
  loading.body = "{\"error\":{\"code\":503,\"message\":\"Loading model\",\"type\":\"unavailable_error\"}}";
  server.script({loading, ok("step back"), ok("call Jay"), ok("leave the kitchen")});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(gather(adv, 3, 6000).size() == 3);
  const Status st = adv.status();
  CHECK(st.requests == 4 && st.failed == 1 && st.error.empty());
  CHECK(has(adv.take_log(), "said 503: Loading model; trying again"));
}

TEST(a_chunked_answer_is_read) {
  FakeServer server;
  Canned c = ok("look at the kettle");
  c.chunked = true;
  server.script({c});
  Options o = local(server.port());
  o.suggestions = 1;
  Advisor adv(o);
  adv.ask(kitchen());
  const auto got = gather(adv, 1, 5000);
  CHECK(got.size() == 1 && got[0].action == "look at the kettle");
}

TEST(a_hang_up_is_tried_again) {
  FakeServer server;
  Canned gone;
  gone.hang_up = true;
  server.script({gone, ok("step back"), ok("call Jay"), ok("leave the kitchen")});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(gather(adv, 3, 6000).size() == 3);
  CHECK(adv.status().failed == 1);
  CHECK(has(adv.take_log(), "hung up without answering"));
}

TEST(a_slow_answer_runs_out_of_time) {
  FakeServer server;
  server.script({ok("too late", 4000), ok("in time")});
  Options o = local(server.port());
  o.answer_ms = 1000;
  o.suggestions = 1;
  Advisor adv(o);
  adv.ask(kitchen());
  const auto got = gather(adv, 1, 6000);
  CHECK(got.size() == 1 && got[0].action == "in time");
  const auto seen = server.seen();
  CHECK(!seen.empty() && seen[0].left_early);
  CHECK(adv.status().failed == 1);
  CHECK(has(adv.take_log(), "no answer within 1 s"));
}

TEST(a_repeat_ends_the_situation) {
  FakeServer server;
  server.script({ok("wave at Jay"), ok("Wave at Jay.")});
  Advisor adv(local(server.port()));
  adv.ask(kitchen());
  CHECK(soon([&] { return !adv.status().busy; }, 5000));
  CHECK(adv.take().size() == 1);
  CHECK(server.count() == 2);
  const Status st = adv.status();
  CHECK(st.given == 1 && st.wanted == 3 && st.failed == 0);
  CHECK(has(adv.take_log(), "again: it has no more to give"));
}

TEST(the_choices_are_ranked) {
  FakeServer server;
  server.script({ok("go to Jay"), ok("look at the kettle"), ok("leave the kitchen")});
  Options o = local(server.port());
  o.suggestions = 5;
  Advisor adv(o);
  Context c = kitchen();
  c.choices = {"look at the kettle", " go to Jay ", "", "look at the kettle", "leave the kitchen"};  // three, once tidied
  adv.ask(c);
  CHECK(adv.status().wanted == 3);
  const auto got = gather(adv, 3, 6000);
  CHECK(got.size() == 3);
  if (got.size() == 3) CHECK(got[0].action == "go to Jay" && got[1].action == "look at the kettle" && got[2].action == "leave the kitchen");
  const auto seen = server.seen();
  CHECK(seen.size() == 3);
  if (seen.size() == 3) {
    const Value second = parse(seen[1].body);
    const Value& list = second["response_format"]["json_schema"]["schema"]["properties"]["action"]["enum"];
    CHECK(list.size() == 2 && list[0].as_string() == "look at the kettle" && list[1].as_string() == "leave the kitchen");
    const Value third = parse(seen[2].body);
    CHECK(third["response_format"]["json_schema"]["schema"]["properties"]["action"]["enum"].size() == 1);
  }
  // A server that ignores the grammar gives something else: given up.
  FakeServer loose;
  loose.script({ok("dance on the table")});
  Advisor adv2(local(loose.port()));
  adv2.ask(c);
  CHECK(soon([&] { return !adv2.status().busy; }, 5000));
  CHECK(adv2.take().empty());
  CHECK_MSG(has(adv2.status().error, "not one of the choices left"), adv2.status().error);
}

TEST(a_card_is_her_own_form_asked_once_and_returned_whole) {
  // Tifa on the Quest 19: her own question about a thing, answered once in
  // a form of her own (Context::schema). The request carries her form as
  // the answer's grammar and her instructions as its first layer; the one
  // suggestion that comes back carries the JSON object the model wrote.
  const std::string form = "{\"type\":\"object\",\"properties\":{\"a_name\":{\"type\":\"string\",\"enum\":[\"kettle\",\"stove\",\"unknown\"]},"
                           "\"b_sure\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":100}},\"required\":[\"a_name\",\"b_sure\"],\"additionalProperties\":false}";
  FakeServer server;
  Canned card;
  card.body = answer_content("{\"a_name\":\"kettle\",\"b_sure\":85}");
  card.delay_ms = 100;
  server.script({card});
  Options o = local(server.port());
  o.suggestions = 3;
  Advisor adv(o);
  Context c = kitchen();
  c.question = "What is this thing? What is it for?";
  c.schema = form;
  c.instructions = "She describes a thing to you. Say what it is.";
  const std::uint64_t id = adv.ask(c);
  CHECK(id != 0 && adv.status().wanted == 1);
  const auto got = gather(adv, 1, 6000);
  CHECK(got.size() == 1);
  if (got.size() == 1) {
    const Value a = parse(got[0].answer);
    CHECK(got[0].context == id && got[0].index == 1 && got[0].action.empty() && got[0].reason.empty());
    CHECK_MSG(a["a_name"].as_string() == "kettle" && a["b_sure"].as_number() == 85, got[0].answer);
  }
  CHECK(soon([&] { return !adv.status().busy; }, 2000));
  CHECK(adv.status().requests == 1 && adv.status().given == 1 && adv.status().failed == 0);
  const auto seen = server.seen();
  CHECK(seen.size() == 1);
  if (seen.size() == 1) {
    const Value body = parse(seen[0].body);
    CHECK(body["response_format"]["json_schema"]["name"].as_string() == "card");
    const Value& names = body["response_format"]["json_schema"]["schema"]["properties"]["a_name"]["enum"];
    CHECK(names.size() == 3 && names[0].as_string() == "kettle");
    CHECK(body["max_tokens"].as_number() == 240);
    CHECK_MSG(system_of(seen[0].body).find("She describes a thing to you. Say what it is.\n\nWho she is:\n") == 0, system_of(seen[0].body));
    CHECK(user_of(seen[0].body) == "What is this thing? What is it for?");
    // The layers of a card are her own words, and are titled so.
    const std::string sys = system_of(seen[0].body);
    CHECK_MSG(has(sys, "\n\nWhere she is, in her words:\n") && has(sys, "\n\nWhat she is doing and what her body can do, in her words:\n") &&
                  has(sys, "\n\nThe thing in front of her, in her words:\n") && !has(sys, "In her focus:"),
              sys);
  }
  CHECK(has(adv.take_log(), "her card: {\"a_name\":\"kettle\",\"b_sure\":85}"));
  // The same situation without the form is another situation.
  Context plain = c;
  plain.schema.clear();
  CHECK(!plain.same_as(c));
  // A form that is not JSON: given up before anything is sent.
  FakeServer idle;
  Advisor adv2(local(idle.port()));
  Context bad = c;
  bad.schema = "not a schema";
  adv2.ask(bad);
  CHECK(soon([&] { return !adv2.status().busy; }, 3000));
  CHECK_MSG(has(adv2.status().error, "the card's schema is not a JSON object"), adv2.status().error);
  CHECK(idle.seen().empty() && adv2.take().empty());
  // An answer that is not JSON is no card.
  Suggestion s;
  std::string err;
  CHECK(!parse_card(answer_content("a kettle, I think"), s, err) && has(err, "not the JSON asked for"));
  CHECK(parse_card(answer_content("{\"a_name\":\"stove\"}"), s, err) && parse(s.answer)["a_name"].as_string() == "stove" && s.action.empty());
  // Through the C API: the form as an object or as text, the answer as text.
  FakeServer third;
  third.script({card, card});
  const std::string port = std::to_string(third.port());
  tifa_advisor* h = tifa_advisor_create(("{\"host\":\"127.0.0.1\",\"port\":" + port + ",\"key\":\"sekrit\",\"retry_ms\":200}").c_str());
  CHECK(h != nullptr);
  if (!h) return;
  for (int as_text = 0; as_text < 2; ++as_text) {
    Value situation = Value::object();
    situation.set("persona", c.persona).set("focus", as_text ? "the silver kettle" : "the kettle").set("question", c.question).set("instructions", c.instructions);
    if (as_text) situation.set("schema", form);
    else situation.set("schema", parse(form));
    const unsigned long long n = tifa_advisor_ask(h, situation.dump().c_str());
    CHECK(n > 0);
    std::vector<Value> cards;
    soon(
        [&] {
          const Value t = parse(tifa_advisor_take(h));
          for (const auto& x : t["suggestions"].items()) cards.push_back(x);
          return !cards.empty();
        },
        5000);
    CHECK(cards.size() == 1);
    if (cards.size() == 1) CHECK_MSG(parse(cards[0]["answer"].as_string())["a_name"].as_string() == "kettle" && cards[0]["action"].as_string().empty(), cards[0].dump());
  }
  CHECK(tifa_advisor_ask(h, "{\"schema\": 7}") == 0 && has(tifa_advisor_last_error(), "\"schema\" should be a JSON schema"));
  tifa_advisor_destroy(h);
}

TEST(a_card_carries_her_picture_before_her_words_and_never_its_name) {
  // 19 November: the model on the Pi is to be one that sees. Her picture of
  // the thing rides in her question as an image (a data URL), before the
  // words; a situation without one is sent as it always was.
  const std::string form = "{\"type\":\"object\",\"properties\":{\"a_name\":{\"type\":\"string\",\"enum\":[\"kettle\",\"stove\",\"unknown\"]}},"
                           "\"required\":[\"a_name\"],\"additionalProperties\":false}";
  const std::string png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==";
  FakeServer server;
  Canned card;
  card.body = answer_content("{\"a_name\":\"stove\"}");
  card.delay_ms = 50;
  server.script({card});
  Advisor adv(local(server.port()));
  Context c = kitchen();
  c.question = "What is this thing?";
  c.schema = form;
  c.instructions = "Look at her picture first.";
  c.picture = png;
  const std::uint64_t id = adv.ask(c);
  CHECK(id != 0);
  const auto got = gather(adv, 1, 6000);
  CHECK(got.size() == 1 && parse(got[0].answer)["a_name"].as_string() == "stove");
  const auto seen = server.seen();
  CHECK(seen.size() == 1);
  if (seen.size() == 1) {
    const Value body = parse(seen[0].body);
    const Value& parts = body["messages"][1]["content"];
    CHECK_MSG(parts.is_array() && parts.size() == 2, seen[0].body);
    if (parts.is_array() && parts.size() == 2) {
      CHECK(parts[0]["type"].as_string() == "image_url" && parts[0]["image_url"]["url"].as_string() == "data:image/png;base64," + png);
      CHECK(parts[1]["type"].as_string() == "text" && parts[1]["text"].as_string() == "What is this thing?");
    }
    CHECK(body["messages"][0]["content"].is_string() && system_of(seen[0].body).find("Look at her picture first.") == 0);
  }
  CHECK(has(adv.take_log(), "for a card, her picture with it ("));
  // The same situation without the picture is another situation.
  Context blind = c;
  blind.picture.clear();
  CHECK(!blind.same_as(c));
  // Through the C API: "picture" in a situation, base64 text and nothing else.
  FakeServer second;
  Canned again;
  again.body = answer_content("{\"a_name\":\"kettle\"}");
  second.script({again});
  tifa_advisor* h = tifa_advisor_create(("{\"host\":\"127.0.0.1\",\"port\":" + std::to_string(second.port()) + ",\"retry_ms\":200}").c_str());
  CHECK(h != nullptr);
  if (!h) return;
  Value situation = Value::object();
  situation.set("persona", c.persona).set("focus", c.focus).set("question", c.question).set("schema", form).set("picture", png);
  CHECK(tifa_advisor_ask(h, situation.dump().c_str()) > 0);
  CHECK(soon([&] { return second.seen().size() == 1; }, 5000));
  if (second.seen().size() == 1) {
    const Value body = parse(second.seen()[0].body);
    CHECK(body["messages"][1]["content"].is_array() && body["messages"][1]["content"][0]["image_url"]["url"].as_string() == "data:image/png;base64," + png);
  }
  situation.set("picture", "0007_stove.png");  // a file's name is not a picture
  CHECK(tifa_advisor_ask(h, situation.dump().c_str()) == 0 && has(tifa_advisor_last_error(), "base64"));
  tifa_advisor_destroy(h);
}

TEST(it_quits_at_once) {
  FakeServer server;
  server.script({ok("step back", 10000)});
  std::unique_ptr<Advisor> adv(new Advisor(local(server.port())));
  adv->ask(kitchen());
  CHECK(soon([&] { return server.holding(); }, 3000));
  const std::int64_t t = now();
  adv.reset();
  CHECK_MSG(now() - t < 1000, std::to_string(now() - t) + " ms");
}

// The C API.

TEST(c_api_round_trip) {
  FakeServer server;
  server.script({ok("step back from the stove", 100), ok("ask Jay to move the kettle", 100)});
  CHECK(std::string(tifa_advisor_version()).find("tifa_advisor") == 0);
  const std::string port = std::to_string(server.port());
  tifa_advisor* h = tifa_advisor_create(
      ("{\"host\":\"127.0.0.1\",\"port\":" + port + ",\"key\":\"sekrit\",\"suggestions\":2,\"retry_ms\":200}").c_str());
  CHECK(h != nullptr);
  if (!h) return;
  const Context k = kitchen();
  Value situation = Value::object();
  situation.set("persona", k.persona).set("area", k.area).set("working", k.working).set("focus", k.focus).set("question", k.question);
  const unsigned long long id = tifa_advisor_ask(h, situation.dump().c_str());
  CHECK(id > 0);
  CHECK(tifa_advisor_ask(h, situation.dump().c_str()) == id);
  std::vector<Value> got;
  soon(
      [&] {
        const Value t = parse(tifa_advisor_take(h));
        for (const auto& s : t["suggestions"].items()) got.push_back(s);
        return got.size() >= 2;
      },
      5000);
  CHECK(got.size() == 2);
  if (got.size() == 2) {
    CHECK(got[0]["action"].as_string() == "step back from the stove" && got[1]["action"].as_string() == "ask Jay to move the kettle");
    CHECK(got[0]["context"].as_number() == static_cast<double>(id) && got[0]["index"].as_number() == 1 && got[1]["index"].as_number() == 2);
    CHECK(got[0]["confidence"].as_number() == 80 && got[0]["reason"].as_string() == "it is close");
    CHECK(got[0]["read"].as_number() == 40 && got[0]["cached"].as_number() == 900 && got[0]["tokens"].as_number() == 30);
    CHECK(got[0]["seconds"].as_number() >= 0.1);
  }
  CHECK(soon([&] { return !parse(tifa_advisor_status(h))["busy"].as_bool(true); }, 2000));
  const Value st = parse(tifa_advisor_status(h));
  CHECK(st["context"].as_number() == static_cast<double>(id) && st["given"].as_number() == 2 && st["wanted"].as_number() == 2);
  CHECK(st["requests"].as_number() == 2 && st["failed"].as_number() == 0 && st["reachable"].as_bool(false) && st["error"].as_string().empty());
  const std::string log = tifa_advisor_take_log(h);
  CHECK_MSG(has(log, "context " + std::to_string(id)) && has(log, "step back from the stove"), log);
  CHECK(std::string(tifa_advisor_take_log(h)).empty());
  CHECK(std::string(tifa_advisor_take(h)) == "{\"suggestions\":[]}");
  // Situations that are not.
  CHECK(tifa_advisor_ask(h, "not json") == 0 && !std::string(tifa_advisor_last_error()).empty());
  CHECK(tifa_advisor_ask(h, "{\"focus\":\"the kettle\",\"mood\":\"wary\"}") == 0);
  CHECK(has(tifa_advisor_last_error(), "\"mood\""));
  CHECK(tifa_advisor_ask(h, "{\"choices\":\"go\"}") == 0);
  CHECK(tifa_advisor_ask(h, "{\"focus\":3}") == 0);
  CHECK(tifa_advisor_ask(h, nullptr) == 0);
  tifa_advisor_stop(h);
  tifa_advisor_destroy(h);
  // Options that are not.
  CHECK(tifa_advisor_create("{\"keyfile\":\"tifa-llm.key\"}") == nullptr);
  CHECK(has(tifa_advisor_last_error(), "unknown option \"keyfile\""));
  CHECK(tifa_advisor_create("{\"port\":\"8080\"}") == nullptr);
  CHECK(tifa_advisor_create("{\"suggestions\":0}") == nullptr);
  CHECK(tifa_advisor_create("{\"host\":\" \"}") == nullptr);
  CHECK(tifa_advisor_create("{\"key\":\"two words\"}") == nullptr);
  CHECK(tifa_advisor_create("{\"key_file\":\"no-such-folder/tifa-llm.key\"}") == nullptr);
  CHECK(has(tifa_advisor_last_error(), "cannot read the key file"));
  CHECK(tifa_advisor_create("[1,2]") == nullptr);
  // The key from a file, as the app keeps it.
  const char* key_path = "tifa_advisor_tests.key";
  {
    std::ofstream f(key_path, std::ios::binary);
    f << "  0123abcd\n";
  }
  FakeServer keyed;
  keyed.script({ok("wave")});
  h = tifa_advisor_create(("{\"host\":\"127.0.0.1\",\"port\":" + std::to_string(keyed.port()) + ",\"key_file\":\"" + key_path +
                           "\",\"suggestions\":1}")
                              .c_str());
  CHECK(h != nullptr);
  if (h) {
    CHECK(tifa_advisor_ask(h, "{\"focus\":\"Jay\"}") > 0);
    CHECK(soon([&] { return keyed.count() == 1; }, 3000));
    if (keyed.count() == 1) CHECK(has(keyed.seen()[0].head, "\r\nAuthorization: Bearer 0123abcd\r\n"));
    tifa_advisor_destroy(h);
  }
  std::remove(key_path);
  // No options at all: the defaults, nothing sent until asked.
  h = tifa_advisor_create(nullptr);
  CHECK(h != nullptr);
  tifa_advisor_destroy(h);
  tifa_advisor_destroy(nullptr);
  CHECK(std::string(tifa_advisor_take(nullptr)) == "{\"suggestions\":[]}");
}

// The real server.

std::string plain(std::string s) {
  for (char& ch : s)
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
  return s;
}

TEST(live_server) {
  const char* live = std::getenv("TIFA_ADVISOR_LIVE");
  if (!live || !*live) {
    std::printf("  skipped: set TIFA_ADVISOR_LIVE=host:port (and TIFA_ADVISOR_KEY_FILE) to ask the real server\n");
    ++g_skipped;
    return;
  }
  const std::string where = live;
  const size_t colon = where.rfind(':');
  Options o;
  o.host = colon == npos ? where : where.substr(0, colon);
  if (colon != npos) o.port = std::atoi(where.c_str() + colon + 1);
  if (const char* key_file = std::getenv("TIFA_ADVISOR_KEY_FILE")) {
    std::ifstream f(key_file, std::ios::binary);
    std::ostringstream text;
    text << f.rdbuf();
    o.key = text.str();
    while (!o.key.empty() && (o.key.back() == '\n' || o.key.back() == '\r' || o.key.back() == ' ')) o.key.pop_back();
    CHECK_MSG(!o.key.empty(), std::string("no key in ") + key_file);
  }
  Advisor adv(o);
  const std::int64_t t0 = now();
  const auto id = adv.ask(kitchen());
  std::vector<Suggestion> got;
  soon(
      [&] {
        for (const auto& s : adv.take()) {
          got.push_back(s);
          std::printf("  live: %d of 3 after %.1f s: \"%s\" %d%%, %s (read %d, cached %d, wrote %d, %.1f s)\n", s.index,
                      (now() - t0) / 1000.0, s.action.c_str(), s.confidence, s.reason.c_str(), s.read, s.cached, s.tokens, s.seconds);
          std::fflush(stdout);
        }
        const Status st = adv.status();
        return got.size() >= 3 || (!st.busy && st.failed > 0);
      },
      360000);
  const Status st = adv.status();
  CHECK_MSG(got.size() == 3, st.error);
  for (size_t i = 0; i < got.size(); ++i) {
    CHECK(got[i].context == id && got[i].index == static_cast<int>(i) + 1);
    CHECK(!got[i].action.empty() && got[i].confidence >= 0 && got[i].confidence <= 100 && !got[i].reason.empty());
    for (size_t j = 0; j < i; ++j) CHECK(plain(got[i].action) != plain(got[j].action));
  }
  // The second and third read mostly from the server's prompt cache.
  if (got.size() == 3) CHECK_MSG(got[1].cached > got[1].read && got[2].cached > got[2].read,
                                 std::to_string(got[1].read) + "/" + std::to_string(got[1].cached) + " " + std::to_string(got[2].read) +
                                     "/" + std::to_string(got[2].cached));
  // A situation dropped for a newer one brings nothing; the newer one's
  // suggestion is one of its choices.
  Context jay = kitchen();
  jay.focus = "Jay, reading at the table. He looks up and smiles at her.";
  adv.ask(jay);
  sleep_ms(3000);
  Context cookies = kitchen();
  cookies.focus = "The plate of cookies on the table, next to the red cup.";
  cookies.choices = {"take a cookie", "offer Jay a cookie", "leave the cookies alone"};
  const auto third = adv.ask(cookies);
  const std::int64_t t1 = now();
  std::vector<Suggestion> later;
  soon(
      [&] {
        const auto t = adv.take();
        later.insert(later.end(), t.begin(), t.end());
        return !later.empty() || (!adv.status().busy && adv.status().failed > 0);
      },
      240000);
  CHECK_MSG(!later.empty(), adv.status().error);
  for (const auto& s : later) {
    CHECK(s.context == third);
    CHECK(s.action == "take a cookie" || s.action == "offer Jay a cookie" || s.action == "leave the cookies alone");
    std::printf("  live: the newer situation after %.1f s: \"%s\" %d%%, %s (read %d, cached %d)\n", (now() - t1) / 1000.0,
                s.action.c_str(), s.confidence, s.reason.c_str(), s.read, s.cached);
  }
  adv.stop();
  const std::string log = adv.take_log();
  std::printf("%s", log.c_str());
}

}  // namespace

// Quest 29: understanding. A sentence goes as a card whose form allows only her phrases, her needs, a thing and a
// "not"; the meaning comes back in her words; anything off her lists is dropped.
TEST(understanding_turns_a_sentence_into_her_words) {
  const std::vector<std::string> phrases = {"come here", "stop", "careful", "thank you"};
  const std::vector<std::string> needs = {"for sitting on", "for washing hands", "for washing clothes"};
  const std::vector<std::vector<std::string>> says = {{"sit", "sit down", "a seat"}, {"wash my hands", "wash up"}, {}};
  // q45c: the form asks first whether they want anything at all (its properties are written in the order their
  // names sort in: asks, need, negated, thing); her phrases are not in it.
  const std::string schema = tifa::advisor::understand_schema(phrases, needs);
  const Value form = parse(schema);
  CHECK(form["properties"]["asks"]["type"].as_string() == "boolean" && !form["properties"].has("phrase"));
  CHECK(form["properties"]["need"]["enum"].size() == 4 && form["properties"]["need"]["enum"][1].as_string() == "for washing hands" &&
        form["properties"]["need"]["enum"][3].as_string() == "none");
  CHECK(form["required"].size() == 4 && !form["additionalProperties"].as_bool());
  CHECK(schema.find("\"asks\"") < schema.find("\"need\"") && schema.find("\"need\"") < schema.find("\"negated\"") &&
        schema.find("\"negated\"") < schema.find("\"thing\""));
  CHECK(schema.find("come here") == std::string::npos);
  // The instructions list her needs, each with the ways it is said, and examples only with needs she has.
  const std::string ins = tifa::advisor::understand_instructions(needs, says);
  CHECK_MSG(ins.find("- for sitting on: sit, sit down, a seat\n") != std::string::npos && ins.find("- for washing hands: wash my hands, wash up\n") != std::string::npos &&
                ins.find("- for washing clothes\n") != std::string::npos,
            ins);
  CHECK_MSG(ins.find("\"my hands are all sticky\" gives {\"asks\":true,\"need\":\"for washing hands\",\"negated\":false,\"thing\":\"hands\"}") != std::string::npos, ins);
  CHECK_MSG(ins.find("could really use a coffee") == std::string::npos, ins);  // "for coffee" is none of these needs
  CHECK(ins.find("thanks a lot") != std::string::npos && ins.find("don't open that door") != std::string::npos);
  FakeServer server;
  Canned card;
  card.body = answer_content("{\"asks\":true,\"need\":\"for washing hands\",\"negated\":false,\"thing\":\"hands\"}");
  card.delay_ms = 50;
  server.script({card});
  Options o = tifa::advisor::understand_options("127.0.0.1", server.port());
  CHECK(o.suggestions == 1 && o.reason_chars == 0 && o.answer_ms >= 45000);  // q45c: long enough to read the card once, cold
  Advisor adv(o);
  const std::uint64_t id = adv.ask(tifa::advisor::understand_context("where can I wash my hands", phrases, needs, says));
  CHECK(id != 0);
  const auto got = gather(adv, 1, 6000);
  CHECK(got.size() == 1);
  if (got.size() == 1) {
    tifa::advisor::Meaning m;
    std::string err;
    CHECK_MSG(tifa::advisor::parse_meaning(got[0].answer, phrases, needs, m, err), err);
    CHECK(m.asks && m.phrase.empty() && m.need == "for washing hands" && m.thing == "hands" && !m.negated);
  }
  const auto seen = server.seen();
  CHECK(seen.size() == 1);
  if (seen.size() == 1) {
    CHECK_MSG(has(user_of(seen[0].body), "where can I wash my hands"), user_of(seen[0].body));
    CHECK_MSG(has(seen[0].body, "for sitting on: sit, sit down, a seat") && has(seen[0].body, "\"asks\""), seen[0].body.substr(0, 400));
  }
  // A need with asks false is no need ("thank you so much": the first card said for food); "don't touch the oven":
  // a thing and a not; an answer off her lists (a server with no grammar) keeps only what is hers; the first card's
  // answer (no asks) is read as before.
  tifa::advisor::Meaning m;
  std::string err;
  CHECK(tifa::advisor::parse_meaning("{\"asks\":false,\"need\":\"for sitting on\",\"negated\":false,\"thing\":\"\"}", phrases, needs, m, err));
  CHECK(!m.asks && m.need.empty());
  CHECK(tifa::advisor::parse_meaning("{\"asks\":false,\"need\":\"none\",\"negated\":true,\"thing\":\"the oven\"}", phrases, needs, m, err));
  CHECK(m.need.empty() && m.thing == "the oven" && m.negated);
  CHECK(tifa::advisor::parse_meaning("{\"asks\":true,\"need\":\"for flying\",\"negated\":false,\"thing\":\"\"}", phrases, needs, m, err));
  CHECK(m.asks && m.need.empty());
  CHECK(tifa::advisor::parse_meaning("{\"phrase\":\"careful\",\"need\":\"for sitting on\",\"thing\":\"\",\"negated\":false}", phrases, needs, m, err));
  CHECK(m.asks && m.phrase == "careful" && m.need == "for sitting on");
  CHECK(!tifa::advisor::parse_meaning("not json", phrases, needs, m, err) && !err.empty());
  // The C API gives the same, for the headset: her needs as words, or with the ways each is said.
  const Value c = parse(tifa_advisor_understand_context("sit down please", "[\"stop\"]", "[\"for sitting on\"]"));
  CHECK(c["question"].as_string() == "The person said: \"sit down please\"" && !c["schema"].as_string().empty() &&
        c["schema"].as_string().find("stop") == std::string::npos);
  const Value c2 = parse(tifa_advisor_understand_context("sit down please", "[]", "[{\"need\":\"for sitting on\",\"says\":[\"sit\",\"a seat\"]},\"for a rest\"]"));
  CHECK_MSG(c2["instructions"].as_string().find("- for sitting on: sit, a seat\n- for a rest\n") != std::string::npos, c2["instructions"].as_string());
  CHECK(parse(c2["schema"].as_string())["properties"]["need"]["enum"].size() == 3);
  const Value r = parse(tifa_advisor_parse_meaning("{\"asks\":true,\"need\":\"for sitting on\",\"negated\":false,\"thing\":\"\"}", "[]",
                                                   "[{\"need\":\"for sitting on\",\"says\":[\"sit\"]}]"));
  CHECK(r["ok"].as_bool() && r["need"].as_string() == "for sitting on" && r["asks"].as_bool());
  const Value r2 = parse(tifa_advisor_parse_meaning("{\"asks\":false,\"need\":\"for sitting on\",\"negated\":false,\"thing\":\"\"}", "[]", "[\"for sitting on\"]"));
  CHECK(r2["ok"].as_bool() && r2["need"].as_string().empty() && !r2["asks"].as_bool());
  // The understanding server's options as the headset makes its advisor from them: understand_options, as JSON
  // that tifa_advisor_create takes (TifaUnderstand adds the key or key_file to it, as TifaAdvisor has them).
  const Value uo = parse(tifa_advisor_understand_options("", 0));
  CHECK(uo["host"].as_string() == "192.168.0.7" && uo["port"].as_number() == 8083 && uo["suggestions"].as_number() == 1 && uo["reason_chars"].as_number() == 0);
  const Value uo2 = parse(tifa_advisor_understand_options("10.0.0.9", 9000));
  CHECK(uo2["host"].as_string() == "10.0.0.9" && uo2["port"].as_number() == 9000);
  tifa_advisor* made = tifa_advisor_create(tifa_advisor_understand_options("127.0.0.1", 9));
  CHECK_MSG(made != nullptr, tifa_advisor_last_error());
  if (made != nullptr) tifa_advisor_destroy(made);
  Value keyed = parse(tifa_advisor_understand_options("127.0.0.1", 9));
  keyed.set("key", "abc123");
  tifa_advisor* made2 = tifa_advisor_create(keyed.dump().c_str());
  CHECK_MSG(made2 != nullptr, tifa_advisor_last_error());
  if (made2 != nullptr) tifa_advisor_destroy(made2);
}

int main() {
  std::string err;
  if (!net::net_start(err)) {  // Winsock, for the stand-in server
    std::printf("%s\n", err.c_str());
    return 1;
  }
  std::printf("tifa_advisor_tests: %s\n", tifa_advisor_version());
  for (const auto& t : tests()) {
    const int before = g_failures;
    t.fn();
    std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    std::fflush(stdout);
  }
  std::printf("\n%zu tests, %d checks, %d failures, %d skipped\n", tests().size(), g_checks, g_failures, g_skipped);
  return g_failures == 0 ? 0 : 1;
}
