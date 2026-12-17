// The library's tests (Tifa on the Quest, phase 1): the C API through the
// shared library tifa_native, as the Unity app on the headset uses it. The
// mind's own behaviour is tifa_tests' business; here: she is created from
// options, answers the wire's lines in process, her journal and her speech
// come back on the reply, the typed commands answer as the window does, she
// saves and wakes, and bad options are refused with a reason.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "tifa/c_api.h"
#include "tifa/json_min.h"
#include "tifa/words.h"

#ifndef TIFA_SOURCE_DIR
#define TIFA_SOURCE_DIR "."
#endif

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                 \
  do {                                                              \
    ++g_checks;                                                     \
    if (!(cond)) {                                                  \
      ++g_failures;                                                 \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                               \
  } while (0)

#define CHECK_MSG(cond, msg)                                                                         \
  do {                                                                                               \
    ++g_checks;                                                                                      \
    if (!(cond)) {                                                                                   \
      ++g_failures;                                                                                  \
      std::printf("  FAIL %s:%d  %s  (%s)\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); \
    }                                                                                                \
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

std::string src(const char* rel) { return std::string(TIFA_SOURCE_DIR) + "/" + rel; }

// A path inside a JSON string (Tifa on the Quest 2: on Windows the memory
// file's path from TEMP has backslashes, which JSON reads as escapes, and
// the options were refused there: "options: bad escape").
std::string in_json(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '\\' || c == '"') o += '\\';
    o += c;
  }
  return o;
}

std::string temp_memory_path() {
#ifdef _WIN32
  const char* dir = std::getenv("TEMP");
  return std::string(dir ? dir : ".") + "\\tifa-native-test-memory.json";
#else
  return "/tmp/tifa-native-test-memory.json";
#endif
}

// The fake world's kitchen, one tick: the stove, the ball and Jo, the room's
// corners and the doorway, the body fine. Jo says a word when told to.
std::string observation(int t, float x, float y, const char* heard = nullptr) {
  std::string o = "{\"t\":" + std::to_string(t) + ",\"place\":0,\"x\":" + std::to_string(x) + ",\"y\":" + std::to_string(y) +
                  ",\"extent\":{\"xmin\":0,\"xmax\":20,\"ymin\":0,\"ymax\":10},\"view\":{\"x\":1.0,\"y\":0.0,\"fov\":360},"
                  "\"sightings\":["
                  "{\"x\":6.0,\"y\":5.0,\"qualities\":[{\"key\":\"kind\",\"tag\":\"object\"},{\"key\":\"shape\",\"tag\":\"box\"},{\"key\":\"color\",\"tag\":\"silver\"},{\"key\":\"size\",\"num\":0.6}]},"
                  "{\"x\":3.0,\"y\":8.0,\"qualities\":[{\"key\":\"kind\",\"tag\":\"object\"},{\"key\":\"shape\",\"tag\":\"round\"},{\"key\":\"color\",\"tag\":\"red\"},{\"key\":\"size\",\"num\":0.2}]},"
                  "{\"x\":7.2,\"y\":5.6,\"qualities\":[{\"key\":\"kind\",\"tag\":\"person\"},{\"key\":\"face\",\"tag\":\"jo\"},{\"key\":\"shape\",\"tag\":\"upright\"},{\"key\":\"size\",\"num\":0.9},{\"key\":\"state\",\"tag\":\"normal\"}],\"facing\":[-1,0]}"
                  "],\"heard\":[";
  if (heard != nullptr) o += std::string("{\"x\":7.2,\"y\":5.6,\"word\":\"") + heard + "\"}";
  o += "],\"corners\":[{\"x\":0,\"y\":0},{\"x\":0,\"y\":10},{\"x\":10,\"y\":0},{\"x\":10,\"y\":10}],\"doorways\":[[10,4,10,6]],"
       "\"body\":{\"battery\":90.0,\"docked\":false,\"pain\":0,\"contact\":false,\"collision\":false,\"pushed\":false,\"stop\":false},\"world\":\"sim\"}";
  return o;
}

bool parse(const std::string& text, tifa::json::Value& v) {
  std::string err;
  return tifa::json::Value::parse(text, v, err);
}

TEST(she_is_created_from_options_and_answers_the_wires_lines_in_process) {
  const std::string mem = temp_memory_path();
  std::remove(mem.c_str());
  const std::string options = "{\"memory\":\"" + in_json(mem) + "\",\"web\":\"" + in_json(src("bridge/web-sample.json")) + "\",\"worldview\":\"" + in_json(src("worldview.json")) +
                              "\",\"seed\":7,\"speak_on_reply\":true}";
  tifa_bridge* h = tifa_bridge_create(options.c_str());
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h == nullptr) return;
  CHECK(std::string(tifa_bridge_version()).find("tifa") == 0);
  // What the bridge window prints at start: her birth, her worldview, the pretend internet.
  const std::string log = tifa_bridge_take_log(h);
  CHECK_MSG(log.find("a new Tifa is born") != std::string::npos, log);
  CHECK_MSG(log.find("her worldview:") != std::string::npos && log.find("the pretend internet: ") != std::string::npos, log);
  CHECK(std::string(tifa_bridge_take_log(h)).empty());  // taken
  // Ticks: an intent each, with the journal lines since the last one.
  bool any_journal = false, any_speak = false;
  std::string last_act;
  for (int t = 0; t < 40; ++t) {
    const char* heard = t == 3 ? "Tifa, come here" : (t == 5 ? "how are you" : nullptr);
    const std::string reply = tifa_bridge_exchange(h, observation(t, 2.f, 5.f, heard).c_str());
    tifa::json::Value v;
    CHECK_MSG(parse(reply, v) && v.has("act") && v.has("journal") && v.has("feelings") && v.has("mood"), reply.substr(0, 200));
    if (!v.has("act")) break;
    last_act = v["act"].as_string();
    any_journal = any_journal || !v["journal"].items().empty();
    if (v.has("speak")) {
      any_speak = true;
      CHECK_MSG(!v["speak"].as_string().empty() && v["speak"].as_string() == v["text"].as_string(), reply.substr(0, 300));
    }
  }
  CHECK(any_journal);
  CHECK_MSG(any_speak, "asked how she is, she answers: the line is on the reply for the world to say");
  // The cmd lines of the wire, in process.
  tifa::json::Value v;
  CHECK(parse(tifa_bridge_exchange(h, "{\"cmd\":\"say\"}"), v) && v.has("say") && !v["say"].as_string().empty());
  CHECK(parse(tifa_bridge_exchange(h, "{\"cmd\":\"state\"}"), v) && v.has("state") && v.has("gaze") && v["gaze"].as_string().find("rooms: ") != std::string::npos);
  CHECK(parse(tifa_bridge_exchange(h, "{\"cmd\":\"journal\",\"n\":5}"), v) && v.has("journal"));
  CHECK(parse(tifa_bridge_exchange(h, "{\"cmd\":\"console\",\"words\":\"memory\"}"), v) && v["text"].as_string().find("Tifa remembers") == 0);
  CHECK(parse(tifa_bridge_exchange(h, "not json"), v) && v.has("error"));
  CHECK(parse(tifa_bridge_exchange(h, "{\"cmd\":\"dance\"}"), v) && v.has("error"));
  // The typed commands, as text.
  const std::string state = tifa_bridge_console(h, "state");
  CHECK_MSG(state.find("feelings:") != std::string::npos && state.find("rooms: 1 known") != std::string::npos && state.find("temperament:") != std::string::npos, state);
  // Her drive is charity (Tifa on the Quest 2): the want, the means at hand (Jo is here), the tallies.
  CHECK_MSG(state.find("wanting to help: ") != std::string::npos && state.find("(someone is here, should they need me: content)") != std::string::npos &&
                state.find("; the world's clock started again 0 times") != std::string::npos,
            state);
  CHECK(std::string(tifa_bridge_console(h, "memory")).find("Tifa remembers") == 0);
  CHECK(std::string(tifa_bridge_console(h, "sources")).find("No sites read yet") != std::string::npos || std::string(tifa_bridge_console(h, "sources")).find("read ") != std::string::npos);
  CHECK(std::string(tifa_bridge_console(h, "help")).find("say | journal") == 0);
  CHECK(std::string(tifa_bridge_console(h, "dance")).find("I don't know \"dance\"") == 0);
  CHECK(std::string(tifa_bridge_console(h, "journal")).find("t=") != std::string::npos);
  // Saved and woken: the same Tifa, with what she knows.
  tifa_bridge_save(h, "the test");
  CHECK_MSG(std::string(tifa_bridge_take_log(h)).find("[saved memory: the test]") != std::string::npos, "the save is logged");
  tifa_bridge_destroy(h);  // saves again, as when the world disconnects
  std::ifstream saved(mem.c_str());
  CHECK(saved.good());
  tifa_bridge* again = tifa_bridge_create(options.c_str());
  CHECK_MSG(again != nullptr, tifa_bridge_last_error());
  if (again != nullptr) {
    const std::string log2 = tifa_bridge_take_log(again);
    CHECK_MSG(log2.find("Tifa woke up from") != std::string::npos, log2);
    CHECK(std::string(tifa_bridge_console(again, "memory")).find("Tifa remembers 0 things") == std::string::npos);
    tifa_bridge_destroy(again);
  }
  std::remove(mem.c_str());
}

TEST(bad_options_are_refused_with_a_reason_and_no_handle) {
  CHECK(tifa_bridge_create("{\"seed\":\"seven\"}") == nullptr);
  CHECK_MSG(std::string(tifa_bridge_last_error()).find("seed should be a number") != std::string::npos, tifa_bridge_last_error());
  CHECK(tifa_bridge_create("{\"dance\":1}") == nullptr);
  CHECK(std::string(tifa_bridge_last_error()).find("unknown option: dance") != std::string::npos);
  CHECK(tifa_bridge_create("{\"web\":\"/no/such/file.json\"}") == nullptr);
  CHECK_MSG(std::string(tifa_bridge_last_error()).find("--web:") != std::string::npos, tifa_bridge_last_error());
  CHECK(tifa_bridge_create("{\"type\":\"XYZW\"}") == nullptr);
  CHECK_MSG(std::string(tifa_bridge_last_error()).find("--type:") != std::string::npos, tifa_bridge_last_error());
  // No options at all: a newborn with the built-in worldview, no memory file.
  tifa_bridge* h = tifa_bridge_create("");
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h != nullptr) {
    CHECK(std::string(tifa_bridge_console(h, "save")).find("No memory file") == 0);
    tifa::json::Value v;
    CHECK(parse(tifa_bridge_exchange(h, observation(0, 2.f, 5.f).c_str()), v) && v.has("act"));
    tifa_bridge_destroy(h);
  }
  // Nothing crashes on a null handle.
  CHECK(std::string(tifa_bridge_exchange(nullptr, "{}")).find("error") != std::string::npos);
  CHECK(std::string(tifa_bridge_console(nullptr, "state")).empty());
  tifa_bridge_save(nullptr, "x");
  tifa_bridge_destroy(nullptr);
}

