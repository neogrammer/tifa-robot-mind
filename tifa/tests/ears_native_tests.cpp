// The ears' library's tests (Tifa on the Quest 5): the C API in
// include/tifa/ears_c_api.h through the shared library, as the Unity app on
// the headset uses it. Each test is a claim from the header or the docs.
// Run: ./tifa_ears_native_tests
//
// The tests that listen need Vosk built in, the model (TIFA_VOSK_MODEL=DIR)
// and the recordings made by tools/make-ears-samples (TIFA_EARS_SAMPLES=DIR);
// without them they say which is missing and are skipped.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "audio.h"
#include "hearing.h"
#include "tifa/ears_c_api.h"
#include "tifa/json_min.h"
#include "tifa/words.h"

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

using tifa::ears::Samples;
using tifa::json::Value;

std::string env_or(const char* name, const char* dflt) {
  const char* v = std::getenv(name);
  return v && *v ? v : dflt;
}

bool file_there(const std::string& path) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::fclose(f);
  return true;
}

Value parse(const std::string& line) {
  Value v;
  std::string err;
  if (!Value::parse(line, v, err)) std::printf("  (not JSON: %s: %s)\n", err.c_str(), line.c_str());
  return v;
}

Value ask(tifa_ears* h, const char* line) { return parse(tifa_ears_command(h, line)); }

