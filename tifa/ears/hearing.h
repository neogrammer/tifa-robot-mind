// tifa_ears (iteration 12): a narrow AI that turns sound into her words,
// each phrase with how sure the ears are of it. Two recognizers listen to
// the same sound: one that knows only her vocabulary (a grammar: it picks
// the phrase of hers that fits best, or "[unk]" for anything else), and a
// free one with the whole language, used only to check the first. A phrase
// is as sure as the two agree on it, word by word. The mind never sees
// sound, only {word, conf}, and decides what to do with a doubtful one
// (it asks back). The recognizer itself is behind an interface: Vosk when
// it is built in, a scripted one for the tests.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "audio.h"

namespace tifa {
namespace ears {

// One word as a recognizer gives it: its text, how sure (0 to 1, 1 when the
// recognizer does not say), and when (seconds into the sound).
struct Word {
  std::string text;
  float conf = 1.f;
  double start = 0.0, end = 0.0;
};

// A phrase heard: what the ears make of it, in her words, with how sure they
// are, and when it ended. `words` is the grammar's, `check` what the free
// recognizer heard there, for the record.
struct Phrase {
  std::string text;
  float conf = 1.f;
  // How far the two recognizers agreed, before the calibration table
  // (iteration 15, calibration.h): the same as conf without a table.
  float raw_conf = 1.f;
  double start = 0.0, end = 0.0;
  std::vector<Word> words;
  std::string check;
  // A word given in writing (say(): a typed word, a test), not heard
  // (Tifa on the Quest 5: the ears' library never takes one for her own
  // voice).
  bool written = false;
  // Who spoke, from the voice's direction (iteration 15): with a stereo
  // pair, the angle off straight ahead the voice came from, + to her left,
  // front and back alike (as a noise's, over the start of the phrase).
  bool has_bearing = false;
  float bearing = 0.f;
};

// A recognizer: fed sound, it hands back an utterance's words when it hears
// one end (a pause), and the rest when the sound ends. Times are seconds
// into the sound it has been fed.
class Recognizer {
 public:
  virtual ~Recognizer() = default;
  // True when an utterance ended in this chunk: its words are in `out`.
  virtual bool accept(const std::int16_t* samples, size_t n, std::vector<Word>& out) = 0;
  // Whatever is pending, as an utterance (the sound ended, or the other
  // recognizer ended one here and this one must keep in step).
  virtual void flush(std::vector<Word>& out) = 0;
  virtual std::string name() const = 0;
};

// A recognizer for the tests: a script of utterances, each let out once the
// sound fed has reached its sample. No sound is listened to.
struct ScriptedUtterance {
  std::int64_t at_sample = 0;
  std::vector<Word> words;
};
std::unique_ptr<Recognizer> scripted_recognizer(std::vector<ScriptedUtterance> script);

// Vosk, when it is built in (TIFA_HAVE_VOSK): a model folder, and a grammar
// (a JSON array of phrases) or an empty string for the whole language. Null
// with err when it is not built in, or the model cannot be loaded.
std::unique_ptr<Recognizer> vosk_recognizer(const std::string& model_dir, const std::string& grammar_json, std::string& err);
// Two of them over one model loaded once (Tifa on the Quest 5, for the
// headset: the model is the most of the ears' memory and their start):
// `main` with the grammar (or the whole language when it is empty) and,
// with want_check, `check` with the whole language. False with err as above.
bool vosk_recognizer_pair(const std::string& model_dir, const std::string& grammar_json, bool want_check,
                          std::unique_ptr<Recognizer>& main, std::unique_ptr<Recognizer>& check, std::string& err);
bool vosk_built_in();

// The grammar: every phrase she knows (words.cpp: the known phrases, the
// other ways of saying them, the ones that count only on their own, her name
// and the words that mean nothing on their own), lowercase, no apostrophes,
// and "[unk]" last, as a JSON array.
std::vector<std::string> grammar_phrases();
std::string grammar_json();

// How sure a phrase is (0 to 1), from the grammar's words and the free
// recognizer's words over the same stretch of sound. For each of the
// grammar's words, not counting "[unk]": the free recognizer heard the same
// word there (over at least half its stretch): that word's own confidence;
// it heard another word there: kMismatch, and up to (never quite) kNearMiss
// the nearer that word is in spelling to hers ("sob" for "stop" is a near
// miss, "me" is not: the free recognizer's slips are mostly near misses);
// it heard nothing there: kNothing. The phrase is the mean of those. With no
// check at all: kUnchecked, less the share of "[unk]" in it.
constexpr float kMismatch = 0.25f;
constexpr float kNearMiss = 0.6f;
constexpr float kNothing = 0.4f;
constexpr float kUnchecked = 1.f;
// Her name (iteration 14): the small model has no word "tifa", so the words
// it hears her name as (tifa::name_forms(): "tiefer", "tivo", "shiva" and
// the rest) are in the grammar in its place and written back as "tifa".
// To the check they are all one word: the free recognizer hearing any of
// them where the grammar heard one is the two agreeing it was her name, at
// kNameAgreed or what the free recognizer says, whichever is more.
constexpr float kNameAgreed = 0.8f;
bool is_name_form(const std::string& w);
// Her name split by the check (iteration 15, from the user's recordings): the
// free recognizer hears "tifa" as two short words, "t for" or "the for". The
// words it heard over a stand-in of hers, run together, with the same
// consonants as her name or one of its stand-ins (name_sound_key: th as t,
// ph and v as f, sh as s, c and ck as k, d as t, z as s, vowels and doubled
// letters dropped) are the two agreeing on her name too.
std::string name_sound_key(const std::string& words);
bool sounds_like_her_name(const std::string& words);
// A junk utterance (iteration 15, from the user's recordings): the free
// recognizer heard kJunkWords words or more where the grammar made a phrase
// of one or two, and the two agree on it at less than kHeardClearly (nine
// words of talk taken as "thank you"): speech that was none of hers, mined
// for a phrase. Not handed out; a stop is never let go this way.
constexpr int kJunkWords = 5;
// Whether what the ears made of an utterance is a phrase of hers at all
// (iteration 14): one of her phrases, alone or inside it; a place named; or
// her name. A piece of one that means nothing by itself ("the", "study",
// "hey"), which the recognizer can put out from speech that was none of
// hers, is not handed out (a word given in writing always is).
bool is_her_phrase(const std::string& text);
// kMismatch for a word nothing like hers, rising toward kNearMiss as the
// spelling gets closer (1 less the edit distance over the longer length).
float mismatch_confidence(const std::string& hers, const std::string& theirs);
float phrase_confidence(const std::vector<Word>& grammar, const std::vector<Word>* check);
// The phrase's text: the grammar's words with "[unk]" left out, joined; her
// name said more than once in a breath ("tifa tifa tifa", iteration 15) is
// her name once.
std::string phrase_text(const std::vector<Word>& grammar);

// A noise (iteration 13): a sudden loud stretch of sound that was not a
// phrase of hers. `at` is seconds into the sound it began, `level` how loud
// it was above the background (0 to 1). The mind gets it as a sound from
// nowhere it can tell (a microphone has no direction), and decides what to
// do about it as it does with anything unexpected.
struct Noise {
  double at = 0.0, end = 0.0;
  float level = 0.f;
  // Where it came from, with a stereo pair (iteration 14): degrees off
  // straight ahead, + to her left. A pair cannot tell front from back.
  bool has_bearing = false;
  float bearing = 0.f;
};

// Where a sound came from, with two microphones side by side (iteration
// 14): how much later it reached the right one than the left, found by
// cross-correlating the two over the start of the sound (to a fraction of a
// sample), gives the angle off straight ahead: asin(speed * delay /
// spacing), + to her left (the left heard it first), - to her right.
// kMicSpacing is the distance between them, kSoundSpeed the speed of sound.
// ok is false when the two do not agree enough to say (too quiet, or no
// clear peak).
constexpr float kMicSpacing = 0.15f;  // metres
constexpr float kSoundSpeed = 343.f;  // metres a second
constexpr double kBearingWindow = 0.25;  // seconds from a noise's start the bearing is worked out over
float stereo_bearing(const std::int16_t* left, const std::int16_t* right, size_t n, float spacing, bool& ok);
// A chunk this many times louder than the background, and at least this
// loud, starts a noise; it ends when the sound falls back. An utterance a
// recognizer ends over it (within kNoiseMargin seconds), words she knows or
// not, was speech, not a noise: the noise is dropped. A noise is handed out
// once it has been over for kNoiseSettle seconds with no utterance to claim
// it (the recognizers take a moment to end one; a bang ends none), and the
// sound has been quiet that long: someone speaking at length ends no
// utterance until they pause, and the loud starts of what they say were
// handed out as noises meanwhile (the user's run of 13 November: fourteen
// noises "from where you are" in seventeen holds of the talk button). With
// TIFA_EARS_DEBUG set, each utterance both recognizers ended is printed.
constexpr float kNoiseRatio = 4.f;
constexpr float kNoiseFloor = 0.08f;
constexpr double kNoiseMargin = 0.6;
constexpr double kNoiseSettle = 1.5;

// The ears: sound from a source, through the recognizers, into a queue of
// phrases the body takes with take_heard(), and of noises it takes with
// take_noises(). Thread-safe for one reader and one listener.
class Ears {
 public:
  // The main recognizer gives the phrases; the check recognizer (may be
  // null) only their confidence. `free_words`: the words are a whole-language
  // recognizer's (the check's if there is one, else the main's) and the
  // phrase is as sure as that recognizer says, on average.
  Ears(std::unique_ptr<Recognizer> main, std::unique_ptr<Recognizer> check, bool free_words = false);
  // Feed a chunk of sound (16 kHz mono). Phrases that end go into the queue.
  void feed(const std::int16_t* samples, size_t n);
  void feed(const Samples& s) { feed(s.data(), s.size()); }
  // Two channels (iteration 14): the recognizers hear the two mixed, and
  // each noise gets the bearing the pair gives it (Noise::has_bearing).
  void feed2(const std::int16_t* left, const std::int16_t* right, size_t n);
  void feed2(const Samples& l, const Samples& r) { feed2(l.data(), r.data(), l.size() < r.size() ? l.size() : r.size()); }
  void set_mic_spacing(float metres) { spacing_ = metres > 0.01f ? metres : kMicSpacing; }
  // The calibration table (iteration 15, calibration.h): raw agreement to
  // the chance the phrase is right, applied to every phrase heard before it
  // is judged junk or handed out (Phrase::raw_conf keeps the raw value). A
  // word given in writing (say) is not calibrated. Empty means identity.
  void set_calibration(std::function<float(float)> table) { calibrate_ = std::move(table); }
  bool calibrated() const { return static_cast<bool>(calibrate_); }
  void finish();  // the sound ended: whatever is pending is a phrase
  // The phrases heard since the last call (each handed out once).
  std::vector<Phrase> take_heard();
  // The noises heard since the last call (each handed out once): loud
  // stretches that were not phrases, settled (iteration 13).
  std::vector<Noise> take_noises();
  int noises_heard() const { return noises_.load(); }
  float background() const { return background_.load(); }  // the slow average loudness
  // A word given in writing (a typed word, a test): a phrase, sure as said.
  void say(const std::string& text, float conf);
  std::int64_t samples_fed() const { return fed_.load(); }
  double seconds_fed() const { return static_cast<double>(fed_.load()) / kRate; }
  int phrases_heard() const { return heard_.load(); }
  float level() const { return level_.load(); }  // how loud the last chunk was
  std::string last_text() const;
  // Called with each phrase as it is heard, on the listening thread (for the
  // program's own printing).
  void on_phrase(std::function<void(const Phrase&)> f) { on_phrase_ = std::move(f); }

