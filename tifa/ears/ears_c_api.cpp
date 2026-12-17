// Her ears as a library (Tifa on the Quest 5): include/tifa/ears_c_api.h.
// The program's ears (hearing.h) behind a C API: sound pushed at any rate is
// brought to 16 kHz and heard on a thread of the ears' own, a tenth of a
// second at a time as the program hears a microphone; the program's request
// lines are answered by the program's own code (server.h), and what the ears
// hear while she speaks is let go as her own voice.
#define TIFA_EARS_NATIVE_BUILD 1
#include "tifa/ears_c_api.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "calibration.h"
#include "hearing.h"
#include "server.h"
#include "tifa/json_min.h"
#include "tifa/words.h"

namespace {

using tifa::ears::kChunk;
using tifa::ears::kRate;

const char* kVersion = "tifa_ears 16.1 (Tifa on the Quest 5: her ears on the headset)";
std::string g_last_error;

// How long after she stops a sound is still her own voice: the last of her
// line leaves the speaker and reaches the microphone's stream a moment after
// the app's player says it has finished.
constexpr double kSelfTail = 0.6;
// Lines of hers older than this (seconds of sound) are forgotten.
constexpr double kSelfKeep = 30.0;

// Sound at any rate brought to 16 kHz as it comes, on the 16-bit scale. Above
// 16 kHz each sample out is the mean of the samples in its stretch (a box
// filter, so what is above 8 kHz does not fold down into speech); below, the
// samples are drawn between those that came. At 16 kHz the samples pass as
// they are.
class To16k {
 public:
  void push(const float* in, int n, int rate, std::vector<std::int16_t>& out) {
    if (rate <= 0 || n <= 0) return;
    if (rate != rate_) reset(rate);
    for (int i = 0; i < n; ++i) {
      double x = static_cast<double>(in[i]);
      if (x > 1.0) x = 1.0;
      if (x < -1.0) x = -1.0;
      one(x * 32767.0, out);
    }
  }
  void push(const short* in, int n, int rate, std::vector<std::int16_t>& out) {
    if (rate <= 0 || n <= 0) return;
    if (rate != rate_) reset(rate);
    for (int i = 0; i < n; ++i) one(static_cast<double>(in[i]), out);
  }
  int rate() const { return rate_; }

 private:
  void reset(int rate) {
    rate_ = rate;
    step_ = static_cast<double>(rate) / kRate;
    acc_ = 0.0;
    count_ = 0;
    t_ = 0.0;
    phase_ = 0.0;
    started_ = false;
  }
  static std::int16_t clip(double v) {
    v = std::round(v);
    if (v > 32767.0) v = 32767.0;
    if (v < -32768.0) v = -32768.0;
    return static_cast<std::int16_t>(v);
  }
  void one(double x, std::vector<std::int16_t>& out) {
    if (step_ >= 1.0) {
      // Down (or the same): integrate and dump, a stretch of step_ samples.
      acc_ += x;
      count_++;
      t_ += 1.0;
      if (t_ >= step_ - 1e-9) {
        out.push_back(clip(acc_ / count_));
        acc_ = 0.0;
        count_ = 0;
        t_ -= step_;
        if (t_ < 1e-9) t_ = 0.0;
      }
      return;
    }
    // Up: samples out at every step_ of the way between the last in and this one.
    if (!started_) {
      started_ = true;
      last_ = x;
      out.push_back(clip(x));
      phase_ = step_;
      return;
    }
    while (phase_ <= 1.0 + 1e-9) {
      out.push_back(clip(last_ + (x - last_) * phase_));
      phase_ += step_;
    }
    phase_ -= 1.0;
    last_ = x;
  }
  int rate_ = 0;
  double step_ = 1.0;
  double acc_ = 0.0;
  int count_ = 0;
  double t_ = 0.0;
  double phase_ = 0.0, last_ = 0.0;
  bool started_ = false;
};

// A line of hers: from when she began it to when she stopped (samples of
// 16 kHz sound pushed by then; to < 0 while she is still saying it).
struct Line {
  std::int64_t from = 0, to = -1;
  std::string words;
};

std::string lower_words(const std::string& s) {
  std::string out;
  for (char c : s) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (std::isalnum(u)) out.push_back(static_cast<char>(std::tolower(u)));
    else if (c == '\'') continue;
    else if (!out.empty() && out.back() != ' ') out.push_back(' ');
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

bool every_word_in(const std::string& phrase, const std::string& line) {
  const std::string p = lower_words(phrase), l = " " + lower_words(line) + " ";
  size_t at = 0;
  bool any = false;
  while (at < p.size()) {
    size_t sp = p.find(' ', at);
    if (sp == std::string::npos) sp = p.size();
    const std::string w = p.substr(at, sp - at);
    at = sp + 1;
    if (w.empty()) continue;
    any = true;
    if (l.find(" " + w + " ") == std::string::npos) return false;
  }
  return any;
}

}  // namespace

struct tifa_ears {
  std::unique_ptr<tifa::ears::Ears> ears;
  std::string model, calibration;
  bool listening = false;