// A world whose eyes keep pictures (Tifa on the Quest 16): one box a step
// and a half off, a reader there; the box's sighting carries a picture's
// handle when the eyes have kept one; on the dock when told to.
std::string study_observation(int t, const char* picture, bool docked) {
  std::string o = "{\"t\":" + std::to_string(t) +
                  ",\"place\":0,\"x\":2.0,\"y\":5.0,\"extent\":{\"xmin\":0,\"xmax\":10,\"ymin\":0,\"ymax\":10},\"view\":{\"x\":1.0,\"y\":0.0,\"fov\":360},"
                  "\"reader\":true,\"reader_on\":true,\"sightings\":["
                  "{\"x\":3.5,\"y\":5.0,\"qualities\":[{\"key\":\"kind\",\"tag\":\"object\"},{\"key\":\"shape\",\"tag\":\"upright\"},{\"key\":\"color\",\"tag\":\"brown\"},"
                  "{\"key\":\"size\",\"num\":0.9}]";
  if (picture != nullptr) o += std::string(",\"picture\":\"") + picture + "\"";
  o += std::string("}],\"heard\":[],\"body\":{\"battery\":") + (docked ? "40.0" : "90.0") + ",\"docked\":" + (docked ? "true" : "false") +
       ",\"pain\":0,\"contact\":false,\"collision\":false,\"pushed\":false,\"stop\":false},\"world\":\"sim\"}";
  return o;
}