std::string escaped(const std::string& path) {
  std::string out;
  for (char c : path) {
    if (c == '\\' || c == '"') out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

Samples sine(int rate, float hz, float seconds, float amplitude) {
  Samples s(static_cast<size_t>(rate * seconds));
  for (size_t i = 0; i < s.size(); ++i)
    s[i] = static_cast<std::int16_t>(amplitude * 32767.f * std::sin(2.f * 3.14159265f * hz * static_cast<float>(i) / static_cast<float>(rate)));
  return s;
}

std::vector<float> to_floats(const Samples& s) {
  std::vector<float> f(s.size());
  for (size_t i = 0; i < s.size(); ++i) f[i] = static_cast<float>(s[i]) / 32767.f;
  return f;
}

// Sound pushed the way a microphone's comes: in pieces of uneven sizes.
const int kPieces[] = {777, 1601, 5, 3200, 160, 2048};

void push_s16(tifa_ears* h, const Samples& s, int rate) {
  size_t at = 0;
  for (int i = 0; at < s.size(); ++i) {
    const size_t n = std::min(s.size() - at, static_cast<size_t>(kPieces[i % 6]));
    tifa_ears_push_s16(h, reinterpret_cast<const short*>(s.data() + at), static_cast<int>(n), rate);
    at += n;
  }
}

void push_f(tifa_ears* h, const std::vector<float>& s, int rate) {
  size_t at = 0;
  for (int i = 0; at < s.size(); ++i) {
    const size_t n = std::min(s.size() - at, static_cast<size_t>(kPieces[i % 6]));
    tifa_ears_push(h, s.data() + at, static_cast<int>(n), rate);
    at += n;
  }
}

// 16 kHz sound brought up to `factor` times the rate, drawn between the samples.
Samples upsampled(const Samples& s, int factor) {
  Samples out;
  out.reserve(s.size() * static_cast<size_t>(factor));
  for (size_t i = 0; i < s.size(); ++i) {
    const double a = s[i], b = i + 1 < s.size() ? s[i + 1] : s[i];
    for (int k = 0; k < factor; ++k) out.push_back(static_cast<std::int16_t>(std::lround(a + (b - a) * k / factor)));
  }
  return out;
}

struct Listening {
  std::string model, samples, missing;
  bool ok() const { return missing.empty(); }
};

Listening listening() {
  Listening l;
  l.model = env_or("TIFA_VOSK_MODEL", "");
  l.samples = env_or("TIFA_EARS_SAMPLES", "");
  if (!tifa_ears_has_vosk()) l.missing += " Vosk is not built in (VOSK_DIR at configure time);";
  if (l.model.empty()) l.missing += " TIFA_VOSK_MODEL is not set;";
  else if (!file_there(l.model + "/am/final.mdl")) l.missing += " TIFA_VOSK_MODEL (" + l.model + ") holds no model (no am/final.mdl in it);";
  if (l.samples.empty()) l.missing += " TIFA_EARS_SAMPLES is not set;";
  else if (!file_there(l.samples + "/careful-that-is-hot.wav")) l.missing += " TIFA_EARS_SAMPLES (" + l.samples + ") holds no careful-that-is-hot.wav;";
  return l;
}

tifa_ears* open_with_model(const std::string& model) {
  const std::string opts = "{\"model\": \"" + escaped(model) + "\"}";
  return tifa_ears_create(opts.c_str());
}

Samples read(const std::string& path) {
  Samples s;
  std::string err;
  if (!tifa::ears::read_wav(path, s, err)) std::printf("  (cannot read %s: %s)\n", path.c_str(), err.c_str());
  return s;
}

// The program's way (ears_main.cpp): two recognizers, each over a model of
// its own, fed the file a tenth of a second at a time.
std::vector<tifa::ears::Phrase> program_hears(const std::string& model, const std::string& path) {
  std::string err;
  auto main = tifa::ears::vosk_recognizer(model, tifa::ears::grammar_json(), err);
  auto check = tifa::ears::vosk_recognizer(model, "", err);
  std::vector<tifa::ears::Phrase> out;
  if (!main) return out;
  tifa::ears::Ears ears(std::move(main), std::move(check));
  auto src = tifa::ears::wav_source(path, false, err);
  if (!src) return out;
  Samples chunk;
  while (src->read(chunk)) ears.feed(chunk);
  ears.finish();
  return ears.take_heard();
}

// ---------------------------------------------------------------- the library

TEST(the_ears_library_says_what_it_is_and_whether_vosk_is_in_it) {
  CHECK(std::string(tifa_ears_version()).find("tifa_ears") == 0);
  CHECK(tifa_ears_has_vosk() == (tifa::ears::vosk_built_in() ? 1 : 0));
}

TEST(without_a_model_the_ears_take_words_given_in_writing_and_answer_as_the_program) {
  tifa_ears* h = tifa_ears_create("");
  CHECK_MSG(h != nullptr, tifa_ears_last_error());
  if (!h) return;
  CHECK(std::string(tifa_ears_take_log(h)).find("only words given in writing") != std::string::npos);
  CHECK(std::string(tifa_ears_take_log(h)).empty());  // each line once
  CHECK(ask(h, "{\"cmd\":\"ping\"}")["ok"].as_bool());
  CHECK(ask(h, "{\"cmd\":\"say\",\"word\":\"help\",\"conf\":0.9}")["ok"].as_bool());
  Value heard = ask(h, "{\"cmd\":\"heard\"}");
  CHECK(heard["heard"].size() == 1 && heard["heard"][0]["word"].as_string() == "help");
  CHECK(std::fabs(heard["heard"][0]["conf"].as_number() - 0.9) < 1e-5);
  CHECK(heard["sounds"].is_array() && heard["sounds"].size() == 0 && heard["fed"].is_number());
  CHECK(ask(h, "{\"cmd\":\"heard\"}")["heard"].size() == 0);  // each phrase handed out once
  // The grammar is the program's: every phrase she knows, "[unk]" last.
  Value g = ask(h, "{\"cmd\":\"grammar\"}");
  const std::vector<std::string> want = tifa::ears::grammar_phrases();
  bool same = g["grammar"].size() == want.size();
  for (size_t i = 0; same && i < want.size(); ++i) same = g["grammar"][i].as_string() == want[i];
  CHECK(same);
  Value st = ask(h, "{\"cmd\":\"status\"}");
  CHECK(st["ok"].as_bool() && st["source"].as_string() == "sound pushed by the app" && !st["listening"].as_bool(true));
  CHECK(st["phrases"].as_number() == 1 && st["last"].as_string() == "help" && !st["speaking"].as_bool(true));
  // Bad lines get the program's errors.
  CHECK(ask(h, "not json").has("error"));
  CHECK(ask(h, "{\"cmd\":\"sing\"}")["error"].as_string().find("unknown command") != std::string::npos);
  CHECK(ask(h, "{\"cmd\":\"say\"}")["error"].as_string().find("say needs a word") != std::string::npos);
  tifa_ears_destroy(h);
  // A null handle is no crash.
  tifa_ears_push(nullptr, nullptr, 0, 16000);
  tifa_ears_self(nullptr, "hello");
  tifa_ears_settle(nullptr, 1);
  CHECK(std::string(tifa_ears_command(nullptr, "{\"cmd\":\"ping\"}")).find("error") != std::string::npos);
  tifa_ears_destroy(nullptr);
}

TEST(bad_options_and_a_model_that_cannot_be_loaded_are_said_plainly) {
  CHECK(tifa_ears_create("not json") == nullptr);
  CHECK(std::string(tifa_ears_last_error()).find("not a JSON object") != std::string::npos);
  CHECK(tifa_ears_create("[1, 2]") == nullptr);
  CHECK(tifa_ears_create("{\"model\": \"/no/such/model/folder\"}") == nullptr);
  const std::string err = tifa_ears_last_error();
  if (tifa_ears_has_vosk())
    CHECK_MSG(err.find("cannot load the Vosk model in /no/such/model/folder") != std::string::npos, err);
  else
    CHECK_MSG(err.find("Vosk is not built in") != std::string::npos, err);
  // A good line clears the last error.
  tifa_ears* h = tifa_ears_create("{}");
  CHECK(h != nullptr && std::string(tifa_ears_last_error()).empty());
  tifa_ears_destroy(h);
}

TEST(sound_at_any_rate_is_brought_to_16khz_as_it_comes_and_heard_on_the_ears_own_thread) {
  tifa_ears* h = tifa_ears_create("{}");
  CHECK(h != nullptr);
  if (!h) return;
  // A second of sound at each rate is a second at 16 kHz, pushed in pieces.
  const int rates[] = {48000, 44100, 22050, 16000, 8000};
  double want = 0.0;
  for (int rate : rates) {
    push_f(h, std::vector<float>(static_cast<size_t>(rate), 0.f), rate);
    want += 1.0;
    tifa_ears_settle(h, 0);
    Value st = ask(h, "{\"cmd\":\"status\"}");
    CHECK_MSG(std::fabs(st["pushed"].as_number() - want) <= 1.5 / tifa::ears::kRate, std::to_string(rate) + ": " + std::to_string(st["pushed"].as_number()));
    CHECK(st["rate_in"].as_number() == rate);
    // Heard a tenth of a second at a time, as the program hears a microphone:
    // settled, less than a tenth is left waiting.
    CHECK(st["waiting"].as_number() < 0.1 && std::fabs(st["fed"].as_number() + st["waiting"].as_number() - st["pushed"].as_number()) < 1e-6);
  }
  tifa_ears_destroy(h);
  // A tone of speech's pitch keeps its loudness on the way down from 48 kHz;
  // a tone above 8 kHz mostly does not get through (it would fold down into
  // speech's band otherwise).
  auto level_of = [&](float hz) {
    tifa_ears* e = tifa_ears_create("{}");
    push_s16(e, sine(48000, hz, 0.5f, 0.5f), 48000);
    tifa_ears_settle(e, 0);
    const double level = ask(e, "{\"cmd\":\"status\"}")["level"].as_number();
    tifa_ears_destroy(e);
    return level;
  };
  const double speech = level_of(440.f), high = level_of(18000.f);
  CHECK_MSG(std::fabs(speech - 0.3535) < 0.01, std::to_string(speech));
  CHECK_MSG(high < 0.2 * speech, std::to_string(high) + " against " + std::to_string(speech));
}

TEST(the_ears_library_hears_a_noise_from_the_programs_tenths_of_a_second) {
  // Pushed in pieces of any size, the sound reaches the noise detector in the
  // program's tenths of a second: the same noise, at the same time, as loud.
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);
  const Samples bang = sine(16000, 300.f, 0.1f, 0.8f);
  Samples all;
  for (int i = 0; i < 10; ++i) all.insert(all.end(), hum.begin(), hum.end());
  all.insert(all.end(), bang.begin(), bang.end());
  all.insert(all.end(), bang.begin(), bang.end());
  for (int i = 0; i < 16; ++i) all.insert(all.end(), hum.begin(), hum.end());
  tifa::ears::Ears program(tifa::ears::scripted_recognizer({}), nullptr);
  for (size_t at = 0; at < all.size(); at += tifa::ears::kChunk)
    program.feed(all.data() + at, std::min(static_cast<size_t>(tifa::ears::kChunk), all.size() - at));
  const std::vector<tifa::ears::Noise> want = program.take_noises();
  CHECK(want.size() == 1);
  tifa_ears* h = tifa_ears_create("{}");
  push_s16(h, all, 16000);
  tifa_ears_settle(h, 0);
  Value got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["sounds"].size() == want.size(), std::to_string(got["sounds"].size()));
  if (got["sounds"].size() == 1 && want.size() == 1) {
    CHECK(std::fabs(got["sounds"][0]["t"].as_number() - want[0].at) < 1e-6);
    CHECK(std::fabs(got["sounds"][0]["level"].as_number() - want[0].level) < 1e-5);
    CHECK(got["sounds"][0]["kind"].as_string() == "noise" && !got["sounds"][0]["placed"].as_bool(true));
  }
  tifa_ears_destroy(h);
}

