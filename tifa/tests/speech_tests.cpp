// The ears' and the voice's tests (iteration 12): sound in and words out
// through a scripted recognizer, the confidence two recognizers agree on,
// the grammar from her vocabulary, the ears' and the voice's requests over
// TCP, the bridge's links, and (with Vosk and a model, and with Piper and a
// voice) real speech. Each test is a claim from the docs. Run: ./tifa_speech_tests
//
// The speech tests need the Vosk model (TIFA_VOSK_MODEL=DIR) and the sample
// WAVs made by tools/make-ears-samples (TIFA_EARS_SAMPLES=DIR), and Piper
// (TIFA_PIPER=path to the program, TIFA_PIPER_VOICE=the .onnx voice). Without
// them they say so and are skipped.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "audio.h"
#include "calibration.h"
#include "hearing.h"
#include "links.h"
#include "net.h"
#include "server.h"
#include "speaker.h"
#include "tifa/json_min.h"
#include "tifa/protocol.h"
#include "tifa/words.h"
#include "voice.h"

#ifndef TIFA_SOURCE_DIR
#define TIFA_SOURCE_DIR "."
#endif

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

using tifa::ears::Ears;
using tifa::ears::Phrase;
using tifa::ears::Samples;
using tifa::ears::ScriptedUtterance;
using tifa::ears::Word;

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

std::string temp_path(const std::string& name) {
#ifdef _WIN32
  const char* t = std::getenv("TEMP");
  return std::string(t ? t : ".") + "\\" + name;
#else
  return "/tmp/" + name;
#endif
}

Word word(const char* text, float conf, double start, double end) {
  Word w;
  w.text = text;
  w.conf = conf;
  w.start = start;
  w.end = end;
  return w;
}

Samples sine(int rate, float hz, float seconds, float amplitude) {
  Samples s(static_cast<size_t>(rate * seconds));
  for (size_t i = 0; i < s.size(); ++i)
    s[i] = static_cast<std::int16_t>(amplitude * 32767.f * std::sin(2.f * 3.14159265f * hz * static_cast<float>(i) / static_cast<float>(rate)));
  return s;
}

int zero_crossings(const Samples& s) {
  int n = 0;
  for (size_t i = 1; i < s.size(); ++i)
    if ((s[i - 1] < 0) != (s[i] < 0)) n++;
  return n;
}

// ---------------------------------------------------------------- sound

TEST(a_wav_is_read_back_and_brought_to_16khz_mono) {
  // A 440 Hz tone at 32 kHz: read back at 16 kHz it has half the samples and
  // the same pitch (as many zero crossings a second), and about the same loudness.
  const std::string path = temp_path("tifa-ears-test.wav");
  std::string err;
  const Samples at32 = sine(32000, 440.f, 0.5f, 0.5f);
  CHECK_MSG(tifa::ears::write_wav(path, at32, 32000, err), err);
  Samples back;
  int rate = 0, channels = 0;
  CHECK_MSG(tifa::ears::read_wav(path, back, err, &rate, &channels), err);
  CHECK(rate == 32000 && channels == 1);
  CHECK_MSG(std::llabs(static_cast<long long>(back.size()) - 8000) <= 2, std::to_string(back.size()));
  CHECK_MSG(std::abs(zero_crossings(back) - 440) <= 4, std::to_string(zero_crossings(back)));
  CHECK(std::fabs(tifa::ears::loudness(back) - tifa::ears::loudness(at32)) < 0.02f);
  // Two channels are averaged.
  const Samples stereo = {100, 300, -200, 200, 1000, 1000};
  const Samples mono = tifa::ears::to_mono_16k(stereo, 16000, 2);
  CHECK(mono.size() == 3 && mono[0] == 200 && mono[1] == 0 && mono[2] == 1000);
  // Not a WAV: said plainly.
  std::FILE* f = std::fopen(path.c_str(), "wb");
  std::fputs("hello", f);
  std::fclose(f);
  CHECK(!tifa::ears::read_wav(path, back, err) && err.find("not a WAV") != std::string::npos);
  CHECK(!tifa::ears::read_wav(temp_path("no-such-file.wav"), back, err) && err.find("cannot open") != std::string::npos);
  std::remove(path.c_str());
  // A file source hands the sound out a chunk at a time, as fast as asked.
  CHECK(tifa::ears::write_wav(path, sine(16000, 300.f, 0.25f, 0.3f), 16000, err));
  auto src = tifa::ears::wav_source(path, false, err);
  CHECK_MSG(src != nullptr, err);
  if (src) {
    Samples chunk;
    size_t total = 0;
    int chunks = 0;
    while (src->read(chunk)) {
      total += chunk.size();
      chunks++;
      CHECK(chunk.size() <= static_cast<size_t>(tifa::ears::kChunk));
    }
    CHECK(total == 4000 && chunks == 3 && !src->live());
  }
  std::remove(path.c_str());
  // The microphone is Windows only; elsewhere it says to use --stdin.
#ifndef _WIN32
  auto mic = tifa::ears::mic_source(-1, err);
  CHECK(mic == nullptr && err.find("--stdin") != std::string::npos);
#endif
}

// ---------------------------------------------------------------- the grammar

TEST(the_grammar_holds_every_phrase_she_knows_and_unk_last) {
  const std::vector<std::string> g = tifa::ears::grammar_phrases();
  auto has = [&](const char* p) { return std::find(g.begin(), g.end(), p) != g.end(); };
  CHECK(has("stop") && has("careful") && has("come here") && has("yes") && has("no") && has("thank you") && has("what do you believe"));
  CHECK(has("dont do that") && !has("don't do that"));  // no apostrophes: Vosk's words have none
  CHECK(has("please"));                                  // the words that mean nothing on their own
  // Her name (iteration 14): not "tifa", which the small model does not
  // have, but the words it hears her name as, each written back as "tifa".
  CHECK(!has("tifa") && !has("brb"));
  for (const auto& f : tifa::name_forms()) CHECK(has(f.c_str()));
  CHECK(!g.empty() && g.back() == "[unk]");
  bool plain = true;
  for (const auto& p : g) {
    plain = plain && p.find('\'') == std::string::npos;
    for (char c : p) plain = plain && !(c >= 'A' && c <= 'Z');
  }
  CHECK(plain);
  std::vector<std::string> sorted = g;
  std::sort(sorted.begin(), sorted.end());
  CHECK(std::unique(sorted.begin(), sorted.end()) == sorted.end());
  // Every phrase the mind knows is in it: nothing it could act on is left
  // out (but her name and "brb", which the model does not have).
  std::string missing;
  for (const auto& p : tifa::all_phrases()) {
    std::string t;
    for (char c : p)
      if (c != '\'') t.push_back(c);
    if (t != "tifa" && t != "brb" && !has(t.c_str())) missing += t + "; ";
  }
  CHECK_MSG(missing.empty(), missing);
  CHECK(g.size() > 150);
  // As JSON, an array of the same phrases.
  tifa::json::Value v;
  std::string err;
  CHECK(tifa::json::Value::parse(tifa::ears::grammar_json(), v, err) && v.is_array() && v.size() == g.size());
  CHECK(v[v.size() - 1].as_string() == "[unk]" && v[0].as_string() == g[0]);
}

// ---------------------------------------------------------------- confidence