TEST(the_bridge_is_the_stand_in_reader_for_a_world_whose_eyes_keep_pictures) {
  // Quest 16: she wishes for a picture, the world's eyes keep one and name
  // it on the sighting; asleep on the dock she sends it; the bridge, the
  // stand-in reader, answers study_ticks later with the pretend internet's
  // pages about what the handle says the picture shows, and she has a name.
  tifa_bridge* h = tifa_bridge_create("{\"seed\":7,\"study_ticks\":2,\"reader_wrong\":0,\"stray_page\":0}");
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h == nullptr) return;
  tifa_bridge_take_log(h);
  const char* handle = "0001_coat-stand.png";
  int t = 0;
  bool wished = false;
  for (; t < 60 && !wished; ++t) {
    tifa::json::Value v;
    CHECK(parse(tifa_bridge_exchange(h, study_observation(t, nullptr, false).c_str()), v));
    wished = v["picture"].as_bool();
  }
  CHECK(wished);
  std::string journal;
  auto take = [&](const std::string& reply, tifa::json::Value& v) {
    if (!parse(reply, v)) return false;
    for (const auto& line : v["journal"].items()) journal += line.as_string() + "\n";
    return true;
  };
  tifa::json::Value v;
  CHECK(take(tifa_bridge_exchange(h, study_observation(t++, handle, false).c_str()), v));
  CHECK_MSG(journal.find("my eyes kept a picture of") != std::string::npos, journal);
  // The dock: asleep, the picture goes out once her memory is tidied; the answer two ticks on.
  bool sent = false;
  std::string sent_text;
  for (int k = 0; k < 16 && !sent; ++k) {
    CHECK(take(tifa_bridge_exchange(h, study_observation(t++, nullptr, true).c_str()), v));
    if (v["act"].as_string() == "study") {
      sent = true;
      sent_text = v["text"].as_string();
    }
  }
  CHECK_MSG(sent && sent_text == handle, journal);
  const std::string log = tifa_bridge_take_log(h);
  CHECK_MSG(log.find("the reader takes her picture 0001_coat-stand.png: 3 pages") != std::string::npos, log);
  for (int k = 0; k < 4; ++k) CHECK(take(tifa_bridge_exchange(h, study_observation(t++, nullptr, true).c_str()), v));
  CHECK_MSG(journal.find("3 of 3 sites call it a coat stand. I will call it the big brown coat stand: that is read, not tried or confirmed") != std::string::npos, journal);
  CHECK_MSG(journal.find("read on thingpedia.example: coat stands are for hanging coats on") != std::string::npos, journal);
  tifa_bridge_destroy(h);
  // A picture whose handle says nothing, and a bridge told to be no reader: no answer, and she lets it be for the night.
  for (const char* options : {"{\"seed\":7,\"study_ticks\":2}", "{\"seed\":7,\"study_ticks\":2,\"no_reader\":true}"}) {
    tifa_bridge* g = tifa_bridge_create(options);
    CHECK_MSG(g != nullptr, tifa_bridge_last_error());
    if (g == nullptr) continue;
    const bool mute = std::string(options).find("no_reader") != std::string::npos;
    const char* odd = mute ? handle : "picture-with-no-name";
    int tt = 0;
    bool w = false;
    for (; tt < 60 && !w; ++tt) {
      tifa::json::Value r;
      CHECK(parse(tifa_bridge_exchange(g, study_observation(tt, nullptr, false).c_str()), r));
      w = r["picture"].as_bool();
    }
    std::string j;
    tifa::json::Value r;
    CHECK(parse(tifa_bridge_exchange(g, study_observation(tt++, odd, false).c_str()), r));
    int studies = 0;
    for (int k = 0; k < 70; ++k) {
      CHECK(parse(tifa_bridge_exchange(g, study_observation(tt++, nullptr, true).c_str()), r));
      studies += r["act"].as_string() == "study" ? 1 : 0;
      for (const auto& line : r["journal"].items()) j += line.as_string() + "\n";
    }
    CHECK_MSG(studies == 1 && j.find("the reader did not answer about my picture of") != std::string::npos && j.find("call it") == std::string::npos, j);
    tifa_bridge_destroy(g);
  }
}

}  // namespace