TEST(while_she_speaks_a_noise_is_her_own_voice_and_let_go) {
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);
  const Samples bang = sine(16000, 300.f, 0.1f, 0.8f);
  auto bang_heard = [&](bool speaking, bool stopped_long_before) {
    tifa_ears* h = tifa_ears_create("{}");
    if (stopped_long_before) {
      tifa_ears_self(h, "I am glad you are all right now.");
      tifa_ears_self(h, nullptr);
      for (int i = 0; i < 10; ++i) push_s16(h, hum, 16000);  // a second after she stopped
    } else {
      for (int i = 0; i < 10; ++i) push_s16(h, hum, 16000);
    }
    if (speaking) tifa_ears_self(h, "Jo, watch out!");
    push_s16(h, bang, 16000);
    push_s16(h, bang, 16000);
    if (speaking) tifa_ears_self(h, nullptr);
    for (int i = 0; i < 16; ++i) push_s16(h, hum, 16000);
    tifa_ears_settle(h, 0);
    Value got = ask(h, "{\"cmd\":\"heard\"}");
    Value st = ask(h, "{\"cmd\":\"status\"}");
    const std::string log = tifa_ears_take_log(h);
    tifa_ears_destroy(h);
    return std::make_pair(static_cast<int>(got["sounds"].size()), std::make_pair(static_cast<int>(st["own_noises"].as_number()), log));
  };
  auto quiet = bang_heard(false, false);
  CHECK(quiet.first == 1 && quiet.second.first == 0);
  auto talking = bang_heard(true, false);
  CHECK_MSG(talking.first == 0 && talking.second.first == 1, std::to_string(talking.first));
  CHECK(talking.second.second.find("her own voice, let go: a noise") != std::string::npos);
  // A line she finished a second before is long over: the bang is a noise.
  auto after = bang_heard(false, true);
  CHECK(after.first == 1 && after.second.first == 0);
  // The status says when she is speaking.
  tifa_ears* h = tifa_ears_create("{}");
  tifa_ears_self(h, "Hello.");
  CHECK(ask(h, "{\"cmd\":\"status\"}")["speaking"].as_bool());
  tifa_ears_self(h, "");
  CHECK(!ask(h, "{\"cmd\":\"status\"}")["speaking"].as_bool(true));
  // A word given in writing is never her own voice.
  tifa_ears_self(h, "Can I help?");
  CHECK(ask(h, "{\"cmd\":\"say\",\"word\":\"help\"}")["ok"].as_bool());
  Value got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK(got["heard"].size() == 1 && got["heard"][0]["word"].as_string() == "help");
  tifa_ears_destroy(h);
}