TEST(a_phrase_is_as_sure_as_the_two_recognizers_agree) {
  using tifa::ears::phrase_confidence;
  using tifa::ears::phrase_text;
  const std::vector<Word> g = {word("careful", 1.f, 0.0, 0.5), word("that", 1.f, 0.6, 0.8), word("is", 1.f, 0.8, 0.9), word("hot", 1.f, 0.9, 1.3)};
  // The free recognizer heard the same words: the phrase is as sure as it is, on average.
  const std::vector<Word> same = {word("careful", 0.8f, 0.0, 0.5), word("that", 1.f, 0.6, 0.8), word("is", 0.8f, 0.8, 0.9), word("hot", 0.8f, 0.9, 1.3)};
  CHECK(std::fabs(phrase_confidence(g, &same) - 0.85f) < 1e-4f);
  // It heard other words there: kMismatch for a word nothing like hers, more
  // the nearer the spelling (a near miss is what a recognizer's slip mostly
  // is), never as much as kNearMiss; nothing there: kNothing.
  using tifa::ears::mismatch_confidence;
  CHECK(std::fabs(mismatch_confidence("stop", "me") - tifa::ears::kMismatch) < 1e-4f);  // nothing alike
  CHECK(std::fabs(mismatch_confidence("stop", "sob") - (tifa::ears::kMismatch + (tifa::ears::kNearMiss - tifa::ears::kMismatch) * 0.5f)) < 1e-4f);
  CHECK(mismatch_confidence("stop", "sob") >= tifa::kStopHeard);  // a stop heard as "sob" by the check still counts as one
  CHECK(mismatch_confidence("help", "hell") > mismatch_confidence("help", "hat") && mismatch_confidence("help", "hat") > mismatch_confidence("help", "zoo"));
  CHECK(mismatch_confidence("help", "hell") < tifa::ears::kNearMiss && mismatch_confidence("help", "hell") < tifa::kHeardClearly);  // a near miss is still asked back
  CHECK(std::fabs(mismatch_confidence("", "go") - tifa::ears::kMismatch) < 1e-4f);
  const std::vector<Word> other = {word("careful", 0.9f, 0.0, 0.5), word("hat", 1.f, 0.6, 0.8), word("his", 1.f, 0.8, 0.9), word("heart", 1.f, 0.9, 1.3)};
  const float expect_other = (0.9f + mismatch_confidence("that", "hat") + mismatch_confidence("is", "his") + mismatch_confidence("hot", "heart")) / 4.f;
  CHECK(std::fabs(phrase_confidence(g, &other) - expect_other) < 1e-4f);
  const std::vector<Word> far_off = {word("careful", 0.9f, 0.0, 0.5), word("zzzz", 1.f, 0.6, 0.8), word("qqqq", 1.f, 0.8, 0.9), word("xxxxx", 1.f, 0.9, 1.3)};
  CHECK(std::fabs(phrase_confidence(g, &far_off) - (0.9f + 3.f * tifa::ears::kMismatch) / 4.f) < 1e-4f);
  const std::vector<Word> silence;
  CHECK(std::fabs(phrase_confidence(g, &silence) - tifa::ears::kNothing) < 1e-4f);
  // A free word that covers less than half of hers does not count for it.
  const std::vector<Word> slipped = {word("careful", 0.9f, 0.4, 0.9)};  // covers 0.1 of 0.5
  CHECK(std::fabs(phrase_confidence({g[0]}, &slipped) - tifa::ears::kNothing) < 1e-4f);
  // "[unk]" in hers is not a word of the phrase, and the text leaves it out.
  const std::vector<Word> with_unk = {word("help", 1.f, 0.0, 0.3), word("me", 1.f, 0.3, 0.5), word("[unk]", 1.f, 0.5, 1.0)};
  const std::vector<Word> please = {word("help", 1.f, 0.0, 0.3), word("me", 0.6f, 0.3, 0.5), word("please", 1.f, 0.5, 1.0)};
  CHECK(std::fabs(phrase_confidence(with_unk, &please) - 0.8f) < 1e-4f);
  CHECK(phrase_text(with_unk) == "help me" && phrase_text(g) == "careful that is hot");
  // Only "[unk]": nothing she knows, no confidence at all.
  CHECK(phrase_confidence({word("[unk]", 1.f, 0.0, 1.0)}, &please) == 0.f && phrase_text({word("[unk]", 1.f, 0.0, 1.0)}).empty());
  // Unchecked: sure, less the share of unknown words.
  CHECK(std::fabs(phrase_confidence(g, nullptr) - tifa::ears::kUnchecked) < 1e-4f);
  CHECK(std::fabs(phrase_confidence(with_unk, nullptr) - tifa::ears::kUnchecked * 2.f / 3.f) < 1e-4f);
  // The free recognizer's "[unk]" over her word counts as nothing heard, not as another word.
  const std::vector<Word> unk_there = {word("[unk]", 1.f, 0.0, 0.5)};
  CHECK(std::fabs(phrase_confidence({g[0]}, &unk_there) - tifa::ears::kNothing) < 1e-4f);
  // Her name (iteration 14): the grammar's stand-in is written back as
  // "tifa", and any stand-in the free recognizer hears over it is the two
  // agreeing: kNameAgreed, or more if it is surer.
  const std::vector<Word> named = {word("tiefer", 1.f, 0.0, 0.4), word("come", 1.f, 0.5, 0.7), word("here", 1.f, 0.7, 0.9)};
  CHECK(phrase_text(named) == "tifa come here");
  const std::vector<Word> heard_tivo = {word("tivo", 0.3f, 0.0, 0.4), word("come", 1.f, 0.5, 0.7), word("here", 1.f, 0.7, 0.9)};
  CHECK(std::fabs(phrase_confidence(named, &heard_tivo) - (tifa::ears::kNameAgreed + 2.f) / 3.f) < 1e-4f);
  const std::vector<Word> heard_shiva = {word("shiva", 0.95f, 0.0, 0.4)};
  CHECK(std::fabs(phrase_confidence({named[0]}, &heard_shiva) - 0.95f) < 1e-4f);
  const std::vector<Word> heard_chief = {word("chief", 0.9f, 0.0, 0.4)};  // not one of them: a mismatch as any other
  CHECK(std::fabs(phrase_confidence({named[0]}, &heard_chief) - mismatch_confidence("tiefer", "chief")) < 1e-4f);
  CHECK(tifa::ears::is_name_form("tiefer") && tifa::ears::is_name_form("tifa") && !tifa::ears::is_name_form("tea"));
  // What is handed out at all: something she knows in it, a place named, or
  // her name; not a piece of a phrase that means nothing by itself.
  using tifa::ears::is_her_phrase;
  CHECK(is_her_phrase("stop") && is_her_phrase("tifa come here") && is_her_phrase("this is the kitchen") && is_her_phrase("tifa") &&
        is_her_phrase("hey tifa"));
  CHECK(!is_her_phrase("the") && !is_her_phrase("study") && !is_her_phrase("hey") && !is_her_phrase("please"));
  std::vector<ScriptedUtterance> pieces = {{16000, {word("the", 1.f, 0.5, 0.7)}}, {32000, {word("tiefer", 1.f, 1.5, 1.8)}}};
  Ears ears(tifa::ears::scripted_recognizer(pieces), nullptr);
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  for (int i = 0; i < 25; ++i) ears.feed(quiet);
  const std::vector<Phrase> got = ears.take_heard();
  CHECK(got.size() == 1 && got[0].text == "tifa");
}

// ---------------------------------------------------------------- what the user's recordings taught (iteration 15)

TEST(her_name_split_or_repeated_counts_and_many_words_of_talk_are_let_go) {
  using tifa::ears::phrase_confidence;
  using tifa::ears::phrase_text;
  using tifa::ears::mismatch_confidence;
  using tifa::ears::name_sound_key;
  using tifa::ears::sounds_like_her_name;
  // Her name split in two by the check ("t for", "the for" for "tifa", as the
  // user's recordings had it): the words it heard over her stand-in, run
  // together, sound like her name, and the two agree on it at kNameAgreed or
  // what the check says, whichever is more.
  CHECK(name_sound_key("tifa") == "tf" && name_sound_key("tiefer") == "tfr" && name_sound_key("the for") == "tfr" && name_sound_key("t for") == "tfr");
  CHECK(sounds_like_her_name("t for") && sounds_like_her_name("the for") && sounds_like_her_name("tea for") && sounds_like_her_name("tee fa"));
  CHECK(!sounds_like_her_name("thank you") && !sounds_like_her_name("stop") && !sounds_like_her_name("key for") && !sounds_like_her_name("the") &&
        !sounds_like_her_name("off a"));
  const std::vector<Word> named = {word("tiefer", 1.f, 0.0, 0.5), word("come", 1.f, 0.6, 0.8), word("here", 1.f, 0.8, 1.0)};
  const std::vector<Word> split_t = {word("t", 0.5f, 0.0, 0.15), word("for", 0.6f, 0.15, 0.5), word("come", 1.f, 0.6, 0.8), word("here", 1.f, 0.8, 1.0)};
  CHECK(std::fabs(phrase_confidence(named, &split_t) - (tifa::ears::kNameAgreed + 2.f) / 3.f) < 1e-4f);
  const std::vector<Word> split_the = {word("the", 0.9f, 0.0, 0.2), word("for", 0.95f, 0.2, 0.5)};
  CHECK(std::fabs(phrase_confidence({named[0]}, &split_the) - 0.925f) < 1e-4f);  // surer than kNameAgreed: as the check says
  const std::vector<Word> split_other = {word("key", 0.9f, 0.0, 0.2), word("for", 0.9f, 0.2, 0.5)};  // not her name: a mismatch as before
  CHECK(std::fabs(phrase_confidence({named[0]}, &split_other) - mismatch_confidence("tiefer", "for")) < 1e-4f);
  // One word of the check mostly outside her stand-in's stretch does not join the run.
  const std::vector<Word> stray = {word("t", 0.5f, 0.0, 0.15), word("forever", 0.9f, 0.4, 1.2)};
  CHECK(phrase_confidence({named[0]}, &stray) < tifa::ears::kNameAgreed);
  // Her name said more than once in a breath is her name once.
  const std::vector<Word> thrice = {word("tiefer", 1.f, 0.0, 0.4), word("tivo", 1.f, 0.4, 0.8), word("shiva", 1.f, 0.8, 1.2)};
  CHECK(phrase_text(thrice) == "tifa");
  const std::vector<Word> twice_then = {word("tiefer", 1.f, 0.0, 0.4), word("tivo", 1.f, 0.4, 0.8), word("come", 1.f, 0.9, 1.1), word("here", 1.f, 1.1, 1.3)};
  CHECK(phrase_text(twice_then) == "tifa come here");
  CHECK(tifa::ears::is_her_phrase("tifa tifa tifa"));
  // Many words of talk, little agreement: the grammar's "thank you" out of
  // nine words of the check is let go; the same two words out of two are
  // handed out (doubtful, for the mind to ask back about), and a stop out of
  // nine words is never let go.
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  auto talk = [&](const char* g1, const char* g2, int check_words, bool& handed, float& conf) {
    std::vector<Word> g = {word(g1, 1.f, 0.5, 0.8)};
    if (g2) g.push_back(word(g2, 1.f, 0.8, 1.0));
    std::vector<Word> c;
    for (int i = 0; i < check_words; ++i) c.push_back(word(("blah" + std::to_string(i)).c_str(), 0.9f, 0.1 + 0.3 * i, 0.35 + 0.3 * i));
    std::vector<ScriptedUtterance> ms = {{16000, g}}, cs = {{16000, c}};
    Ears ears(tifa::ears::scripted_recognizer(ms), tifa::ears::scripted_recognizer(cs));
    for (int i = 0; i < 20; ++i) ears.feed(quiet);
    const std::vector<Phrase> got = ears.take_heard();
    handed = !got.empty();
    conf = got.empty() ? -1.f : got[0].conf;
  };
  bool handed = false;
  float conf = 0.f;
  talk("thank", "you", 9, handed, conf);
  CHECK(!handed);
  talk("thank", "you", 2, handed, conf);
  CHECK(handed && conf < tifa::kHeardClearly);
  talk("stop", nullptr, 9, handed, conf);
  CHECK(handed && conf >= tifa::kStopHeard);
  // Agreed on, many words or not, it is handed out: "come here" inside a long sentence.
  std::vector<Word> g = {word("tiefer", 1.f, 0.0, 0.3), word("come", 1.f, 1.5, 1.7), word("here", 1.f, 1.7, 1.9)};
  std::vector<Word> c = {word("tivo", 0.9f, 0.0, 0.3), word("would", 0.9f, 0.4, 0.6), word("you", 0.9f, 0.6, 0.8), word("please", 0.9f, 0.9, 1.2),
                         word("just", 0.9f, 1.2, 1.4), word("come", 0.9f, 1.5, 1.7), word("here", 0.9f, 1.7, 1.9)};
  std::vector<ScriptedUtterance> ms = {{32000, g}}, cs = {{32000, c}};
  Ears ears(tifa::ears::scripted_recognizer(ms), tifa::ears::scripted_recognizer(cs));
  for (int i = 0; i < 25; ++i) ears.feed(quiet);
  const std::vector<Phrase> got = ears.take_heard();
  CHECK(got.size() == 1 && got[0].text == "tifa come here" && got[0].conf >= tifa::kHeardClearly);
}