// A world with an advisor (Tifa on the Quest 19): one silver box a step
// off, her advisor there and reachable; `advice` is what came back from the
// language model since the last line, as the Unity app hands it over.
std::string advisor_observation(int t, const std::string& advice, bool on = true, const std::string& more = "") {
  std::string o = "{\"t\":" + std::to_string(t) +
                  ",\"place\":0,\"x\":2.0,\"y\":5.0,\"extent\":{\"xmin\":0,\"xmax\":10,\"ymin\":0,\"ymax\":10},\"view\":{\"x\":1.0,\"y\":0.0,\"fov\":360},"
                  "\"advisor\":true" +
                  (on ? ",\"advisor_on\":true" : "") + more +
                  ",\"sightings\":["
                  "{\"x\":3.0,\"y\":5.0,\"qualities\":[{\"key\":\"kind\",\"tag\":\"object\"},{\"key\":\"shape\",\"tag\":\"box\"},{\"key\":\"color\",\"tag\":\"silver\"},"
                  "{\"key\":\"size\",\"num\":0.9}]}]";
  if (!advice.empty()) o += ",\"advice\":[" + advice + "]";
  o += ",\"heard\":[],\"body\":{\"battery\":90.0,\"docked\":false,\"pain\":0,\"contact\":false,\"collision\":false,\"pushed\":false,\"stop\":false},\"world\":\"sim\"}";
  return o;
}