// ---------------------------------------------------------------- listening

TEST(pushed_speech_is_heard_as_the_program_hears_it) {
  const Listening l = listening();
  if (!l.ok()) {
    std::printf("  skipped:%s\n", l.missing.c_str());
    g_skipped++;
    return;
  }
  // One model for both recognizers, said once at the start.
  tifa_ears* h = open_with_model(l.model);
  CHECK_MSG(h != nullptr, tifa_ears_last_error());
  if (!h) return;
  const std::string log = tifa_ears_take_log(h);
  CHECK_MSG(log.find("listening with Vosk over " + l.model + ", her words checked against the whole language") != std::string::npos, log);
  CHECK(ask(h, "{\"cmd\":\"status\"}")["listening"].as_bool());
  tifa_ears_destroy(h);
  std::vector<std::string> files = {"careful-that-is-hot.wav", "come-here-tifa.wav", "stop.wav", "the-weather-is-lovely-today.wav"};
  for (const char* f : {"tifa.wav", "tifa-come-here.wav", "three.wav"})
    if (file_there(l.samples + "/" + f)) files.push_back(f);
  int phrases = 0;
  for (const auto& f : files) {
    const std::string path = l.samples + "/" + f;
    const std::vector<tifa::ears::Phrase> want = program_hears(l.model, path);
    const Samples sound = read(path);
    // 16-bit and floats at 16 kHz: the same phrases, at the same times, the
    // check hearing the same, and as sure as the program is: Vosk's own
    // confidence moves by a hundredth or so from one run to the next (the
    // program's own way three times over stop.wav: 0.410, 0.416, 0.423), so
    // it is checked to 0.03.
    for (int as_floats = 0; as_floats < 2; ++as_floats) {
      tifa_ears* e = open_with_model(l.model);
      if (as_floats) push_f(e, to_floats(sound), 16000);
      else push_s16(e, sound, 16000);
      tifa_ears_settle(e, 1);
      Value got = ask(e, "{\"cmd\":\"heard\"}");
      tifa_ears_destroy(e);
      CHECK_MSG(got["heard"].size() == want.size(), f + ": " + std::to_string(got["heard"].size()) + " against " + std::to_string(want.size()));
      for (size_t i = 0; i < want.size() && i < got["heard"].size(); ++i) {
        const Value& p = got["heard"][i];
        CHECK_MSG(p["word"].as_string() == want[i].text, f + ": " + p["word"].as_string() + " against " + want[i].text);
        CHECK_MSG(std::fabs(p["conf"].as_number() - want[i].conf) < 0.03, f + ": " + std::to_string(p["conf"].as_number()) + " against " + std::to_string(want[i].conf));
        CHECK(std::fabs(p["t"].as_number() - want[i].end) < 1e-5);
        CHECK(p["check"].as_string() == want[i].check);
      }
    }
    phrases += static_cast<int>(want.size());
  }
  CHECK_MSG(phrases >= 3, std::to_string(phrases));  // her phrases were heard at all
  // At the rates a headset's microphone gives (48 kHz, 44.1 kHz), her phrases
  // are heard as her phrases.
  const struct {
    const char* file;
    const char* phrase;
  } spoken[] = {{"careful-that-is-hot.wav", "careful"}, {"come-here-tifa.wav", "come here"}, {"stop.wav", "stop"}};
  for (const auto& s : spoken) {
    const Samples sound = read(l.samples + "/" + s.file);
    for (int factor : {3, 0}) {
      tifa_ears* e = open_with_model(l.model);
      if (factor == 3) {
        push_s16(e, upsampled(sound, 3), 48000);
      } else {
        // 44.1 kHz: drawn from the 16 kHz samples at 16000/44100 of a sample each.
        Samples up;
        const double step = 16000.0 / 44100.0;
        for (double x = 0.0; x + 1.0 < static_cast<double>(sound.size()); x += step) {
          const size_t i = static_cast<size_t>(x);
          up.push_back(static_cast<std::int16_t>(std::lround(sound[i] + (sound[i + 1] - sound[i]) * (x - static_cast<double>(i)))));
        }
        push_s16(e, up, 44100);
      }
      tifa_ears_settle(e, 1);
      Value got = ask(e, "{\"cmd\":\"heard\"}");
      tifa_ears_destroy(e);
      const std::string word = got["heard"].size() == 1 ? got["heard"][0]["word"].as_string() : std::string();
      CHECK_MSG(got["heard"].size() == 1 && tifa::canonical_word(word) == s.phrase, std::string(s.file) + " at " + (factor ? "48" : "44.1") + " kHz: " + word);
    }
  }
}