 private:
  void finished(std::vector<Word> grammar, bool force_check);
  std::unique_ptr<Recognizer> main_, check_;
  bool free_words_;
  std::atomic<std::int64_t> fed_{0};
  std::atomic<int> heard_{0};
  std::atomic<float> level_{0.f};
  std::atomic<float> background_{0.f};
  std::atomic<int> noises_{0};
  bool in_noise_ = false;        // the listening thread's: a loud stretch is on
  double loud_end_ = -1e18;      // the listening thread's: when the latest loud chunk ended
  Noise noise_now_;
  std::vector<Noise> noise_pending_;  // under mutex_: over, waiting to settle or be claimed by a phrase
  std::vector<Noise> noise_queue_;    // under mutex_: settled, for the body
  void noise_chunk(float level, double at, double end);  // the detector, per chunk
  void bear(Noise& nz) const;                            // its bearing, from the two channels kept
  bool bear_span(double at, double end, float& deg) const;  // the bearing of the sound between at and end (iteration 15)
  // The last few seconds of the two channels (iteration 14), the listening
  // thread's: stereo_from_ is the sample the first of them is.
  bool stereo_ = false;
  float spacing_ = kMicSpacing;
  std::vector<std::int16_t> hist_l_, hist_r_;
  std::int64_t stereo_from_ = 0;
  std::string last_text_;  // under mutex_
  std::function<float(float)> calibrate_;  // the calibration table, or none (iteration 15)
  std::vector<Word> check_pending_;  // the check recognizer's finished words, not yet matched to a phrase
  mutable std::mutex mutex_;
  std::vector<Phrase> queue_;
  std::function<void(const Phrase&)> on_phrase_;
};

}  // namespace ears
}  // namespace tifa