  // Sound waiting to be heard (16 kHz), and the ears' thread.
  std::mutex mu;
  std::condition_variable wake, idle;
  std::deque<std::int16_t> waiting;
  std::int64_t pushed = 0;  // samples of 16 kHz sound pushed so far: the ears' clock
  bool busy = false, end_asked = false, stop = false;
  To16k to16k;
  std::vector<std::int16_t> converted;
  std::thread thread;

  // Her own voice (under mu): her lines, and what was let go as hers.
  std::vector<Line> lines;
  int own_phrases = 0, own_noises = 0;

  std::mutex log_mu;
  std::string log;  // lines not yet taken

  std::string answer, log_out;  // what the last call returned

  void note(const std::string& line) {
    std::lock_guard<std::mutex> lk(log_mu);
    log += line;
    log += '\n';
  }

  void run() {
    std::vector<std::int16_t> chunk;
    for (;;) {
      bool finish = false;
      {
        std::unique_lock<std::mutex> lk(mu);
        wake.wait(lk, [&] { return stop || end_asked || waiting.size() >= static_cast<size_t>(kChunk); });
        if (stop) return;
        const size_t n = std::min(waiting.size(), static_cast<size_t>(kChunk));
        chunk.assign(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(n));
        waiting.erase(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(n));
        finish = end_asked && waiting.empty();
        busy = true;
      }
      if (!chunk.empty()) ears->feed(chunk.data(), chunk.size());
      if (finish) ears->finish();
      {
        std::lock_guard<std::mutex> lk(mu);
        busy = false;
        if (finish) end_asked = false;
      }
      idle.notify_all();
    }
  }

  template <typename T>
  void push(const T* samples, int n, int rate) {
    if (!samples || n <= 0 || rate <= 0) return;
    {
      std::lock_guard<std::mutex> lk(mu);
      converted.clear();
      to16k.push(samples, n, rate, converted);
      waiting.insert(waiting.end(), converted.begin(), converted.end());
      pushed += static_cast<std::int64_t>(converted.size());
    }
    wake.notify_one();
  }

  // Whether a stretch of sound (seconds on the ears' clock) was while she
  // spoke: the line it falls in, or null.
  const Line* hers_at(double start, double end) const {
    for (const auto& l : lines) {
      const double a = static_cast<double>(l.from) / kRate;
      const double b = l.to < 0 ? 1e18 : static_cast<double>(l.to) / kRate + kSelfTail;
      if (end >= a && start <= b) return &l;
    }
    return nullptr;
  }

  // Whether a phrase heard while she said a line is her own voice, to let go.
  // With the microphone open: yes, but for a stop that is not in her own
  // words (a stop not meant costs nothing, a stop missed could). Behind a
  // button (hold to speak: the microphone is fed only while the wearer holds
  // it to speak to her): only if she is saying those very words. In the
  // user's run of 13 November their "yes" to her question was let go three
  // times, and "follow me" and "come on" once each, all while she was asking
  // "did you hear that? Should I go and see?".
  static bool phrase_is_hers(const std::string& heard, const std::string& line, bool button) {
    if (button) return every_word_in(heard, line);
    return !(tifa::canonical_word(heard) == "stop" && tifa::canonical_word(line) != "stop" && !every_word_in(heard, line));
  }