TEST(while_she_speaks_her_own_words_are_let_go_but_not_a_stop_that_is_not_hers) {
  const Listening l = listening();
  if (!l.ok()) {
    std::printf("  skipped:%s\n", l.missing.c_str());
    g_skipped++;
    return;
  }
  const Samples careful = read(l.samples + "/careful-that-is-hot.wav");
  const Samples stop = read(l.samples + "/stop.wav");
  const Samples come = read(l.samples + "/come-here-tifa.wav");
  const Samples second(16000, 0);
  // She says her warning, and the microphone hears it: her own voice.
  tifa_ears* h = open_with_model(l.model);
  tifa_ears_take_log(h);
  tifa_ears_self(h, "Careful, that is hot!");
  push_s16(h, careful, 16000);
  tifa_ears_self(h, nullptr);
  push_s16(h, second, 16000);
  tifa_ears_settle(h, 0);
  Value got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["heard"].size() == 0, got["heard"].size() ? got["heard"][0]["word"].as_string() : "");
  CHECK(ask(h, "{\"cmd\":\"status\"}")["own_voice"].as_number() == 1);
  std::string log = tifa_ears_take_log(h);
  CHECK_MSG(log.find("her own voice, let go: \"careful that is hot\"") != std::string::npos && log.find("while she said \"Careful, that is hot!\"") != std::string::npos, log);
  // A second after she stopped, words are someone's again.
  push_s16(h, come, 16000);
  push_s16(h, second, 16000);
  tifa_ears_settle(h, 0);
  got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["heard"].size() == 1 && tifa::canonical_word(got["heard"][0]["word"].as_string()) == "come here",
            got["heard"].size() ? got["heard"][0]["word"].as_string() : "nothing");
  // A stop said while she speaks of something else is kept: a stop not meant
  // costs nothing, a stop missed could.
  tifa_ears_self(h, "I am glad you are all right now.");
  push_s16(h, stop, 16000);
  tifa_ears_self(h, nullptr);
  push_s16(h, second, 16000);
  tifa_ears_settle(h, 0);
  got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["heard"].size() == 1 && got["heard"][0]["word"].as_string() == "stop", got["heard"].size() ? got["heard"][0]["word"].as_string() : "nothing");
  // But a stop in her own words is hers ("Did you say stop?").
  tifa_ears_self(h, "Did you say \"stop\"?");
  push_s16(h, stop, 16000);
  tifa_ears_self(h, nullptr);
  push_s16(h, second, 16000);
  tifa_ears_settle(h, 1);
  got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["heard"].size() == 0, got["heard"].size() ? got["heard"][0]["word"].as_string() : "");
  CHECK(ask(h, "{\"cmd\":\"status\"}")["own_voice"].as_number() == 2);
  tifa_ears_destroy(h);
  // The tail: what starts within a moment of her stopping is still hers
  // (careful-that-is-hot.wav's words start within 0.6 s of its start).
  h = open_with_model(l.model);
  tifa_ears_self(h, "Careful, that is hot!");
  tifa_ears_self(h, nullptr);
  push_s16(h, careful, 16000);
  tifa_ears_settle(h, 1);
  got = ask(h, "{\"cmd\":\"heard\"}");
  CHECK_MSG(got["heard"].size() == 0, got["heard"].size() ? got["heard"][0]["word"].as_string() : "");
  tifa_ears_destroy(h);
}