TEST(the_ears_confidence_is_calibrated_by_a_table_from_recordings) {
  using tifa::ears::Calibration;
  using tifa::ears::CalibrationSample;
  // No table: identity. A table: straight lines between its points, running
  // to 0 at 0 and 1 at 1, so 0.6 means what the recordings said it means.
  Calibration none;
  CHECK(none.empty() && none.apply(0.37f) == 0.37f && none.apply(1.f) == 1.f && none.apply(0.f) == 0.f);
  Calibration t;
  t.points = {{0.4f, 0.2f}, {0.8f, 0.9f}};
  CHECK(std::fabs(t.apply(0.4f) - 0.2f) < 1e-5f && std::fabs(t.apply(0.8f) - 0.9f) < 1e-5f);
  CHECK(std::fabs(t.apply(0.6f) - 0.55f) < 1e-5f);   // halfway between the points
  CHECK(std::fabs(t.apply(0.2f) - 0.1f) < 1e-5f);    // halfway from (0, 0) to the first
  CHECK(std::fabs(t.apply(0.9f) - 0.95f) < 1e-5f);   // halfway from the last to (1, 1)
  CHECK(t.apply(0.f) == 0.f && t.apply(1.f) == 1.f && t.apply(-1.f) == 0.f && t.apply(2.f) == 1.f);
  // The file: written and read back the same; a table that goes down, or
  // leaves 0 to 1, or is not one, is refused and says why.
  std::string err;
  Calibration back;
  CHECK_MSG(back.parse(t.dump(), err), err);
  CHECK(back.points.size() == 2 && std::fabs(back.apply(0.6f) - 0.55f) < 1e-5f);
  CHECK(!back.parse("{\"format\":\"tifa-ears-calibration-1\",\"points\":[[0.4,0.9],[0.8,0.2]]}", err) && err.find("goes down") != std::string::npos);
  CHECK(!back.parse("{\"format\":\"tifa-ears-calibration-1\",\"points\":[[0.4,1.5]]}", err) && err.find("outside") != std::string::npos);
  CHECK(!back.parse("{\"points\":[[0.4,0.5]]}", err) && err.find("not a calibration table") != std::string::npos);
  CHECK(!back.parse("{{{", err) && err.find("not a calibration table") != std::string::npos);
  CHECK(back.parse("{\"format\":\"tifa-ears-calibration-1\",\"points\":[[0.8,0.9],[0.4,0.2]]}", err) && back.points[0].first == 0.4f);  // any order in the file
  const std::string path = temp_path("tifa-ears-calibration-test.json");
  CHECK_MSG(t.save(path, err), err);
  Calibration loaded;
  CHECK_MSG(loaded.load(path, err) && loaded.points.size() == 2, err);
  std::remove(path.c_str());
  CHECK(!loaded.load(temp_path("no-such-table.json"), err) && err.find("cannot read") != std::string::npos);
  // Where the ears look: TIFA_EARS_CALIBRATION, else the model folder.
  if (!std::getenv("TIFA_EARS_CALIBRATION")) {
    CHECK(Calibration::default_path("").empty());
    CHECK(Calibration::default_path("/models/small") == "/models/small/tifa-ears-calibration.json");
    CHECK(Calibration::default_path("/models/small/") == "/models/small/tifa-ears-calibration.json");
  }
  // From recordings: each bin's value is the share of its phrases that were
  // right, pulled toward the raw value by kCalibrationPrior pseudo-recordings;
  // so a few recordings move the table a little, and many move it where they
  // say. Fewer than two give no table at all.
  std::vector<CalibrationSample> few;
  CHECK(tifa::ears::calibrate(few).empty());
  CalibrationSample one;
  one.raw = 0.9f;
  one.right = true;
  few.push_back(one);
  CHECK(tifa::ears::calibrate(few).empty());
  std::vector<CalibrationSample> samples;
  auto add = [&](float raw, bool right, int n) {
    for (int i = 0; i < n; ++i) {
      CalibrationSample sm;
      sm.raw = raw;
      sm.right = right;
      samples.push_back(sm);
    }
  };
  add(0.95f, true, 8);  // all right, surely heard: close to raw, a little higher
  Calibration sure = tifa::ears::calibrate(samples);
  CHECK(sure.recordings == 8 && sure.points.size() == 1);
  CHECK(std::fabs(sure.points[0].second - (8.f + tifa::ears::kCalibrationPrior * 0.95f) / (8.f + tifa::ears::kCalibrationPrior)) < 1e-4f);
  // Phrases the recognizers agreed on at 0.7 that were wrong nine times in
  // ten: 0.7 is calibrated well below kHeardClearly, so the mind asks back
  // (phrases at one and the same raw value make one bin, however many);
  // 0.95, right every time, stays sure; and the table never goes down.
  add(0.7f, false, 18);
  add(0.7f, true, 2);
  Calibration mixed = tifa::ears::calibrate(samples);
  CHECK(mixed.points.size() == 2 && std::fabs(mixed.apply(0.7f) - (2.f + 4.f * 0.7f) / 24.f) < 1e-4f);
  CHECK(mixed.apply(0.7f) < tifa::kStopHeard);
  CHECK(mixed.apply(0.95f) > 0.9f);
  CHECK(mixed.apply(0.7f) <= mixed.apply(0.8f) && mixed.apply(0.8f) <= mixed.apply(0.95f));
  // Pooled: a bin surer in raw but worse in the recordings is pooled with the
  // one before it, so the table never goes down.
  samples.clear();
  add(0.5f, true, 5);
  add(0.6f, false, 5);
  Calibration pooled = tifa::ears::calibrate(samples);
  CHECK(pooled.points.size() == 2 && std::fabs(pooled.points[0].second - pooled.points[1].second) < 1e-5f);
  CHECK(std::fabs(pooled.points[0].second - ((5.f + 4.f * 0.5f) + (0.f + 4.f * 0.6f)) / 18.f) < 1e-4f);
  // Through the ears: every phrase heard carries both, the table's conf and
  // the raw agreement; a stop is never made less sure; a word given in
  // writing is as given; and the body sees conf, with raw when they differ.
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  std::vector<ScriptedUtterance> gs = {{8000, {word("help", 1.f, 0.1, 0.5)}}, {24000, {word("stop", 1.f, 1.1, 1.4)}}};
  std::vector<ScriptedUtterance> cs = {{8000, {word("help", 0.7f, 0.1, 0.5)}}, {24000, {word("stop", 0.7f, 1.1, 1.4)}}};
  Ears ears(tifa::ears::scripted_recognizer(gs), tifa::ears::scripted_recognizer(cs));
  Calibration low;
  low.points = {{0.7f, 0.3f}};
  ears.set_calibration([low](float raw) { return low.apply(raw); });
  CHECK(ears.calibrated());
  for (int i = 0; i < 20; ++i) ears.feed(quiet);
  ears.say("come here", 0.7f);
  std::vector<Phrase> got = ears.take_heard();
  CHECK(got.size() == 3);
  if (got.size() == 3) {
    CHECK(got[0].text == "help" && std::fabs(got[0].raw_conf - 0.7f) < 1e-4f && std::fabs(got[0].conf - 0.3f) < 1e-4f);
    CHECK(got[1].text == "stop" && std::fabs(got[1].raw_conf - 0.7f) < 1e-4f && std::fabs(got[1].conf - 0.7f) < 1e-4f);  // a stop keeps the surer
    CHECK(got[2].text == "come here" && std::fabs(got[2].conf - 0.7f) < 1e-4f && got[2].raw_conf == got[2].conf);
  }
  auto status = []() {
    tifa::ears::Status st;
    st.source = "a test";
    return st;
  };
  tifa::json::Value v;
  Ears again(tifa::ears::scripted_recognizer(gs), tifa::ears::scripted_recognizer(cs));
  again.set_calibration([low](float raw) { return low.apply(raw); });
  for (int i = 0; i < 20; ++i) again.feed(quiet);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(again, "{\"cmd\":\"heard\"}", status), v, err) && v["heard"].size() == 2);
  CHECK(std::fabs(v["heard"][0]["conf"].as_number() - 0.3) < 1e-4 && std::fabs(v["heard"][0]["raw"].as_number() - 0.7) < 1e-4);
  CHECK(std::fabs(v["heard"][1]["conf"].as_number() - 0.7) < 1e-4 && !v["heard"][1].has("raw"));
  CHECK(tifa::json::Value::parse(tifa::ears::answer(again, "{\"cmd\":\"status\"}", status), v, err) && v["calibrated"].as_bool());
  Ears plain(tifa::ears::scripted_recognizer(gs), nullptr);
  CHECK(!plain.calibrated());
  CHECK(tifa::json::Value::parse(tifa::ears::answer(plain, "{\"cmd\":\"status\"}", status), v, err) && !v["calibrated"].as_bool());
  // Recordings judged by their names: a phrase is right when its key is one
  // the file should hold ("tifa-come-here.wav" says "tifa come here"; a .txt
  // beside a WAV lists its phrases; a name that is none of her phrases means
  // nothing of hers was said), wrong otherwise, and one never heard is missed.
  using tifa::ears::phrase_key;
  CHECK(phrase_key("tifa come here") == "come here" && phrase_key("careful that is hot") == "careful" && phrase_key("tifa") == "tifa" &&
        phrase_key("this is the kitchen") == "place: kitchen" && phrase_key("the weather is lovely today").empty() && phrase_key("three").empty());
  const std::string dir = temp_path("tifa-ears-calibrate-test");
  std::filesystem::create_directories(dir);
  const Samples blip = sine(tifa::ears::kRate, 440.f, 0.2f, 0.1f);
  for (const char* name : {"stop", "tifa-come-here", "the-weather-is-lovely-today", "three", "help-me-please"})
    CHECK(tifa::ears::write_wav(dir + "/" + name + ".wav", blip, tifa::ears::kRate, err));
  {
    std::FILE* f = std::fopen((dir + "/three.txt").c_str(), "wb");
    std::fputs("stop\ncareful, that is hot\nhelp me please\n", f);
    std::fclose(f);
  }
  CHECK(tifa::ears::expected_phrases(dir + "/tifa-come-here.wav") == std::vector<std::string>{"tifa come here"});
  CHECK(tifa::ears::expected_phrases(dir + "/three.wav").size() == 3 && tifa::ears::expected_phrases(dir + "/the-weather-is-lovely-today.wav").empty());
  auto heard_as = [](const char* text, float raw) {
    Phrase p;
    p.text = text;
    p.conf = p.raw_conf = raw;
    return p;
  };
  auto hear = [&](const std::string& file) {
    std::vector<Phrase> out;
    const std::string name = std::filesystem::path(file).filename().string();
    if (name == "stop.wav") out.push_back(heard_as("stop", 0.42f));
    if (name == "tifa-come-here.wav") out.push_back(heard_as("tifa come here", 0.9f));
    if (name == "the-weather-is-lovely-today.wav") out.push_back(heard_as("thank you", 0.35f));  // none of hers was said
    if (name == "three.wav") {
      out.push_back(heard_as("stop", 0.5f));
      out.push_back(heard_as("careful that is hot", 0.95f));
      out.push_back(heard_as("come here", 0.55f));  // "help me please" was said: wrong, and help missed
    }
    return out;  // help-me-please.wav: nothing heard, so missed
  };
  tifa::ears::CalibrationRun run;
  CHECK_MSG(tifa::ears::judge_recordings(dir, hear, run, err), err);
  CHECK(run.files == 5 && run.right == 4 && run.wrong == 2 && run.missed == 2 && run.samples.size() == 6);
  CHECK(run.report.size() == 5 && run.report[0].find("help-me-please.wav: nothing heard; missed \"help me please\"") == 0);
  CHECK(run.report[2].find("the-weather-is-lovely-today.wav: heard \"thank you\" at 35%: wrong (none of hers was said)") == 0);
  CHECK(run.report[3].find("three.wav: heard \"stop\" at 50%: right; heard \"careful that is hot\" at 95%: right; heard \"come here\" at 55%: wrong; missed \"help me please\"") == 0);
  bool wrong_low = false, right_high = false;
  for (const auto& sm : run.samples) {
    if (sm.heard == "thank you") wrong_low = !sm.right && std::fabs(sm.raw - 0.35f) < 1e-4f;
    if (sm.heard == "tifa come here") right_high = sm.right && sm.expected == "tifa come here";
  }
  CHECK(wrong_low && right_high);
  CHECK(!tifa::ears::judge_recordings(temp_path("no-such-folder"), hear, run, err) && err.find("not a folder") != std::string::npos);
  std::filesystem::remove_all(dir);
}