  std::string heard(bool button = false) {
    std::vector<tifa::ears::Phrase> phrases = ears->take_heard();
    std::vector<tifa::ears::Noise> noises = ears->take_noises();
    const double fed = ears->seconds_fed();
    std::vector<tifa::ears::Phrase> kept;
    std::vector<tifa::ears::Noise> kept_noises;
    {
      std::lock_guard<std::mutex> lk(mu);
      for (auto& p : phrases) {
        const Line* l = p.written ? nullptr : hers_at(p.start, p.end);
        if (l && !phrase_is_hers(p.text, l->words, button)) l = nullptr;
        if (!l) {
          kept.push_back(std::move(p));
          continue;
        }
        own_phrases++;
        note("tifa_ears: her own voice, let go: \"" + p.text + "\" (" + std::to_string(static_cast<int>(std::lround(p.conf * 100.f))) +
             "% sure, while she said \"" + l->words + "\")");
      }
      for (auto& nz : noises) {
        const double end = nz.end > nz.at ? nz.end : nz.at;
        if (hers_at(nz.at, end)) {
          own_noises++;
          note("tifa_ears: her own voice, let go: a noise (" + std::to_string(static_cast<int>(std::lround(nz.level * 100.f))) + "% loud)");
          continue;
        }
        kept_noises.push_back(nz);
      }
      // Lines long over cannot matter any more.
      const std::int64_t keep_from = static_cast<std::int64_t>((fed - kSelfKeep) * kRate);
      lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const Line& l) { return l.to >= 0 && l.to < keep_from; }), lines.end());
    }
    return tifa::ears::heard_reply(kept, kept_noises, fed);
  }

  std::string status_line(const std::string& line) {
    const std::string base = tifa::ears::answer(*ears, line, [&] {
      tifa::ears::Status st;
      st.source = "sound pushed by the app";
      st.model = model;
      st.sound_over = false;
      return st;
    });
    tifa::json::Value v;
    std::string err;
    if (!tifa::json::Value::parse(base, v, err) || !v.is_object()) return base;
    std::lock_guard<std::mutex> lk(mu);
    bool speaking = false;
    for (const auto& l : lines) speaking = speaking || l.to < 0;
    v.set("listening", listening)
        .set("own_voice", own_phrases)
        .set("own_noises", own_noises)
        .set("speaking", speaking)
        .set("pushed", static_cast<double>(pushed) / kRate)
        .set("waiting", static_cast<double>(waiting.size()) / kRate)
        .set("rate_in", to16k.rate());
    return v.dump();
  }
};