TEST(behind_the_talk_button_what_is_heard_while_she_speaks_is_hers_only_if_she_is_saying_it) {
  // The user's run of 13 November on the headset: their "yes" to her question
  // was let go three times as her own voice, and "follow me" and "come on"
  // once each, all while she was asking "Visitor, did you hear that? Should I
  // go and see?". With hold to speak the microphone is fed only while the
  // wearer holds the button to speak to her, so what is heard then while she
  // speaks is her own voice (from the headset's speakers) only if she is
  // saying those very words. With the microphone open it is as before:
  // everything but a stop that is not hers.
  tifa_ears* h = tifa_ears_create("");
  CHECK_MSG(h != nullptr, tifa_ears_last_error());
  if (!h) return;
  const std::string line = "Visitor, did you hear that? Should I go and see?";
  auto hers = [&](const char* heard, const std::string& said, bool button) {
    const std::string cmd = "{\"cmd\":\"hers\",\"heard\":\"" + std::string(heard) + "\",\"line\":\"" + said + "\"" + (button ? ",\"button\":true" : "") + "}";
    return ask(h, cmd.c_str())["hers"].as_bool();
  };
  // Behind the button: the wearer's words are kept, her own are let go.
  CHECK(!hers("yes", line, true));
  CHECK(!hers("follow me", line, true));
  CHECK(!hers("come on", line, true));
  CHECK(!hers("stop", line, true));
  CHECK(hers("go", line, true));
  CHECK(hers("did you hear that", line, true));
  CHECK(hers("stop", "Stop!", true));
  // The microphone open: all of it hers, but a stop she is not saying.
  CHECK(hers("yes", line, false));
  CHECK(hers("follow me", line, false));
  CHECK(!hers("stop", line, false));
  CHECK(hers("stop", "Stop!", false));
  // "heard" takes the same word, and without it is as it was.
  CHECK(ask(h, "{\"cmd\":\"heard\",\"button\":true}")["heard"].is_array());
  CHECK(ask(h, "{\"cmd\":\"heard\"}")["heard"].is_array());
  tifa_ears_destroy(h);
}