// ---------------------------------------------------------------- the ears

TEST(the_ears_hand_out_each_phrase_once_with_its_confidence) {
  // Her grammar hears "help me [unk]" at one second; the whole language
  // hears "help me please" there with its own confidences.
  std::vector<ScriptedUtterance> main_script = {{16000, {word("help", 1.f, 0.4, 0.7), word("me", 1.f, 0.7, 0.9), word("[unk]", 1.f, 0.9, 1.4)}},
                                                {40000, {word("stop", 1.f, 2.0, 2.4)}}};
  std::vector<ScriptedUtterance> check_script = {{16000, {word("help", 0.9f, 0.4, 0.7), word("me", 0.8f, 0.7, 0.9), word("please", 1.f, 0.9, 1.4)}},
                                                 {40000, {word("stop", 0.42f, 2.0, 2.4)}}};
  Ears ears(tifa::ears::scripted_recognizer(main_script), tifa::ears::scripted_recognizer(check_script));
  int seen = 0;
  ears.on_phrase([&](const Phrase&) { seen++; });
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  for (int i = 0; i < 20; ++i) ears.feed(quiet);  // two seconds, a tenth at a time
  CHECK(ears.samples_fed() == 32000 && std::fabs(ears.seconds_fed() - 2.0) < 1e-6);
  std::vector<Phrase> got = ears.take_heard();
  CHECK_MSG(got.size() == 1 && got[0].text == "help me", got.empty() ? "nothing" : got[0].text);
  if (got.size() == 1) {
    CHECK(std::fabs(got[0].conf - 0.85f) < 1e-4f);
    CHECK(got[0].check == "help me please");
    CHECK(std::fabs(got[0].start - 0.4) < 1e-6 && std::fabs(got[0].end - 1.4) < 1e-6);
  }
  CHECK(ears.take_heard().empty());  // each phrase is handed out once
  for (int i = 0; i < 10; ++i) ears.feed(quiet);
  got = ears.take_heard();
  CHECK(got.size() == 1 && got[0].text == "stop" && std::fabs(got[0].conf - 0.42f) < 1e-4f);
  CHECK(seen == 2 && ears.phrases_heard() == 2 && ears.last_text() == "stop");
  // A word given in writing is a phrase, as sure as said (and never beyond 0 to 1).
  ears.say("come here", 1.4f);
  got = ears.take_heard();
  CHECK(got.size() == 1 && got[0].text == "come here" && got[0].conf == 1.f);
  // Without a check, a phrase is sure (less its unknown words).
  Ears alone(tifa::ears::scripted_recognizer(main_script), nullptr);
  for (int i = 0; i < 20; ++i) alone.feed(quiet);
  got = alone.take_heard();
  CHECK(got.size() == 1 && got[0].text == "help me" && std::fabs(got[0].conf - 2.f / 3.f) < 1e-4f && got[0].check.empty());
  // The whole language's words instead (--free): its text, its own confidence.
  Ears free(tifa::ears::scripted_recognizer(main_script), tifa::ears::scripted_recognizer(check_script), true);
  for (int i = 0; i < 20; ++i) free.feed(quiet);
  got = free.take_heard();
  CHECK(got.size() == 1 && got[0].text == "help me please" && std::fabs(got[0].conf - 0.9f) < 1e-4f);
  // The sound ending flushes what is pending.
  std::vector<ScriptedUtterance> late = {{15000, {word("yes", 1.f, 0.5, 0.9)}}};
  Ears ending(tifa::ears::scripted_recognizer(late), nullptr);
  for (int i = 0; i < 9; ++i) ending.feed(quiet);  // 14,400 samples: not there yet
  CHECK(ending.take_heard().empty());
  ending.finish();
  got = ending.take_heard();
  CHECK(got.size() == 1 && got[0].text == "yes");
  // Nothing she knows in an utterance: no phrase at all.
  std::vector<ScriptedUtterance> noise = {{1600, {word("[unk]", 1.f, 0.0, 0.1)}}};
  Ears nothing(tifa::ears::scripted_recognizer(noise), nullptr);
  for (int i = 0; i < 3; ++i) nothing.feed(quiet);
  CHECK(nothing.take_heard().empty() && nothing.phrases_heard() == 0);
  CHECK(nothing.level() == 0.f);
}

TEST(a_sudden_loud_stretch_that_is_not_a_phrase_is_a_noise) {
  // Iteration 13. Quiet, then a bang (a loud tenth of a second with no words
  // in it): a noise, handed out once it has settled. A loud stretch with a
  // phrase over it is speech, not a noise.
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);   // a background: 0.014 loud
  const Samples bang = sine(16000, 300.f, 0.1f, 0.8f);   // 0.57 loud
  std::vector<ScriptedUtterance> none;
  Ears ears(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 10; ++i) ears.feed(hum);
  CHECK(ears.background() > 0.005f && ears.background() < 0.02f);
  ears.feed(bang);
  ears.feed(bang);
  CHECK(ears.take_noises().empty());  // not settled yet
  for (int i = 0; i < 16; ++i) ears.feed(hum);  // 1.6 s of quiet after it: settled
  std::vector<tifa::ears::Noise> got = ears.take_noises();
  CHECK_MSG(got.size() == 1, std::to_string(got.size()));
  if (got.size() == 1) {
    CHECK(std::fabs(got[0].at - 1.0) < 1e-6 && std::fabs(got[0].end - 1.2) < 1e-6);
    CHECK(got[0].level > 0.5f && got[0].level <= 1.f);
  }
  CHECK(ears.take_noises().empty() && ears.noises_heard() == 1 && ears.phrases_heard() == 0);
  // The background does not follow the bang: the next bang is a noise too.
  ears.feed(bang);
  for (int i = 0; i < 16; ++i) ears.feed(hum);
  CHECK(ears.take_noises().size() == 1);
  // Loud speech: the utterance that ends over the loud stretch claims it,
  // words she knows or not ("[unk]" alone is still speech), even one the
  // recognizer ends a moment after the sound.
  std::vector<ScriptedUtterance> speech = {{24000, {word("stop", 1.f, 1.0, 1.4)}}};
  Ears talking(tifa::ears::scripted_recognizer(speech), nullptr);
  for (int i = 0; i < 10; ++i) talking.feed(hum);
  for (int i = 0; i < 5; ++i) talking.feed(bang);  // 1.0 to 1.5 s, the word "stop" in it, let out at 1.5 s
  for (int i = 0; i < 20; ++i) talking.feed(hum);
  CHECK(talking.take_heard().size() == 1);
  CHECK_MSG(talking.take_noises().empty(), "speech counted as a noise");
  CHECK(talking.noises_heard() == 0);
  std::vector<ScriptedUtterance> unknown = {{40000, {word("[unk]", 1.f, 1.0, 1.4)}}};  // ended a second after the sound
  Ears babble(tifa::ears::scripted_recognizer(unknown), nullptr);
  for (int i = 0; i < 10; ++i) babble.feed(hum);
  for (int i = 0; i < 5; ++i) babble.feed(bang);
  for (int i = 0; i < 20; ++i) babble.feed(hum);
  CHECK(babble.take_heard().empty() && babble.take_noises().empty() && babble.noises_heard() == 0);
  // The sound ending settles what is pending: no utterance is coming for it.
  Ears cut(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 5; ++i) cut.feed(hum);
  cut.feed(bang);
  cut.feed(hum);
  CHECK(cut.take_noises().empty());
  cut.finish();
  CHECK(cut.take_noises().size() == 1 && cut.noises_heard() == 1);
  // From silence, a tone is a noise too (the floor, not only the ratio).
  Ears silent(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 5; ++i) silent.feed(quiet);
  silent.feed(sine(16000, 300.f, 0.1f, 0.2f));  // 0.14 loud, over the floor
  for (int i = 0; i < 16; ++i) silent.feed(quiet);
  CHECK(silent.take_noises().size() == 1);
  // Below the floor: never a noise, however quiet it was before.
  Ears faint(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 5; ++i) faint.feed(quiet);
  faint.feed(sine(16000, 300.f, 0.1f, 0.05f));  // 0.035 loud
  for (int i = 0; i < 16; ++i) faint.feed(quiet);
  CHECK(faint.take_noises().empty());
  // The answer to the body carries them as sounds from nowhere she can tell.
  Ears again(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 5; ++i) again.feed(hum);
  again.feed(bang);
  for (int i = 0; i < 16; ++i) again.feed(hum);
  const std::string reply = tifa::ears::answer(again, "{\"cmd\":\"heard\"}", [] { return tifa::ears::Status{}; });
  CHECK(reply.find("\"sounds\":[{") != std::string::npos && reply.find("\"placed\":false") != std::string::npos && reply.find("\"kind\":\"noise\"") != std::string::npos);
  tifa::Observation obs;
  obs.x = 2.f;
  obs.y = 3.f;
  int added = 0;
  std::string err;
  CHECK(tifa::bridge::add_heard(reply, obs, added, err));
  CHECK(added == 1 && obs.sounds.size() == 1 && !obs.sounds[0].placed && obs.sounds[0].level > 0.5f && obs.sounds[0].kind == "noise");
  CHECK(obs.sounds[0].x == 2.f && obs.sounds[0].y == 3.f);
  const std::string st = tifa::ears::answer(again, "{\"cmd\":\"status\"}", [] { return tifa::ears::Status{}; });
  CHECK(st.find("\"noises\":1") != std::string::npos && st.find("\"background\":") != std::string::npos);
}