TEST(her_question_goes_out_on_the_wire_and_the_language_models_answer_comes_back_as_a_card) {
  // Quest 19: with an advisor in the observation her mind asks about the
  // thing in front of her, in her own words ("ask" on the reply, which the
  // Unity app carries to the Pi with the console's "card schema" and "card
  // instructions"); the model's answer comes back in "advice", as it wrote
  // it, and she has a name and what the thing is for, as her advisor's word.
  tifa_bridge* h = tifa_bridge_create("{\"seed\":7,\"linger_ticks\":300,\"ask_wait_ticks\":600}");
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h == nullptr) return;
  tifa::json::Value schema;
  CHECK(parse(tifa_bridge_console(h, "card schema"), schema) && schema["properties"]["a_name"]["enum"].size() > 60);
  CHECK(std::string(tifa_bridge_console(h, "card instructions")).find("You are the advisor of Tifa") == 0);
  // 19 November: for a question that carries her picture, the same with a word on the picture.
  const std::string plain_say = tifa_bridge_console(h, "card instructions"), picture_say = tifa_bridge_console(h, "card instructions picture");
  CHECK(plain_say.find("picture") == std::string::npos && picture_say.find("look at it first, and name what it shows") != std::string::npos &&
        picture_say.size() > plain_say.size() && picture_say.find("a_name: what the thing most likely is") != std::string::npos);
  // 21 November: Wikipedia in her sleep: the title of her name's article, and the first layer for the model that reads it.
  CHECK(std::string(tifa_bridge_console(h, "wiki title stove")) == "Kitchen stove" && std::string(tifa_bridge_console(h, "wiki title ball")) == "Ball");
  CHECK(std::string(tifa_bridge_console(h, "wiki instructions")).find("You read Wikipedia for Tifa") == 0);
  std::string journal, asked, question, focus, working, area;
  auto take = [&](const std::string& reply, tifa::json::Value& v) {
    if (!parse(reply, v)) return false;
    for (const auto& line : v["journal"].items()) journal += line.as_string() + "\n";
    return true;
  };
  tifa::json::Value v;
  int t = 0, waits = 0;
  for (; t < 40 && asked.empty(); ++t) {
    CHECK(take(tifa_bridge_exchange(h, advisor_observation(t, "").c_str()), v));
    asked = v["ask"]["id"].as_string();
    question = v["ask"]["question"].as_string();
    focus = v["ask"]["focus"].as_string();
    working = v["ask"]["working"].as_string();
    area = v["ask"]["area"].as_string();
  }
  CHECK_MSG(!asked.empty(), journal);
  CHECK_MSG(question.find("What is this thing? What is it for?") == 0 && focus.find("a big silver box") != std::string::npos && focus.find("I have no name for it") != std::string::npos, focus);
  CHECK_MSG(working.find("I cannot grasp, lift or carry anything.") != std::string::npos && area.find("I am in ") == 0, working + " | " + area);
  CHECK_MSG(journal.find("I ask my advisor") != std::string::npos, journal);
  // She stays with it while the Pi thinks (a minute here): her hand does not go to it.
  for (int k = 0; k < 20; ++k, ++t) {
    CHECK(take(tifa_bridge_exchange(h, advisor_observation(t, "").c_str()), v));
    const std::string act = v["act"].as_string();
    CHECK_MSG(act != "touch" && act != "touch-carefully" && act != "push", act);
    if (act == "wait") ++waits;
    CHECK(v["ask"]["id"].as_string().empty());  // asked once
  }
  CHECK_MSG(waits >= 15, std::to_string(waits));
  CHECK_MSG(journal.find("while my advisor answers") != std::string::npos, journal);
  // The answer, as the model wrote it (the app hands it over as text).
  const std::string answer = "{\\\"a_name\\\":\\\"fridge\\\",\\\"b_sure\\\":80,\\\"c_kind_of\\\":\\\"appliances\\\",\\\"d_for\\\":\\\"keeping food cold\\\",\\\"e_found_in\\\":\\\"kitchen\\\","
                             "\\\"f_push\\\":\\\"stays\\\",\\\"g_touch\\\":\\\"safe\\\",\\\"h_can_use\\\":\\\"no\\\",\\\"i_need\\\":\\\"no\\\",\\\"j_fits\\\":\\\"yes\\\"}";
  CHECK(take(tifa_bridge_exchange(h, advisor_observation(t++, "{\"asked\":\"" + asked + "\",\"answer\":\"" + answer + "\"}").c_str()), v));
  CHECK_MSG(journal.find("my advisor takes the big silver box for a fridge (80% sure): I will call it the big silver fridge. That is its word: I think so, not tried or confirmed") != std::string::npos, journal);
  CHECK_MSG(journal.find("my advisor says fridges are safe to touch; are for keeping food cold; are found in the kitchen; stay where they are when pushed; are appliances") != std::string::npos, journal);
  for (int k = 0; k < 3; ++k) CHECK(take(tifa_bridge_exchange(h, advisor_observation(t++, "").c_str()), v));
  const std::string memory = tifa_bridge_console(h, "memory");
  CHECK_MSG(memory.find("big silver fridge") != std::string::npos, memory);
  const std::string sources = tifa_bridge_console(h, "sources");
  CHECK_MSG(sources.find("my advisor") != std::string::npos, sources);
  tifa_bridge_destroy(h);
  // An advisor that cannot be reached now: she asks nothing, and the thing stays mundane to her for now.
  tifa_bridge* g = tifa_bridge_create("{\"seed\":7}");
  CHECK(g != nullptr);
  if (g == nullptr) return;
  journal.clear();
  for (int k = 0; k < 40; ++k) {
    CHECK(take(tifa_bridge_exchange(g, advisor_observation(k, "", false).c_str()), v));
    CHECK(v["ask"]["id"].as_string().empty());
  }
  CHECK_MSG(journal.find("it stays mundane to me for now") != std::string::npos, journal);
  tifa_bridge_destroy(g);
  // A mind told not to understand: the Quest 18 mind, whatever the body says of an advisor.
  tifa_bridge* q = tifa_bridge_create("{\"seed\":7,\"no_understanding\":true}");
  CHECK(q != nullptr);
  if (q == nullptr) return;
  journal.clear();
  for (int k = 0; k < 40; ++k) {
    CHECK(take(tifa_bridge_exchange(q, advisor_observation(k, "").c_str()), v));
    CHECK(v["ask"]["id"].as_string().empty());
  }
  CHECK_MSG(journal.find("advisor") == std::string::npos, journal);
  tifa_bridge_destroy(q);
}