TEST(the_ears_hear_on_their_own_thread_while_sound_is_pushed_and_asked_for) {
  const Listening l = listening();
  if (!l.ok() || !file_there(l.samples + "/three.wav")) {
    std::printf("  skipped:%s%s\n", l.missing.c_str(), l.ok() ? " three.wav is not there (tools/make-ears-samples.sh makes it);" : "");
    g_skipped++;
    return;
  }
  // The app's way: its audio pushes a little at a time while its main loop
  // asks what was heard; the three phrases come out once each, in order.
  const Samples three = read(l.samples + "/three.wav");
  tifa_ears* h = open_with_model(l.model);
  std::atomic<bool> done{false};
  std::thread mic([&] {
    for (size_t at = 0; at < three.size(); at += 480) {
      const size_t n = std::min(static_cast<size_t>(480), three.size() - at);
      tifa_ears_push_s16(h, reinterpret_cast<const short*>(three.data() + at), static_cast<int>(n), 16000);
      if ((at / 480) % 20 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    done = true;
  });
  std::vector<std::string> words;
  double last_t = -1.0;
  bool in_order = true;
  auto take = [&] {
    Value got = ask(h, "{\"cmd\":\"heard\"}");
    for (size_t i = 0; i < got["heard"].size(); ++i) {
      words.push_back(got["heard"][i]["word"].as_string());
      in_order = in_order && got["heard"][i]["t"].as_number() > last_t;
      last_t = got["heard"][i]["t"].as_number();
    }
  };
  while (!done) {
    take();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  mic.join();
  tifa_ears_settle(h, 1);
  take();
  tifa_ears_destroy(h);
  CHECK_MSG(words.size() == 3, std::to_string(words.size()));
  if (words.size() == 3) CHECK(words[0] == "stop" && words[1] == "careful that is hot" && tifa::canonical_word(words[2]) == "help");
  CHECK(in_order);
}

}  // namespace

int main() {
  std::printf("tifa_ears_native_tests: %s\n", tifa_ears_version());
  for (const auto& t : tests()) {
    const int before = g_failures;
    t.fn();
    std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
  }
  std::printf("\n%zu tests, %d checks, %d failures, %d skipped\n", tests().size(), g_checks, g_failures, g_skipped);
  return g_failures == 0 ? 0 : 1;
}