TEST(someone_speaking_at_length_is_not_a_row_of_noises) {
  // The user's run of 13 November: holding the talk button and saying a few
  // things one after another ("tifa, right here, follow me"), each loud start
  // was handed out as a noise a second and a half after it, because the
  // recognizer ends no utterance until the speaker pauses; she took her
  // attention off them and asked "did you hear that? Should I go and see?",
  // fourteen noises in seventeen holds. A pending noise now also waits for
  // the sound to have been quiet that long, so the utterance, when it ends,
  // still finds it and claims it.
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);
  const Samples loud = sine(16000, 300.f, 0.1f, 0.8f);
  // Three loud stretches with a short dip between them, 1.0 to 3.6 s; the
  // recognizer ends the one utterance at 4.0 s.
  std::vector<ScriptedUtterance> speech = {{64000, {word("tifa", 1.f, 1.0, 1.4), word("follow", 1.f, 1.6, 2.4), word("me", 1.f, 2.6, 3.6)}}};
  Ears ears(tifa::ears::scripted_recognizer(speech), nullptr);
  size_t noises = 0;
  auto feed = [&](const Samples& s, int tenths) {
    for (int i = 0; i < tenths; ++i) {
      ears.feed(s);
      noises += ears.take_noises().size();  // asked every tenth of a second, as the body asks every tick
    }
  };
  feed(hum, 10);
  feed(loud, 4);
  feed(hum, 2);
  feed(loud, 8);
  feed(hum, 2);
  feed(loud, 10);
  feed(hum, 30);
  CHECK_MSG(noises == 0, std::to_string(noises) + " noises from one long utterance");
  CHECK(ears.noises_heard() == 0);
  CHECK(ears.take_heard().size() == 1);
  // A bang with quiet after it is a noise as before, and so is a bang a
  // second before someone starts to speak: the utterance does not reach back
  // to it, and it is handed out once the speaker has been quiet.
  std::vector<ScriptedUtterance> later = {{64000, {word("stop", 1.f, 2.4, 3.0)}}};
  Ears mixed(tifa::ears::scripted_recognizer(later), nullptr);
  noises = 0;
  auto feed2 = [&](const Samples& s, int tenths) {
    for (int i = 0; i < tenths; ++i) {
      mixed.feed(s);
      noises += mixed.take_noises().size();
    }
  };
  feed2(hum, 10);
  feed2(loud, 2);   // the bang: 1.0 to 1.2 s
  feed2(hum, 12);   // 1.2 to 2.4 s
  feed2(loud, 6);   // "stop": 2.4 to 3.0 s
  CHECK(noises == 0);
  feed2(hum, 30);
  CHECK_MSG(noises == 1, std::to_string(noises));
  CHECK(mixed.take_heard().size() == 1);
}

TEST(the_ears_answer_the_body_and_serve_over_tcp) {
  std::vector<ScriptedUtterance> script = {{8000, {word("careful", 1.f, 0.1, 0.5)}}};
  Ears ears(tifa::ears::scripted_recognizer(script), nullptr);
  auto status = []() {
    tifa::ears::Status st;
    st.source = "a test";
    st.model = "none";
    return st;
  };
  tifa::json::Value v;
  std::string err;
  // The requests, one by one.
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"ping\"}", status), v, err) && v["ok"].as_bool());
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"heard\"}", status), v, err) && v["heard"].is_array() && v["heard"].size() == 0);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"say\",\"word\":\"help\",\"conf\":0.4}", status), v, err) && v["ok"].as_bool());
  const Samples quiet(static_cast<size_t>(tifa::ears::kChunk), 0);
  for (int i = 0; i < 6; ++i) ears.feed(quiet);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"heard\"}", status), v, err) && v["heard"].size() == 2);
  CHECK(v["heard"][0]["word"].as_string() == "help" && std::fabs(v["heard"][0]["conf"].as_number() - 0.4) < 1e-4);
  CHECK(v["heard"][1]["word"].as_string() == "careful" && v["heard"][1]["conf"].as_number() == 1.0 && std::fabs(v["heard"][1]["t"].as_number() - 0.5) < 1e-6);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"heard\"}", status), v, err) && v["heard"].size() == 0);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"status\"}", status), v, err) && v["ok"].as_bool() && v["phrases"].as_number() == 2 &&
        v["source"].as_string() == "a test" && v["last"].as_string() == "careful");
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"grammar\"}", status), v, err) && v["grammar"].size() > 150);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"say\"}", status), v, err) && v.has("error"));
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "{\"cmd\":\"dance\"}", status), v, err) && v["error"].as_string().find("unknown") != std::string::npos);
  CHECK(tifa::json::Value::parse(tifa::ears::answer(ears, "not json", status), v, err) && v["error"].as_string().find("bad json") != std::string::npos);
  // Over TCP, through the bridge's kind of link.
  CHECK(tifa::net::net_start(err));
  int port = 0;
  const tifa::net::sock_t ls = tifa::net::listen_on(0, port, err);
  CHECK_MSG(ls != tifa::net::kNoSocket && port > 0, err);
  if (ls == tifa::net::kNoSocket) return;
  std::int64_t answered = 0;
  std::thread server([&]() {
    const tifa::net::sock_t s = tifa::net::accept_one(ls);
    answered = tifa::ears::serve(s, ears, status);
    tifa::net::close_socket(s);
  });
  tifa::net::Link link("127.0.0.1", port);
  std::string reply;
  CHECK(link.ask("{\"cmd\":\"say\",\"word\":\"stop\",\"conf\":0.35}", reply) && reply.find("\"ok\"") != std::string::npos);
  CHECK(link.connected());
  CHECK(link.ask("{\"cmd\":\"heard\"}", reply));
  tifa::Observation obs;
  obs.x = 2.f;
  obs.y = 5.f;
  tifa::Sighting jo;
  jo.x = 4.f;
  jo.y = 5.f;
  jo.qualities.push_back(tifa::Quality::Tag("kind", "person"));
  obs.sightings.push_back(jo);
  int added = 0;
  CHECK_MSG(tifa::bridge::add_heard(reply, obs, added, err), err);
  CHECK(added == 1 && obs.heard.size() == 1 && obs.heard[0].word == "stop" && std::fabs(obs.heard[0].conf - 0.35f) < 1e-4f);
  CHECK(obs.heard[0].x == 4.f && obs.heard[0].y == 5.f);  // placed at the person in view
  link.close();
  server.join();
  tifa::net::close_socket(ls);
  CHECK(answered == 2);
  // A link to a port where nothing listens is simply not there, and costs nothing.
  tifa::net::Link none("127.0.0.1", port);
  CHECK(!none.ask("{\"cmd\":\"ping\"}", reply) && !none.connected());
  std::string lerr;
  tifa::net::Link bad;
  CHECK(!bad.set_address("nowhere", lerr) && !bad.wanted());
  CHECK(bad.set_address("7779", lerr) && bad.wanted() && bad.address() == "127.0.0.1:7779");
  CHECK(bad.set_address("10.0.0.2:7000", lerr) && bad.address() == "10.0.0.2:7000");
}

// ---------------------------------------------------------------- the bridge's links