TEST(her_advisors_lane_reaches_her_through_the_wire_and_no_lane_is_the_q37_mind) {
  // Quest 23 (24 November): the app says its advisor holds a lane of
  // questions ("advisor_lane" in the observation) and when her voice is busy
  // ("speaking"). With the lane she asks and goes on with what she was
  // doing: she does not stand waiting. With no_lane (Unity's Slow Lane off)
  // she is the q37 mind: she stays with the thing while the Pi thinks.
  for (int off = 0; off < 2; ++off) {
    tifa_bridge* h = tifa_bridge_create(off ? "{\"seed\":7,\"linger_ticks\":300,\"ask_wait_ticks\":600,\"no_lane\":true}"
                                            : "{\"seed\":7,\"linger_ticks\":300,\"ask_wait_ticks\":600,\"answer_ticks\":38,\"doubt_ticks\":38}");
    CHECK_MSG(h != nullptr, tifa_bridge_last_error());
    if (h == nullptr) return;
    std::string journal, asked;
    tifa::json::Value v;
    int t = 0, waits = 0;
    for (; t < 40 && asked.empty(); ++t) {
      CHECK(parse(tifa_bridge_exchange(h, advisor_observation(t, "", true, ",\"advisor_lane\":3,\"speaking\":true").c_str()), v));
      for (const auto& line : v["journal"].items()) journal += line.as_string() + "\n";
      asked = v["ask"]["id"].as_string();
    }
    CHECK_MSG(!asked.empty(), journal);
    for (int k = 0; k < 20; ++k, ++t) {
      CHECK(parse(tifa_bridge_exchange(h, advisor_observation(t, "", true, ",\"advisor_lane\":3").c_str()), v));
      for (const auto& line : v["journal"].items()) journal += line.as_string() + "\n";
      const std::string act = v["act"].as_string();
      if (act == "wait") ++waits;
    }
    if (off) CHECK_MSG(waits >= 15 && journal.find("while my advisor answers") != std::string::npos, std::to_string(waits) + "\n" + journal);
    else CHECK_MSG(waits == 0 && journal.find("while my advisor answers") == std::string::npos && journal.find("I stay with") == std::string::npos, std::to_string(waits) + "\n" + journal);
    tifa_bridge_destroy(h);
  }
  // The options are numbers and a switch: anything else is refused, as for every option.
  CHECK(tifa_bridge_create("{\"seed\":7,\"answer_ticks\":\"long\"}") == nullptr);
}