extern "C" {

const char* tifa_ears_version(void) { return kVersion; }

int tifa_ears_has_vosk(void) { return tifa::ears::vosk_built_in() ? 1 : 0; }

const char* tifa_ears_last_error(void) { return g_last_error.c_str(); }

tifa_ears* tifa_ears_create(const char* options_json) {
  g_last_error.clear();
  tifa::json::Value v = tifa::json::Value::object();
  const std::string text = options_json ? options_json : "";
  if (!text.empty()) {
    std::string err;
    if (!tifa::json::Value::parse(text, v, err) || !v.is_object()) {
      g_last_error = "the options are not a JSON object" + (err.empty() ? std::string() : ": " + err);
      return nullptr;
    }
  }
  std::unique_ptr<tifa_ears> h(new tifa_ears());
  h->model = v["model"].as_string();
  const bool check = v["check"].as_bool(true);
  std::unique_ptr<tifa::ears::Recognizer> main_rec, check_rec;
  if (!h->model.empty()) {
    std::string err;
    if (!tifa::ears::vosk_recognizer_pair(h->model, tifa::ears::grammar_json(), check, main_rec, check_rec, err)) {
      g_last_error = err;
      return nullptr;
    }
    h->listening = true;
    h->note("tifa_ears: listening with Vosk over " + h->model + (check ? ", her words checked against the whole language" : ", her words unchecked"));
  } else {
    main_rec = tifa::ears::scripted_recognizer({});
    h->note("tifa_ears: no model: only words given in writing are heard");
  }
  h->ears.reset(new tifa::ears::Ears(std::move(main_rec), std::move(check_rec), false));
  // The calibration table (iteration 15), as the program reads it.
  h->calibration = v["calibration"].as_string();
  const bool asked = !h->calibration.empty();
  if (!asked && !h->model.empty()) h->calibration = tifa::ears::Calibration::default_path(h->model);
  if (!h->calibration.empty()) {
    tifa::ears::Calibration table;
    std::string cerr;
    if (table.load(h->calibration, cerr) && !table.empty()) {
      h->ears->set_calibration([table](float raw) { return table.apply(raw); });
      h->note("tifa_ears: confidence calibrated by " + h->calibration + " (" + std::to_string(table.recordings) + " recordings, " +
              std::to_string(table.points.size()) + " points)");
    } else if (asked || cerr.find("cannot read") == std::string::npos) {
      h->note("tifa_ears: no calibration from " + h->calibration + (cerr.empty() ? std::string() : ": " + cerr) + "; conf is how far the two recognizers agree");
    }
  }
  tifa_ears* raw = h.release();
  raw->thread = std::thread([raw] { raw->run(); });
  return raw;
}

const char* tifa_ears_take_log(tifa_ears* h) {
  if (!h) return "";
  std::lock_guard<std::mutex> lk(h->log_mu);
  h->log_out.swap(h->log);
  h->log.clear();
  return h->log_out.c_str();
}

void tifa_ears_push(tifa_ears* h, const float* samples, int n, int rate) {
  if (h) h->push(samples, n, rate);
}

void tifa_ears_push_s16(tifa_ears* h, const short* samples, int n, int rate) {
  if (h) h->push(samples, n, rate);
}

void tifa_ears_self(tifa_ears* h, const char* words) {
  if (!h) return;
  std::lock_guard<std::mutex> lk(h->mu);
  for (auto& l : h->lines)
    if (l.to < 0) l.to = h->pushed;  // the line before ends here
  if (words && *words) {
    Line l;
    l.from = h->pushed;
    l.words = words;
    h->lines.push_back(l);
  }
}

void tifa_ears_settle(tifa_ears* h, int end) {
  if (!h) return;
  std::unique_lock<std::mutex> lk(h->mu);
  if (end) h->end_asked = true;
  h->wake.notify_all();
  h->idle.wait(lk, [&] { return !h->busy && !h->end_asked && h->waiting.size() < static_cast<size_t>(kChunk); });
}

const char* tifa_ears_command(tifa_ears* h, const char* line) {
  if (!h) return "{\"error\":\"no ears\"}";
  const std::string l = line ? line : "";
  tifa::json::Value v;
  std::string err;
  const bool ok = tifa::json::Value::parse(l, v, err) && v.is_object();
  const std::string cmd = ok ? v["cmd"].as_string() : std::string();
  if (cmd == "heard") h->answer = h->heard(v["button"].as_bool(false));
  else if (cmd == "hers")  // how the rule above would decide: {"cmd":"hers","heard":"yes","line":"did you hear that","button":true}
    h->answer = std::string("{\"hers\":") + (tifa_ears::phrase_is_hers(v["heard"].as_string(), v["line"].as_string(), v["button"].as_bool(false)) ? "true" : "false") + "}";
  else if (cmd == "status") h->answer = h->status_line(l);
  else
    h->answer = tifa::ears::answer(*h->ears, l, [&] {
      tifa::ears::Status st;
      st.source = "sound pushed by the app";
      st.model = h->model;
      return st;
    });
  return h->answer.c_str();
}

void tifa_ears_destroy(tifa_ears* h) {
  if (!h) return;
  {
    std::lock_guard<std::mutex> lk(h->mu);
    h->stop = true;
  }
  h->wake.notify_all();
  if (h->thread.joinable()) h->thread.join();
  delete h;
}

}  // extern "C"