TEST(a_stereo_pair_says_from_which_side_a_noise_came) {
  // Iteration 14. Two microphones 0.15 m apart: a burst that reaches the
  // right one 3 samples after the left came from the left, asin(343 * 3 /
  // 16000 / 0.15) = 25.4 degrees off straight ahead; the other way round,
  // from the right. The same in both: straight ahead (or behind).
  auto burst = [](int delay, Samples& l, Samples& r) {
    l.assign(4000, 0);
    r.assign(4000, 0);
    std::uint32_t seed = 7u;
    for (int i = 1000; i < 1800; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const double v = (static_cast<double>(seed >> 8) / 16777216.0 - 0.5) * 60000.0 * std::exp(-(i - 1000) / 600.0);
      l[static_cast<size_t>(i)] = static_cast<std::int16_t>(v);
      if (i + delay >= 0 && i + delay < 4000) r[static_cast<size_t>(i + delay)] = static_cast<std::int16_t>(v);
    }
  };
  Samples l, r;
  bool ok = false;
  burst(3, l, r);
  const float left = tifa::ears::stereo_bearing(l.data(), r.data(), l.size(), 0.15f, ok);
  CHECK_MSG(ok && std::fabs(left - 25.4f) < 2.f, std::to_string(left));
  burst(-3, l, r);
  const float right = tifa::ears::stereo_bearing(l.data(), r.data(), l.size(), 0.15f, ok);
  CHECK_MSG(ok && std::fabs(right + 25.4f) < 2.f, std::to_string(right));
  burst(0, l, r);
  CHECK(std::fabs(tifa::ears::stereo_bearing(l.data(), r.data(), l.size(), 0.15f, ok)) < 2.f && ok);
  // Silence, or two channels that do not hear the same thing: no bearing.
  const Samples zero(4000, 0);
  tifa::ears::stereo_bearing(zero.data(), zero.data(), zero.size(), 0.15f, ok);
  CHECK(!ok);
  burst(3, l, r);
  Samples other(4000, 0);
  for (size_t i = 0; i < other.size(); ++i) other[i] = static_cast<std::int16_t>((i * 7919u % 2000u) - 1000);
  tifa::ears::stereo_bearing(l.data(), other.data(), l.size(), 0.15f, ok);
  CHECK(!ok);
  // Through the ears: a noise with its bearing, out over the wire, into the
  // observation as a direction only, front and back alike.
  std::vector<ScriptedUtterance> none;
  Ears ears(tifa::ears::scripted_recognizer(none), nullptr);
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);
  for (int i = 0; i < 10; ++i) ears.feed2(hum, hum);
  Samples bl, br;
  burst(-4, bl, br);  // from the right
  for (size_t at = 0; at + static_cast<size_t>(tifa::ears::kChunk) <= bl.size(); at += static_cast<size_t>(tifa::ears::kChunk))
    ears.feed2(bl.data() + at, br.data() + at, static_cast<size_t>(tifa::ears::kChunk));
  for (int i = 0; i < 16; ++i) ears.feed2(hum, hum);
  const std::vector<tifa::ears::Noise> got = ears.take_noises();
  CHECK_MSG(got.size() == 1 && got[0].has_bearing && got[0].bearing < -25.f && got[0].bearing > -45.f,
            std::to_string(got.size()) + (got.empty() ? std::string() : " " + std::to_string(got[0].bearing)));
  for (int i = 0; i < 10; ++i) ears.feed2(hum, hum);
  burst(-4, bl, br);
  for (size_t at = 0; at + static_cast<size_t>(tifa::ears::kChunk) <= bl.size(); at += static_cast<size_t>(tifa::ears::kChunk))
    ears.feed2(bl.data() + at, br.data() + at, static_cast<size_t>(tifa::ears::kChunk));
  for (int i = 0; i < 16; ++i) ears.feed2(hum, hum);
  const std::string reply = tifa::ears::answer(ears, "{\"cmd\":\"heard\"}", []() { return tifa::ears::Status{}; });
  CHECK_MSG(reply.find("\"bearing\":") != std::string::npos && reply.find("\"front_back\":true") != std::string::npos, reply);
  tifa::Observation obs;
  int added = 0;
  std::string err;
  CHECK(tifa::bridge::add_heard(reply, obs, added, err) && obs.sounds.size() == 1);
  if (obs.sounds.size() == 1) CHECK(obs.sounds[0].has_bearing && obs.sounds[0].relative && obs.sounds[0].front_back && !obs.sounds[0].placed && obs.sounds[0].bearing < 0.f);
  // One microphone: no bearing, as before.
  Ears mono(tifa::ears::scripted_recognizer(none), nullptr);
  for (int i = 0; i < 10; ++i) mono.feed(hum);
  for (size_t at = 0; at + static_cast<size_t>(tifa::ears::kChunk) <= bl.size(); at += static_cast<size_t>(tifa::ears::kChunk))
    mono.feed(bl.data() + at, static_cast<size_t>(tifa::ears::kChunk));
  for (int i = 0; i < 16; ++i) mono.feed(hum);
  const std::vector<tifa::ears::Noise> m = mono.take_noises();
  CHECK(m.size() == 1 && !m[0].has_bearing);
  // A two-channel WAV, written and read back with its channels apart; a
  // one-channel file is not a pair.
  CHECK(tifa::ears::write_wav_stereo("tifa-test-pair.wav", bl, br, 16000, err));
  Samples rl, rr;
  CHECK(tifa::ears::read_wav_stereo("tifa-test-pair.wav", rl, rr, err) && rl == bl && rr == br);
  auto src = tifa::ears::wav_source("tifa-test-pair.wav", false, err, true);
  CHECK(src && src->stereo());
  if (src) {
    Samples cl, cr;
    CHECK(src->read2(cl, cr) && cl.size() == static_cast<size_t>(tifa::ears::kChunk) && cl[0] == bl[0] && cr[0] == br[0]);
  }
  CHECK(tifa::ears::write_wav("tifa-test-one.wav", bl, 16000, err));
  CHECK(!tifa::ears::read_wav_stereo("tifa-test-one.wav", rl, rr, err) && err.find("not two") != std::string::npos);
  std::remove("tifa-test-pair.wav");
  std::remove("tifa-test-one.wav");
}

TEST(a_stereo_pair_says_from_which_side_a_voice_came_and_the_bridge_places_the_words_by_it) {
  // Iteration 15: who spoke, from the voice's direction. The same burst, but
  // with the grammar ending an utterance over it ("come here"): the phrase
  // comes with the pair's bearing, as a noise does, and out over the wire;
  // the bridge then gives the words to the person nearest that line, not the
  // nearest person, and with nobody in view places them along it.
  auto burst = [](int delay, Samples& l, Samples& r) {
    l.assign(4000, 0);
    r.assign(4000, 0);
    std::uint32_t seed = 7u;
    for (int i = 1000; i < 1800; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const double v = (static_cast<double>(seed >> 8) / 16777216.0 - 0.5) * 60000.0 * std::exp(-(i - 1000) / 600.0);
      l[static_cast<size_t>(i)] = static_cast<std::int16_t>(v);
      if (i + delay >= 0 && i + delay < 4000) r[static_cast<size_t>(i + delay)] = static_cast<std::int16_t>(v);
    }
  };
  const Samples hum = sine(16000, 200.f, 0.1f, 0.02f);
  // The words end 0.3 s into the burst's 0.25 s: the utterance starts at the burst (16000 + 1000 samples = 1.0625 s).
  std::vector<ScriptedUtterance> script = {{20000, {word("come", 1.f, 1.06, 1.2), word("here", 1.f, 1.2, 1.3)}}};
  Ears ears(tifa::ears::scripted_recognizer(script), nullptr);
  for (int i = 0; i < 10; ++i) ears.feed2(hum, hum);
  Samples bl, br;
  burst(3, bl, br);  // from the left
  for (size_t at = 0; at + static_cast<size_t>(tifa::ears::kChunk) <= bl.size(); at += static_cast<size_t>(tifa::ears::kChunk))
    ears.feed2(bl.data() + at, br.data() + at, static_cast<size_t>(tifa::ears::kChunk));
  for (int i = 0; i < 6; ++i) ears.feed2(hum, hum);
  const std::vector<Phrase> got = ears.take_heard();
  CHECK_MSG(got.size() == 1 && got[0].text == "come here" && got[0].has_bearing && got[0].bearing > 15.f && got[0].bearing < 40.f,
            std::to_string(got.size()) + (got.empty() ? std::string() : " " + got[0].text + " " + std::to_string(got[0].bearing)));
  CHECK(ears.take_noises().empty());  // speech, not a noise
  // Over the wire: the bearing on the heard word, as on a noise.
  Ears again(tifa::ears::scripted_recognizer(script), nullptr);
  for (int i = 0; i < 10; ++i) again.feed2(hum, hum);
  for (size_t at = 0; at + static_cast<size_t>(tifa::ears::kChunk) <= bl.size(); at += static_cast<size_t>(tifa::ears::kChunk))
    again.feed2(bl.data() + at, br.data() + at, static_cast<size_t>(tifa::ears::kChunk));
  for (int i = 0; i < 6; ++i) again.feed2(hum, hum);
  const std::string reply = tifa::ears::answer(again, "{\"cmd\":\"heard\"}", []() { return tifa::ears::Status{}; });
  CHECK_MSG(reply.find("\"word\":\"come here\"") != std::string::npos && reply.find("\"bearing\":") != std::string::npos &&
                reply.find("\"relative\":true") != std::string::npos,
            reply);
  // The bridge: she faces +x; Jo is 2 away, 27 degrees to her left, Ann 1.5
  // away on her right. The nearest would be Ann; the voice came from 25
  // degrees to the left: Jo.
  auto person = [](float x, float y) {
    tifa::Sighting p;
    p.x = x;
    p.y = y;
    p.qualities.push_back(tifa::Quality::Tag("kind", "person"));
    return p;
  };
  tifa::Observation obs;
  obs.x = 5.f;
  obs.y = 5.f;
  obs.view.known = true;
  obs.view.dx = 1.f;
  obs.view.dy = 0.f;
  obs.view.fov = 90.f;
  obs.sightings = {person(6.8f, 5.9f), person(5.f, 3.5f)};
  int added = 0;
  std::string err;
  std::vector<std::string> notes;  // what the bridge's window says of it (iteration 15)
  CHECK(tifa::bridge::add_heard(reply, obs, added, err, &notes) && added == 1 && obs.heard.size() == 1);
  if (obs.heard.size() == 1) CHECK_MSG(obs.heard[0].x == 6.8f && obs.heard[0].y == 5.9f, std::to_string(obs.heard[0].x) + " " + std::to_string(obs.heard[0].y));
  CHECK_MSG(notes.size() == 1 && notes[0].rfind("heard \"come here\" (", 0) == 0 && notes[0].find("degrees to her left (or behind): placed at (7, 6)") != std::string::npos,
            notes.empty() ? std::string("no note") : notes[0]);
  // Behind her on the left counts as on the line too (a pair cannot tell front from back).
  obs.heard.clear();
  obs.sightings = {person(3.2f, 5.9f), person(5.f, 3.5f)};
  CHECK(tifa::bridge::add_heard(reply, obs, added, err) && obs.heard.size() == 1 && obs.heard[0].x == 3.2f && obs.heard[0].y == 5.9f);
  // Nobody near the line: the nearest person, as before. Nobody at all:
  // along the line, ahead, for the mind to go and look.
  obs.heard.clear();
  obs.sightings = {person(5.f, 3.5f)};
  CHECK(tifa::bridge::add_heard(reply, obs, added, err) && obs.heard.size() == 1 && obs.heard[0].y == 3.5f);
  obs.heard.clear();
  obs.sightings.clear();
  CHECK(tifa::bridge::add_heard(reply, obs, added, err) && obs.heard.size() == 1);
  if (obs.heard.size() == 1) CHECK_MSG(obs.heard[0].x > 6.5f && obs.heard[0].y > 5.5f, std::to_string(obs.heard[0].x) + " " + std::to_string(obs.heard[0].y));
  // Without a bearing (one microphone), the nearest person, as before, and
  // the window's line says only what was heard and where it was placed.
  obs.heard.clear();
  notes.clear();
  obs.sightings = {person(6.8f, 5.9f), person(5.f, 3.5f)};
  CHECK(tifa::bridge::add_heard("{\"heard\":[{\"word\":\"come here\",\"conf\":0.9}]}", obs, added, err, &notes) && obs.heard.size() == 1 && obs.heard[0].y == 3.5f);
  CHECK_MSG(notes.size() == 1 && notes[0] == "heard \"come here\" (90% sure): placed at (5, 4)", notes.empty() ? std::string("no note") : notes[0]);
}