TEST(someones_need_reaches_her_through_the_wire_and_no_needs_answered_is_the_q35b_mind) {
  // Quest 21 (23 November): what the headset's app sends, a need in Jo's
  // words; with no_needs_answered (Unity's Answer Needs off), words she does
  // not know, as on q35b.
  CHECK(std::string(tifa_bridge_version()).find("tifa 29 (T.I.F.A. q45") == 0);
  for (int off = 0; off < 2; ++off) {
    tifa_bridge* h = tifa_bridge_create(off ? "{\"seed\":7,\"no_needs_answered\":true}" : "{\"seed\":7}");
    CHECK_MSG(h != nullptr, tifa_bridge_last_error());
    if (h == nullptr) return;
    std::string journal, spoken;
    for (int t = 0; t < 12; ++t) {
      tifa::json::Value v;
      CHECK(parse(tifa_bridge_exchange(h, observation(t, 2.f, 5.f, t == 3 ? "Tifa, I need to sit down" : nullptr).c_str()), v));
      for (const auto& l : v["journal"].items()) journal += l.as_string() + "\n";
      if (v.has("text")) spoken += v["text"].as_string() + "\n";
    }
    if (off) {
      CHECK_MSG(journal.find("needs something") == std::string::npos && journal.find("I do not know those words") != std::string::npos, journal);
    } else {
      CHECK_MSG(journal.find("Jo needs something for sitting on") != std::string::npos && journal.find("I know of nothing for what Jo needs") != std::string::npos, journal);
      CHECK_MSG(spoken.find("I do not know of anything for that yet.") != std::string::npos, spoken);
    }
    tifa_bridge_destroy(h);
  }
}

TEST(her_reflection_lane_is_switched_on_through_the_wire_and_is_off_unless_said) {
  // Quest 24 (24 November): the app's Reflection Lane (on in Unity by default) sends "reflect": true; a body that
  // says nothing of it has the mind as it was. The bridge says so in its log when it is on.
  for (int on = 0; on < 2; ++on) {
    tifa_bridge* h = tifa_bridge_create(on ? "{\"seed\":7,\"reflect\":true}" : "{\"seed\":7}");
    CHECK_MSG(h != nullptr, tifa_bridge_last_error());
    if (h == nullptr) return;
    const std::string log = tifa_bridge_take_log(h);
    CHECK_MSG((log.find("her reflection lane is on") != std::string::npos) == (on == 1), log);
    tifa_bridge_destroy(h);
  }
  CHECK(std::string(tifa_bridge_version()).find("her reflection lane") != std::string::npos);
}

TEST(her_weighted_choice_is_switched_on_through_the_wire_with_her_warmth_and_is_off_unless_said) {
  // Quest 25 (25 November): the app's Weighted Choice (on in Unity by default) sends "soft_choice": true and, when
  // it is not the usual, "soft_warmth"; a body that says nothing of it has the mind as it was. The bridge says so in
  // its log when it is on, with her warmth. A warmth that is not a number is refused.
  const char* made[3] = {"{\"seed\":7}", "{\"seed\":7,\"soft_choice\":true}", "{\"seed\":7,\"soft_choice\":true,\"soft_warmth\":0.5}"};
  for (int k = 0; k < 3; ++k) {
    tifa_bridge* h = tifa_bridge_create(made[k]);
    CHECK_MSG(h != nullptr, tifa_bridge_last_error());
    if (h == nullptr) return;
    const std::string log = tifa_bridge_take_log(h);
    CHECK_MSG((log.find("her weighted choice is on") != std::string::npos) == (k > 0), log);
    if (k == 1) CHECK_MSG(log.find("her warmth: 1.00 of the usual") != std::string::npos, log);
    if (k == 2) CHECK_MSG(log.find("her warmth: 0.50 of the usual") != std::string::npos, log);
    tifa_bridge_destroy(h);
  }
  CHECK(tifa_bridge_create("{\"seed\":7,\"soft_choice\":true,\"soft_warmth\":\"warm\"}") == nullptr);
  CHECK(std::string(tifa_bridge_version()).find("her weighted choice") != std::string::npos);
  CHECK(std::string(tifa_bridge_version()).find("q45") != std::string::npos);
}