TEST(the_bridge_places_the_ears_words_and_sends_her_lines_to_the_voice) {
  tifa::Observation obs;
  obs.x = 1.f;
  obs.y = 1.f;
  int added = 0;
  std::string err;
  // Nobody in view: the words are placed where she is.
  CHECK(tifa::bridge::add_heard("{\"heard\":[{\"word\":\"yes\",\"conf\":0.9},{\"word\":\"\",\"conf\":1}],\"fed\":3.2}", obs, added, err));
  CHECK(added == 1 && obs.heard.size() == 1 && obs.heard[0].x == 1.f && obs.heard[0].y == 1.f && std::fabs(obs.heard[0].conf - 0.9f) < 1e-4f);
  // The nearest person, not a thing, and not a person only guessed at.
  tifa::Sighting ball, far_person, near_person, ghost;
  ball.x = 1.5f;
  ball.y = 1.f;
  ball.qualities.push_back(tifa::Quality::Tag("kind", "object"));
  far_person.x = 6.f;
  far_person.y = 1.f;
  far_person.qualities.push_back(tifa::Quality::Tag("kind", "person"));
  near_person.x = 3.f;
  near_person.y = 1.f;
  near_person.qualities.push_back(tifa::Quality::Tag("kind", "person", 0.4f));  // glimpsed is enough to place a voice
  ghost.x = 1.2f;
  ghost.y = 1.f;
  ghost.qualities.push_back(tifa::Quality::Tag("kind", "person", 0.1f));  // not seen at all
  obs.sightings = {ball, far_person, near_person, ghost};
  obs.heard.clear();
  CHECK(tifa::bridge::add_heard("{\"heard\":[{\"word\":\"stop\",\"conf\":0.5}]}", obs, added, err));
  CHECK(added == 1 && obs.heard[0].x == 3.f && obs.heard[0].word == "stop");
  // A conf past 1 or missing: clamped, or sure.
  obs.heard.clear();
  CHECK(tifa::bridge::add_heard("{\"heard\":[{\"word\":\"no\",\"conf\":1.7},{\"word\":\"wait\"}]}", obs, added, err));
  CHECK(added == 2 && obs.heard[0].conf == 1.f && obs.heard[1].conf == 1.f);
  // Not the ears' answer: said so, nothing added.
  CHECK(!tifa::bridge::add_heard("{\"ok\":true}", obs, added, err) && added == 0 && !err.empty());
  CHECK(!tifa::bridge::add_heard("garbage", obs, added, err));
  // What she says goes to the voice, loud when called out; what she types does not.
  tifa::Intent it;
  std::string line;
  it.act = tifa::Act::Say;
  it.text = "Did you say \"help\"?";
  CHECK(tifa::bridge::line_to_say(it, line) && line == "{\"say\":\"Did you say \\\"help\\\"?\"}");
  it.loud = true;
  it.text = "Jo, stop! The hot silver box is dangerous.";
  CHECK(tifa::bridge::line_to_say(it, line) && line.find("\"loud\":true") != std::string::npos);
  it.act = tifa::Act::StepIn;
  it.loud = false;
  it.text = "Jo, I am stepping in: the hot silver box is dangerous.";
  CHECK(tifa::bridge::line_to_say(it, line) && line.find("stepping in") != std::string::npos && line.find("loud") == std::string::npos);
  it.act = tifa::Act::Offer;
  CHECK(tifa::bridge::line_to_say(it, line));
  it.act = tifa::Act::LookUp;
  it.text = "silver box";
  CHECK(!tifa::bridge::line_to_say(it, line));
  it.act = tifa::Act::Say;
  it.text = "";
  CHECK(!tifa::bridge::line_to_say(it, line));
  // Stepping in says its words on every tick of the act: the voice gets them once.
  tifa::bridge::VoiceGate gate;
  tifa::Intent step;
  step.act = tifa::Act::StepIn;
  step.text = "Jo, I am stepping in: the ball is coming at you.";
  CHECK(gate.line_to_say(step, 10, line));
  CHECK(!gate.line_to_say(step, 11, line) && !gate.line_to_say(step, 20, line));
  step.text = "Jo is out of danger now.";
  step.act = tifa::Act::Say;
  CHECK(gate.line_to_say(step, 21, line));  // other words: said
  step.text = "Jo, I am stepping in: the ball is coming at you.";
  step.act = tifa::Act::StepIn;
  CHECK(gate.line_to_say(step, 22, line));  // the same words again after others: said again
  CHECK(!gate.line_to_say(step, 30, line));
  CHECK(gate.line_to_say(step, 30 + tifa::bridge::kSameWordsTicks + 1, line));  // long after: said again
  // The wire carries conf in and loud out (iteration 12).
  tifa::Observation wire;
  std::string perr;
  tifa::json::Value v;
  CHECK(tifa::json::Value::parse("{\"t\":1,\"heard\":[{\"x\":1,\"y\":2,\"word\":\"help\",\"conf\":0.45},{\"x\":1,\"y\":2,\"word\":\"yes\"}],\"body\":{}}", v, perr));
  CHECK(tifa::observation_from_json(v, wire, perr) && wire.heard.size() == 2 && std::fabs(wire.heard[0].conf - 0.45f) < 1e-4f && wire.heard[1].conf == 1.f);
  CHECK(tifa::json::Value::parse("{\"t\":1,\"heard\":[{\"x\":1,\"y\":2,\"word\":\"help\",\"conf\":\"high\"}],\"body\":{}}", v, perr));
  CHECK(!tifa::observation_from_json(v, wire, perr) && perr.find("conf") != std::string::npos);
  tifa::Intent loud;
  loud.act = tifa::Act::Say;
  loud.text = "Stop!";
  loud.loud = true;
  const std::string dumped = tifa::intent_to_json(loud).dump();
  CHECK(dumped.find("\"loud\":true") != std::string::npos);
  tifa::Intent back;
  CHECK(tifa::json::Value::parse(dumped, v, perr) && tifa::intent_from_json(v, back, perr) && back.loud);
  loud.loud = false;
  CHECK(tifa::intent_to_json(loud).dump().find("loud") == std::string::npos);
}

// ---------------------------------------------------------------- the voice

TEST(the_voice_builds_the_command_and_makes_a_line_louder) {
  tifa::voice::Options o;
  o.piper = "C:/Program Files/piper/piper.exe";
  o.model = "C:/voices/en_US-lessac-medium.onnx";
  const std::string cmd = tifa::voice::piper_command(o, "out.wav", false);
  CHECK(cmd.find("\"C:/Program Files/piper/piper.exe\" --model \"C:/voices/en_US-lessac-medium.onnx\" --output_file \"out.wav\"") != std::string::npos);
  CHECK(cmd.find("length_scale") == std::string::npos);
  const std::string loud = tifa::voice::piper_command(o, "out.wav", true);
  CHECK(loud.find("--length_scale 0.90") != std::string::npos);  // a little faster when called out
  // Louder: scaled, and eased near full scale so nothing clips harshly.
  Samples s = {1000, -1000, 30000, -30000, 0, 20000};
  CHECK(tifa::voice::louder(s, 1.8f));
  CHECK(s[0] == 1800 && s[1] == -1800 && s[4] == 0);
  CHECK(s[2] > 30000 && s[3] == -s[2]);  // eased, never past full scale (an int16 cannot be)
  CHECK(s[5] > 20000 && s[5] < 32767);
  Samples unchanged = {5000};
  CHECK(!tifa::voice::louder(unchanged, 1.f) && unchanged[0] == 5000);
  // The whole of a loud line is louder than the quiet one.
  const Samples tone = sine(16000, 300.f, 0.2f, 0.3f);
  Samples louder_tone = tone;
  tifa::voice::louder(louder_tone, 1.8f);
  CHECK(tifa::ears::loudness(louder_tone) > tifa::ears::loudness(tone) * 1.5f);
  // Without Piper, saying fails plainly and makes no file.
  tifa::voice::Options none;
  none.piper = temp_path("no-such-piper");
  none.dry = true;
  tifa::voice::Voice v(none);
  CHECK(!v.piper_present());
  std::string wav, err;
  CHECK(!v.say("hello", false, wav, err) && err.find("Piper is not at") != std::string::npos && v.lines_said() == 0);
}

TEST(the_voice_says_lines_in_order_and_answers_over_tcp) {
  std::vector<std::string> said;
  std::mutex said_mutex;
  tifa::voice::Speaker speaker([&](const tifa::voice::Line& l) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));  // a line takes a moment to say
    std::lock_guard<std::mutex> lock(said_mutex);
    said.push_back((l.loud ? "LOUD " : "") + l.text);
  });
  tifa::json::Value v;
  std::string err;
  CHECK(tifa::voice::answer(speaker, "{\"say\":\"One.\"}", true, "a-voice.onnx").empty());  // nothing comes back for a line
  CHECK(tifa::voice::answer(speaker, "{\"say\":\"Two!\",\"loud\":true}", true, "a-voice.onnx").empty());
  CHECK(tifa::voice::answer(speaker, "{\"say\":\"\"}", true, "a-voice.onnx").empty());  // an empty line is nothing to say
  speaker.drain();
  {
    std::lock_guard<std::mutex> lock(said_mutex);
    CHECK(said.size() == 2 && said[0] == "One." && said[1] == "LOUD Two!");
  }
  CHECK(tifa::json::Value::parse(tifa::voice::answer(speaker, "{\"cmd\":\"status\"}", true, "a-voice.onnx"), v, err));
  CHECK(v["ok"].as_bool() && v["said"].as_number() == 2 && v["waiting"].as_number() == 0 && v["last"].as_string() == "Two!" && v["piper"].as_bool() &&
        v["voice"].as_string() == "a-voice.onnx");
  CHECK(tifa::json::Value::parse(tifa::voice::answer(speaker, "{\"cmd\":\"ping\"}", false, ""), v, err) && v["ok"].as_bool());
  CHECK(tifa::json::Value::parse(tifa::voice::answer(speaker, "{\"cmd\":\"sing\"}", false, ""), v, err) && v.has("error"));
  CHECK(tifa::json::Value::parse(tifa::voice::answer(speaker, "{{", false, ""), v, err) && v["error"].as_string().find("bad json") != std::string::npos);
  // Over TCP: the bridge tells the voice and never waits.
  CHECK(tifa::net::net_start(err));
  int port = 0;
  const tifa::net::sock_t ls = tifa::net::listen_on(0, port, err);
  CHECK_MSG(ls != tifa::net::kNoSocket, err);
  if (ls == tifa::net::kNoSocket) return;
  std::int64_t lines = 0;
  std::thread server([&]() {
    const tifa::net::sock_t s = tifa::net::accept_one(ls);
    lines = tifa::voice::serve(s, speaker, true, "a-voice.onnx");
    tifa::net::close_socket(s);
  });
  tifa::net::Link link("127.0.0.1", port);
  CHECK(link.tell("{\"say\":\"Three.\"}"));
  CHECK(link.tell("{\"say\":\"Four.\"}"));
  std::string reply;
  CHECK(link.ask("{\"cmd\":\"status\"}", reply, 1000) && reply.find("\"ok\":true") != std::string::npos);
  speaker.drain();
  CHECK(link.ask("{\"cmd\":\"stop\"}", reply, 1000) && reply.find("\"dropped\":0") != std::string::npos);
  link.close();
  server.join();
  tifa::net::close_socket(ls);
  CHECK(lines == 4);
  std::lock_guard<std::mutex> lock(said_mutex);
  CHECK(said.size() == 4 && said[2] == "Three." && said[3] == "Four.");
}