TEST(what_she_writes_as_she_takes_her_memory_up_reaches_the_log) {
  // Quest 27 (the user, 26 November: "The mend's line on headset"). On the headset her mind made her copies of a
  // person one as it took her memory up (Quest 26), and wrote so, but the bridge counted her journal as sent after
  // it: the line was in neither her journal file nor the log. Now what she writes as she takes it up goes to the log,
  // as her worldview's lines do. Here: a memory with Jo in it twice.
  const std::string mem = temp_memory_path() + ".q27.json";
  std::remove(mem.c_str());
  const std::string options = "{\"seed\":7,\"memory\":\"" + in_json(mem) + "\"}";
  tifa_bridge* h = tifa_bridge_create(options.c_str());
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h == nullptr) return;
  for (int t = 0; t < 4; ++t) tifa_bridge_exchange(h, observation(t, 2.f, 5.f).c_str());
  tifa_bridge_save(h, "the test");
  tifa_bridge_destroy(h);
  // Jo's record once more under a new number, as her copies were.
  {
    std::ifstream in(mem, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    tifa::json::Value v;
    CHECK(parse(text, v));
    tifa::json::Value m = v["memory"];
    tifa::json::Value ents = tifa::json::Value::array();
    int jo = -1;
    for (const auto& e : m["entities"].items()) {
      if (e["person"].as_bool()) jo = static_cast<int>(e["id"].as_number());
      ents.push(e);
    }
    CHECK(jo >= 0);
    if (jo < 0) return;
    const int id = static_cast<int>(m["entities"].size());
    tifa::json::Value copy = m["entities"][static_cast<size_t>(jo)];
    copy.set("id", id).set("lx", 8.0).set("ly", 2.0).set("last_seen", 1.0).set("seen", 2);
    ents.push(copy);
    m.set("entities", ents);
    v.set("memory", m);
    std::ofstream out(mem, std::ios::binary | std::ios::trunc);
    out << v.dump() << "\n";
  }
  h = tifa_bridge_create(options.c_str());
  CHECK_MSG(h != nullptr, tifa_bridge_last_error());
  if (h == nullptr) return;
  const std::string log = tifa_bridge_take_log(h);
  CHECK_MSG(log.find("Tifa woke up from") != std::string::npos && log.find("woke from a saved memory:") != std::string::npos, log);
  CHECK_MSG(log.find("taking up my memory, I went over the people I know: 1 record was a copy of someone I already knew, by their face (Jo): each is one person now") !=
                std::string::npos,
            log);
  // Only what she wrote as she took it up: nothing of the journal she woke with.
  CHECK_MSG(log.find("new: #") == std::string::npos, log);
  tifa_bridge_destroy(h);
  std::remove(mem.c_str());
  CHECK(std::string(tifa_bridge_version()).find("q45") != std::string::npos);
}

TEST(the_phrases_and_needs_she_knows_reach_the_headset_as_lists) {
  // Quest 29: the understanding server's two lists, as the headset's app gets them through the bridge.
  tifa::json::Value ph, nd;
  std::string err;
  CHECK(tifa::json::Value::parse(tifa_phrases_json(), ph, err) && ph.is_array() && ph.size() == tifa::all_phrases().size() && ph.size() > 20);
  CHECK(tifa::json::Value::parse(tifa_need_words_json(), nd, err) && nd.is_array() && nd.size() == tifa::need_words_all().size() && nd.size() > 5);
  bool come = false;
  for (const auto& x : ph.items()) come = come || x.as_string() == "come here";
  CHECK(come);
  // q45c: her needs with a few of the ways each is said (the understanding card lists them so), in the same order as
  // their words, each from her own table.
  tifa::json::Value cues;
  CHECK(tifa::json::Value::parse(tifa_need_cues_json(), cues, err) && cues.is_array() && cues.size() == nd.size());
  bool all = cues.size() == nd.size();
  for (size_t i = 0; all && i < cues.size(); ++i)
    all = cues[i]["need"].as_string() == nd[i].as_string() && cues[i]["says"].size() >= 1 && cues[i]["says"].size() <= 4;
  CHECK(all);
  bool wash = false;
  for (const auto& c : cues.items())
    if (c["need"].as_string() == "for washing hands")
      for (const auto& w : c["says"].items()) wash = wash || w.as_string() == "wash my hands";
  CHECK(wash);
  CHECK(tifa::need_words_of("wash|clean hand") == "for washing hands" && tifa::need_words_of("flying").empty());
}

int main() {
  for (const auto& t : tests()) {
    const int before = g_failures, checks = g_checks;
    std::printf("%s\n", t.name);
    t.fn();
    std::printf("  %s (%d checks)\n", g_failures == before ? "ok" : "FAILED", g_checks - checks);
  }
  std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