// ---------------------------------------------------------------- real speech (skipped without the programs)

TEST(with_vosk_and_the_model_she_hears_her_phrases_in_speech) {
  const std::string model = env_or("TIFA_VOSK_MODEL", "");
  const std::string samples = env_or("TIFA_EARS_SAMPLES", "");
  // Skipped only for a reason it can name (iteration 14: the test skipped on
  // the user's PC in iterations 12 to 14 without saying which of these it was).
  std::string missing;
  if (!tifa::ears::vosk_built_in()) missing += " Vosk is not built in (VOSK_DIR at configure time);";
  if (model.empty()) missing += " TIFA_VOSK_MODEL is not set;";
  else if (!file_there(model + "/am/final.mdl")) missing += " TIFA_VOSK_MODEL (" + model + ") holds no model (no am/final.mdl in it);";
  if (samples.empty()) missing += " TIFA_EARS_SAMPLES is not set;";
  else if (!file_there(samples + "/careful-that-is-hot.wav")) missing += " TIFA_EARS_SAMPLES (" + samples + ") holds no careful-that-is-hot.wav (tools/make-ears-samples);";
  if (!missing.empty()) {
    std::printf("  skipped:%s\n", missing.c_str());
    g_skipped++;
    return;
  }
  auto hear = [&](const std::string& file, bool check) {
    std::string err;
    auto main = tifa::ears::vosk_recognizer(model, tifa::ears::grammar_json(), err);
    auto chk = check ? tifa::ears::vosk_recognizer(model, "", err) : nullptr;
    CHECK_MSG(main != nullptr, err);
    std::vector<Phrase> out;
    if (!main) return out;
    Ears ears(std::move(main), std::move(chk));
    auto src = tifa::ears::wav_source(samples + "/" + file, false, err);
    CHECK_MSG(src != nullptr, err);
    if (!src) return out;
    Samples chunk;
    while (src->read(chunk)) ears.feed(chunk);
    ears.finish();
    return ears.take_heard();
  };
  // Her phrases, spoken: heard as her words, sure enough to act on.
  std::vector<Phrase> got = hear("careful-that-is-hot.wav", true);
  CHECK_MSG(got.size() == 1 && got[0].text == "careful that is hot", got.empty() ? "nothing" : got[0].text);
  if (got.size() == 1) CHECK_MSG(got[0].conf >= tifa::kHeardClearly, std::to_string(got[0].conf));
  got = hear("come-here-tifa.wav", true);
  CHECK_MSG(got.size() == 1 && tifa::canonical_word(got[0].text) == "come here", got.empty() ? "nothing" : got[0].text);
  // A stop: heard, and at least sure enough to count as one.
  got = hear("stop.wav", true);
  CHECK_MSG(got.size() == 1 && got[0].text == "stop" && got[0].conf >= tifa::kStopHeard, got.empty() ? "nothing" : got[0].text + " " + std::to_string(got[0].conf));
  // Her name (iteration 14): alone, and before a phrase, written as "tifa"
  // (tools/make-ears-samples makes tifa.wav and tifa-come-here.wav).
  if (file_there(samples + "/tifa.wav") && file_there(samples + "/tifa-come-here.wav")) {
    got = hear("tifa.wav", true);
    CHECK_MSG(got.size() == 1 && got[0].text == "tifa" && got[0].conf >= tifa::kStopHeard, got.empty() ? "nothing" : got[0].text + " " + std::to_string(got[0].conf));
    got = hear("tifa-come-here.wav", true);
    CHECK_MSG(got.size() == 1 && tifa::canonical_word(got[0].text) == "come here" && tifa::says_her_name(got[0].text) && got[0].conf >= tifa::kHeardClearly,
              got.empty() ? "nothing" : got[0].text + " " + std::to_string(got[0].conf));
  } else {
    std::printf("  (tifa.wav or tifa-come-here.wav is not there: her name is not checked; make the samples again)\n");
  }
  // Something that is none of her words: nothing is handed to her.
  got = hear("the-weather-is-lovely-today.wav", true);
  CHECK_MSG(got.empty(), got.empty() ? "" : got[0].text);
  // Three phrases in one recording, in order, each ending later than the last
  // (three.wav is made by tools/make-ears-samples.sh; the .bat cannot, so it may be missing).
  if (file_there(samples + "/three.wav")) {
    got = hear("three.wav", true);
    CHECK_MSG(got.size() == 3, std::to_string(got.size()));
    if (got.size() == 3) {
      CHECK(got[0].text == "stop" && got[1].text == "careful that is hot" && tifa::canonical_word(got[2].text) == "help");
      CHECK(got[0].end < got[1].end && got[1].end < got[2].end);
      for (const auto& p : got) CHECK(!p.check.empty());
    }
  } else {
    std::printf("  (three.wav is not there: the three-in-one recording is not checked)\n");
  }
  // The calibration tool (iteration 15) over the same recordings, judged by
  // their names: every phrase right, none wrong (three.wav needs its
  // three.txt beside it; without that file it is not there to judge), none
  // missed; and the table it makes says a phrase heard at the recordings'
  // raw agreement is surer than that (all were right), but not sure.
  tifa::ears::CalibrationRun run;
  std::string err;
  auto hear_file = [&](const std::string& path) { return hear(path.substr(path.find_last_of("/\\") + 1), true); };
  CHECK_MSG(tifa::ears::judge_recordings(samples, hear_file, run, err), err);
  const bool three_judged = file_there(samples + "/three.wav") && file_there(samples + "/three.txt");
  const bool three_unjudged = file_there(samples + "/three.wav") && !file_there(samples + "/three.txt");
  CHECK_MSG(run.right >= 5 && run.missed == 0 && run.wrong == (three_unjudged ? 3 : 0),
            std::to_string(run.right) + " right, " + std::to_string(run.wrong) + " wrong, " + std::to_string(run.missed) + " missed");
  if (three_judged) CHECK(run.right == 8);
  const tifa::ears::Calibration made = tifa::ears::calibrate(run.samples);
  CHECK(!made.empty() && made.recordings == run.right + run.wrong);
  if (!made.empty() && run.wrong == 0) {
    const float raw = made.points[0].first;
    CHECK_MSG(made.apply(raw) > raw && made.apply(raw) < 1.f, std::to_string(raw) + " -> " + std::to_string(made.apply(raw)));
  }
  // Unchecked, the same phrases are heard, sure.
  got = hear("careful-that-is-hot.wav", false);
  CHECK(got.size() == 1 && got[0].text == "careful that is hot" && got[0].conf == 1.f && got[0].check.empty());
  // A model that is not there is said plainly.
  CHECK(tifa::ears::vosk_recognizer(temp_path("no-such-model"), "", err) == nullptr && err.find("cannot load") != std::string::npos);
}

TEST(with_piper_the_voice_makes_a_line_of_sound_and_louder_when_called_out) {
  tifa::voice::Options o;
  o.piper = env_or("TIFA_PIPER", "");
  o.model = env_or("TIFA_PIPER_VOICE", "");
  o.dry = true;
  o.out_dir = temp_path("");
  tifa::voice::Voice v(o);
  if (o.piper.empty() || o.model.empty() || !v.piper_present()) {
    std::printf("  skipped: needs TIFA_PIPER=the piper program and TIFA_PIPER_VOICE=a .onnx voice\n");
    g_skipped++;
    return;
  }
  std::string wav, loud_wav, err;
  CHECK_MSG(v.say("Jo, I am stepping in: the hot silver box is dangerous.", false, wav, err), err);
  Samples s, l;
  CHECK_MSG(tifa::ears::read_wav(wav, s, err), err);
  CHECK(s.size() > 16000 / 2);  // more than half a second of sound
  CHECK_MSG(v.say("Jo, I am stepping in: the hot silver box is dangerous.", true, loud_wav, err), err);
  CHECK_MSG(tifa::ears::read_wav(loud_wav, l, err), err);
  CHECK(wav != loud_wav);
  // Louder: the gain makes the same line about 1.75 times as loud (the soft
  // limit takes a little). The called-out line is a second Piper run, and
  // Piper's own dice make one run of a line up to a fifth louder or quieter
  // than another (20 pairs of runs on Linux and Windows, 3 November: called
  // out 1.47 to 2.34 times as loud; and once, in a test run on Windows,
  // 1.24), so between the two runs the bar is lower: louder, by a tenth at
  // least.
  Samples g = s;
  CHECK(tifa::voice::louder(g, o.loud_gain));
  CHECK_MSG(tifa::ears::loudness(g) > tifa::ears::loudness(s) * 1.5f, std::to_string(tifa::ears::loudness(g)) + " vs " + std::to_string(tifa::ears::loudness(s)));
  CHECK_MSG(tifa::ears::loudness(l) > tifa::ears::loudness(s) * 1.1f, std::to_string(tifa::ears::loudness(l)) + " vs " + std::to_string(tifa::ears::loudness(s)));
  // (Piper is asked to say a loud line a little faster too, but a voice may
  // ignore that, and Piper's timing varies from one run to the next, so the
  // length is not checked.)
  CHECK(v.lines_said() == 2);
  std::remove(wav.c_str());
  std::remove(loud_wav.c_str());
}

}  // namespace

int main() {
  for (const auto& t : tests()) {
    const int before = g_failures, checks = g_checks;
    std::printf("%s\n", t.name);
    t.fn();
    std::printf("  %s (%d checks)\n", g_failures == before ? "ok" : "FAILED", g_checks - checks);
  }
  std::printf("\n%d checks, %d failures%s\n", g_checks, g_failures, g_skipped ? (", " + std::to_string(g_skipped) + " skipped").c_str() : "");
  return g_failures == 0 ? 0 : 1;
}
