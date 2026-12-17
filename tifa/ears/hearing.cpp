// tifa_ears (iteration 12): sound into her words, with how sure the ears are.
#include "hearing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "tifa/core.h"
#include "tifa/words.h"

namespace tifa {
namespace ears {

namespace {

class ScriptedRecognizer : public Recognizer {
 public:
  explicit ScriptedRecognizer(std::vector<ScriptedUtterance> script) : script_(std::move(script)) {
    std::sort(script_.begin(), script_.end(), [](const ScriptedUtterance& a, const ScriptedUtterance& b) { return a.at_sample < b.at_sample; });
  }
  bool accept(const std::int16_t*, size_t n, std::vector<Word>& out) override {
    fed_ += static_cast<std::int64_t>(n);
    if (next_ < script_.size() && script_[next_].at_sample <= fed_) {
      out = script_[next_++].words;
      return true;
    }
    return false;
  }
  void flush(std::vector<Word>& out) override {
    out.clear();
    // What the script has coming up next is taken as the utterance in
    // progress, as a real recognizer gives its best guess so far.
    if (next_ < script_.size() && script_[next_].at_sample <= fed_ + kChunk) out = script_[next_++].words;
  }
  std::string name() const override { return "scripted"; }

 private:
  std::vector<ScriptedUtterance> script_;
  size_t next_ = 0;
  std::int64_t fed_ = 0;
};

bool is_unk(const std::string& w) { return w == "[unk]" || w == "<unk>"; }

}  // namespace

bool is_her_phrase(const std::string& text) {
  // Something she knows in it, a place named, or her name alone ("hey tifa").
  return !tifa::canonical_word(text).empty() || !tifa::place_named(text).empty() || tifa::tidy_words(text) == "tifa";
}

bool is_name_form(const std::string& w) {
  if (w == "tifa") return true;
  for (const auto& f : tifa::name_forms())
    if (w == f) return true;
  return false;
}

std::string name_sound_key(const std::string& words) {
  std::string letters;
  for (unsigned char c : words)
    if (std::isalpha(c)) letters.push_back(static_cast<char>(std::tolower(c)));
  std::string key;
  for (size_t i = 0; i < letters.size(); ++i) {
    char c = letters[i];
    const char next = i + 1 < letters.size() ? letters[i + 1] : '\0';
    if ((c == 't' || c == 'p' || c == 's' || c == 'c') && next == 'h') {
      c = c == 't' ? 't' : c == 'p' ? 'f' : 's';  // th, ph, sh, ch
      ++i;
    } else if (c == 'c' && next == 'k') {
      c = 'k';
      ++i;
    } else if (c == 'c' || c == 'q') {
      c = 'k';
    } else if (c == 'v') {
      c = 'f';
    } else if (c == 'd') {
      c = 't';
    } else if (c == 'z') {
      c = 's';
    }
    if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y' || c == 'h' || c == 'w') continue;
    if (!key.empty() && key.back() == c) continue;
    key.push_back(c);
  }
  return key;
}

bool sounds_like_her_name(const std::string& words) {
  const std::string key = name_sound_key(words);
  if (key.size() < 2) return false;  // one consonant is too little to go by ("fifa" is "f": matched as a word, not a sound)
  if (key == name_sound_key("tifa")) return true;
  for (const auto& f : tifa::name_forms())
    if (key == name_sound_key(f)) return true;
  return false;
}

std::unique_ptr<Recognizer> scripted_recognizer(std::vector<ScriptedUtterance> script) {
  return std::unique_ptr<Recognizer>(new ScriptedRecognizer(std::move(script)));
}

float mismatch_confidence(const std::string& hers, const std::string& theirs) {
  // The edit distance between the two spellings.
  const size_t n = hers.size(), m = theirs.size();
  if (n == 0 || m == 0) return kMismatch;
  std::vector<size_t> prev(m + 1), cur(m + 1);
  for (size_t j = 0; j <= m; ++j) prev[j] = j;
  for (size_t i = 1; i <= n; ++i) {
    cur[0] = i;
    for (size_t j = 1; j <= m; ++j) {
      const size_t sub = prev[j - 1] + (hers[i - 1] == theirs[j - 1] ? 0 : 1);
      cur[j] = std::min(sub, std::min(prev[j] + 1, cur[j - 1] + 1));
    }
    prev.swap(cur);
  }
  const float longer = static_cast<float>(std::max(n, m));
  const float alike = 1.f - static_cast<float>(prev[m]) / longer;  // 1 would be the same word, which never comes here
  return kMismatch + (kNearMiss - kMismatch) * std::max(0.f, std::min(1.f, alike));
}

float phrase_confidence(const std::vector<Word>& grammar, const std::vector<Word>* check) {
  int known = 0, unk = 0;
  for (const auto& w : grammar) (is_unk(w.text) ? unk : known)++;
  if (known == 0) return 0.f;
  if (!check) return kUnchecked * static_cast<float>(known) / static_cast<float>(known + unk);
  float sum = 0.f;
  for (const auto& g : grammar) {
    if (is_unk(g.text)) continue;
    const double span = std::max(1e-3, g.end - g.start);
    float best = -1.f;  // the free word that covers most of this one
    double best_cover = 0.0;
    for (const auto& c : *check) {
      const double cover = std::min(g.end, c.end) - std::max(g.start, c.start);
      if (cover <= 0.0 || cover < 0.5 * span) continue;
      if (cover > best_cover || (cover == best_cover && c.text == g.text)) {
        best_cover = cover;
        if (is_name_form(g.text) && is_name_form(c.text)) best = std::max(c.conf, kNameAgreed);  // her name, both ways
        else best = c.text == g.text ? c.conf : (is_unk(c.text) ? kNothing : mismatch_confidence(g.text, c.text));
      }
    }
    // Her name split in two by the check (iteration 15): the words it heard
    // mostly within her stand-in's stretch, run together, sound like her name.
    if (is_name_form(g.text) && best < kNameAgreed) {
      std::string run;
      float sum_conf = 0.f;
      int n = 0;
      for (const auto& c : *check) {
        const double cspan = std::max(1e-3, c.end - c.start);
        const double cover = std::min(g.end, c.end) - std::max(g.start, c.start);
        if (cover <= 0.0 || cover < 0.5 * cspan || is_unk(c.text)) continue;
        run += c.text;
        sum_conf += c.conf;
        n++;
      }
      if (n >= 2 && sounds_like_her_name(run)) best = std::max(sum_conf / static_cast<float>(n), kNameAgreed);
    }
    sum += best < 0.f ? kNothing : best;
  }
  return std::max(0.f, std::min(1.f, sum / static_cast<float>(known)));
}

std::string phrase_text(const std::vector<Word>& grammar) {
  std::string out;
  bool last_name = false;
  for (const auto& w : grammar) {
    if (is_unk(w.text) || w.text.empty()) continue;
    const bool name = is_name_form(w.text);
    if (name && last_name) continue;  // said more than once in a breath (iteration 15): her name once
    last_name = name;
    if (!out.empty()) out += ' ';
    out += name ? std::string("tifa") : w.text;  // her name, as the mind knows it (iteration 14)
  }
  return out;
}

Ears::Ears(std::unique_ptr<Recognizer> main, std::unique_ptr<Recognizer> check, bool free_words)
    : main_(std::move(main)), check_(std::move(check)), free_words_(free_words) {}

void Ears::feed(const std::int16_t* samples, size_t n) {
  if (n == 0) return;
  const double at = static_cast<double>(fed_.load()) / kRate;
  {
    Samples chunk(samples, samples + n);
    level_ = loudness(chunk);
  }
  fed_ += static_cast<std::int64_t>(n);
  noise_chunk(level_.load(), at, static_cast<double>(fed_.load()) / kRate);
  std::vector<Word> words;
  if (check_) {
    if (check_->accept(samples, n, words)) check_pending_.insert(check_pending_.end(), words.begin(), words.end());
  }
  words.clear();
  if (main_->accept(samples, n, words)) finished(std::move(words), true);
}

float stereo_bearing(const std::int16_t* left, const std::int16_t* right, size_t n, float spacing, bool& ok) {
  ok = false;
  if (n < 32 || spacing <= 0.f) return 0.f;
  const int reach = static_cast<int>(std::ceil(spacing / kSoundSpeed * kRate)) + 1;  // the most the delay can be, in samples, and one more
  double el = 0.0, er = 0.0;
  for (size_t i = 0; i < n; ++i) {
    el += static_cast<double>(left[i]) * left[i];
    er += static_cast<double>(right[i]) * right[i];
  }
  if (el < 1e3 || er < 1e3) return 0.f;
  std::vector<double> c(static_cast<size_t>(2 * reach + 1), 0.0);
  for (int lag = -reach; lag <= reach; ++lag) {
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
      const std::int64_t j = static_cast<std::int64_t>(i) + lag;
      if (j < 0 || j >= static_cast<std::int64_t>(n)) continue;
      sum += static_cast<double>(left[i]) * right[static_cast<size_t>(j)];
    }
    c[static_cast<size_t>(lag + reach)] = sum / std::sqrt(el * er);
  }
  size_t k = 0;
  for (size_t i = 1; i < c.size(); ++i)
    if (c[i] > c[k]) k = i;
  if (c[k] < 0.3) return 0.f;  // the two do not hear the same sound
  // To a fraction of a sample: the top of a parabola through the peak.
  double frac = 0.0;
  if (k > 0 && k + 1 < c.size()) {
    const double a = c[k - 1], b = c[k], d = c[k + 1];
    const double den = a - 2.0 * b + d;
    if (std::fabs(den) > 1e-12) frac = 0.5 * (a - d) / den;
  }
  const double delay = (static_cast<double>(k) - reach + frac) / kRate;  // seconds the right heard it after the left
  const double s = std::max(-1.0, std::min(1.0, static_cast<double>(kSoundSpeed) * delay / spacing));
  ok = true;
  return static_cast<float>(std::asin(s) * 57.29577951308232);
}

void Ears::feed2(const std::int16_t* left, const std::int16_t* right, size_t n) {
  if (n == 0) return;
  stereo_ = true;
  // Kept a few seconds, for the bearing of a noise once it has ended.
  hist_l_.insert(hist_l_.end(), left, left + n);
  hist_r_.insert(hist_r_.end(), right, right + n);
  const size_t keep = static_cast<size_t>(4 * kRate);
  if (hist_l_.size() > keep) {
    const size_t drop = hist_l_.size() - keep;
    hist_l_.erase(hist_l_.begin(), hist_l_.begin() + static_cast<std::ptrdiff_t>(drop));
    hist_r_.erase(hist_r_.begin(), hist_r_.begin() + static_cast<std::ptrdiff_t>(drop));
    stereo_from_ += static_cast<std::int64_t>(drop);
  }
  Samples mono(n);
  for (size_t i = 0; i < n; ++i) mono[i] = static_cast<std::int16_t>((static_cast<int>(left[i]) + static_cast<int>(right[i])) / 2);
  feed(mono.data(), n);
}

bool Ears::bear_span(double at, double end, float& deg) const {
  if (!stereo_ || hist_l_.empty()) return false;
  // From a moment before it began (the onset is what the pair hears best),
  // over the first kBearingWindow seconds of it.
  const std::int64_t from = static_cast<std::int64_t>((at - 0.02) * kRate);
  const std::int64_t to = static_cast<std::int64_t>(std::min(end, at + kBearingWindow) * kRate);
  const std::int64_t a = std::max(from, stereo_from_), b = std::min(to, stereo_from_ + static_cast<std::int64_t>(hist_l_.size()));
  if (b - a < 32) return false;
  bool ok = false;
  deg = stereo_bearing(hist_l_.data() + (a - stereo_from_), hist_r_.data() + (a - stereo_from_), static_cast<size_t>(b - a), spacing_, ok);
  return ok;
}

void Ears::bear(Noise& nz) const {
  float deg = 0.f;
  if (!bear_span(nz.at, nz.end, deg)) return;
  nz.has_bearing = true;
  nz.bearing = deg;
}

void Ears::noise_chunk(float level, double at, double end) {
  // The background: a slow average of the loudness, not pulled up by the
  // noise itself (it follows only while nothing loud is on).
  const float bg = background_.load();
  const bool loud = level >= kNoiseFloor && level >= kNoiseRatio * std::max(bg, 0.005f);
  if (!loud) background_ = bg + 0.05f * (level - bg);
  if (loud && !in_noise_) {
    in_noise_ = true;
    noise_now_ = Noise{};
    noise_now_.at = at;
    noise_now_.level = std::min(1.f, level);
  }
  if (loud) loud_end_ = end;
  if (loud && in_noise_) {
    noise_now_.end = end;
    noise_now_.level = std::max(noise_now_.level, std::min(1.f, level));
  }
  if (!loud && in_noise_) {
    in_noise_ = false;
    bear(noise_now_);  // iteration 14: where it came from, with two channels
    std::lock_guard<std::mutex> lock(mutex_);
    noise_pending_.push_back(noise_now_);
  }
  // Pending noises settle once no phrase has come for them and the sound
  // has been quiet as long: while loud stretches keep coming, someone may be
  // in the middle of saying something.
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = noise_pending_.begin(); it != noise_pending_.end();) {
    if (!in_noise_ && end - std::max(it->end, loud_end_) >= kNoiseSettle) {
      noise_queue_.push_back(*it);
      noises_++;
      it = noise_pending_.erase(it);
    } else {
      ++it;
    }
  }
}

std::vector<Noise> Ears::take_noises() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Noise> out;
  out.swap(noise_queue_);
  return out;
}

void Ears::finish() {
  std::vector<Word> words;
  if (check_) {
    check_->flush(words);
    check_pending_.insert(check_pending_.end(), words.begin(), words.end());
    words.clear();
  }
  main_->flush(words);
  if (!words.empty()) finished(std::move(words), false);
  // The sound ended: a noise still on is over, and what is pending settles
  // now (no utterance is coming for it).
  if (in_noise_) bear(noise_now_);
  std::lock_guard<std::mutex> lock(mutex_);
  if (in_noise_) {
    in_noise_ = false;
    noise_pending_.push_back(noise_now_);
  }
  for (const auto& nz : noise_pending_) {
    noise_queue_.push_back(nz);
    noises_++;
  }
  noise_pending_.clear();
}

void Ears::finished(std::vector<Word> grammar, bool force_check) {
  // The free recognizer is kept in step: whatever it has pending ends here.
  if (check_ && force_check) {
    std::vector<Word> words;
    check_->flush(words);
    check_pending_.insert(check_pending_.end(), words.begin(), words.end());
  }
  const std::vector<Word>& chosen = free_words_ && check_ ? check_pending_ : grammar;
  if (std::getenv("TIFA_EARS_DEBUG")) {
    std::string g, c;
    for (const auto& w : grammar) g += w.text + "(" + std::to_string(w.start) + "-" + std::to_string(w.end) + ") ";
    for (const auto& w : check_pending_) c += w.text + "(" + std::to_string(w.conf) + " " + std::to_string(w.start) + "-" + std::to_string(w.end) + ") ";
    std::fprintf(stderr, "[utterance] grammar: %s| check: %s\n", g.c_str(), c.c_str());
  }
  Phrase p;
  p.words = chosen;
  p.text = phrase_text(chosen);
  if (free_words_) {
    // The words are a whole-language recognizer's: as sure as it says, on average.
    float sum = 0.f;
    int n = 0;
    for (const auto& w : chosen)
      if (!is_unk(w.text)) {
        sum += w.conf;
        n++;
      }
    p.conf = n > 0 ? sum / static_cast<float>(n) : 0.f;
  } else {
    p.conf = phrase_confidence(grammar, check_ ? &check_pending_ : nullptr);
  }
  // The calibration table (iteration 15): what the two recognizers agreed
  // on, made into the chance the phrase is right, from recordings.
  p.raw_conf = p.conf;
  if (calibrate_) {
    p.conf = std::max(0.f, std::min(1.f, calibrate_(p.raw_conf)));
    // A stop is never made less sure: a stop not meant costs nothing, a
    // stop missed could (the bar in core.h is what stands, not the table).
    if (tifa::canonical_word(p.text) == "stop") p.conf = std::max(p.conf, p.raw_conf);
  }
  p.check = phrase_text(check_pending_);
  const std::vector<Word> p_check_words = check_pending_;  // kept past the clearing below (iteration 15)
  for (const auto& w : chosen) {
    if (w.start < p.start || p.start == 0.0) p.start = w.start;
    p.end = std::max(p.end, w.end);
  }
  // Who spoke (iteration 15): with a stereo pair, which side the voice came
  // from, over the start of the phrase, as for a noise.
  {
    float deg = 0.f;
    if (bear_span(p.start, p.end, deg)) {
      p.has_bearing = true;
      p.bearing = deg;
    }
  }
  // Speech, not a noise (iteration 13): an utterance either recognizer ended
  // here, words she knows or not, claims every loud stretch it overlaps,
  // settled or not (the recognizers end an utterance a moment after the
  // sound, so a noise is held back kNoiseSettle seconds for them). A bang or
  // a clap ends no utterance at all: that is what makes it a noise.
  {
    double u0 = 1e18, u1 = -1.0;
    for (const auto& w : grammar) {
      u0 = std::min(u0, w.start);
      u1 = std::max(u1, w.end);
    }
    for (const auto& w : check_pending_) {
      u0 = std::min(u0, w.start);
      u1 = std::max(u1, w.end);
    }
    if (u1 >= 0.0) {
      std::lock_guard<std::mutex> lock(mutex_);
      auto overlaps = [&](const Noise& nz) { return nz.end >= u0 - kNoiseMargin && nz.at <= u1 + kNoiseMargin; };
      noise_pending_.erase(std::remove_if(noise_pending_.begin(), noise_pending_.end(), overlaps), noise_pending_.end());
      const size_t queued = noise_queue_.size();
      noise_queue_.erase(std::remove_if(noise_queue_.begin(), noise_queue_.end(), overlaps), noise_queue_.end());
      noises_ -= static_cast<int>(queued - noise_queue_.size());
      if (in_noise_ && noise_now_.at <= u1 + kNoiseMargin) in_noise_ = false;  // the one still on, too
    }
  }
  check_pending_.clear();
  if (p.text.empty()) return;  // nothing she knows, or nothing at all: not a phrase
  // A piece of a phrase of hers that means nothing by itself (iteration 14:
  // the grammar now has the words for naming a place, and the recognizer can
  // put out "the", "study" or "hey" alone from speech that was none of
  // hers): not a phrase. One of her phrases, alone or inside what was said
  // ("tifa come here"), a place named, or her name, is.
  if (!is_her_phrase(p.text)) {
    if (std::getenv("TIFA_EARS_DEBUG")) std::fprintf(stderr, "[utterance] \"%s\": a piece of a phrase, nothing by itself: not handed out\n", p.text.c_str());
    return;
  }
  // A junk utterance (iteration 15): many words of talk, little agreement on
  // the phrase of a word or two the grammar made of it. Let go, a stop excepted.
  if (!free_words_ && check_) {
    int known = 0, heard = 0;
    for (const auto& w : grammar) known += is_unk(w.text) ? 0 : 1;
    for (const auto& w : p_check_words) heard += is_unk(w.text) ? 0 : 1;
    if (heard >= kJunkWords && known <= 2 && p.conf < tifa::kHeardClearly && tifa::canonical_word(p.text) != "stop") {
      if (std::getenv("TIFA_EARS_DEBUG"))
        std::fprintf(stderr, "[utterance] \"%s\" (%.0f%%) out of %d words of talk: none of hers; let go\n", p.text.c_str(), p.conf * 100.f, heard);
      return;
    }
  }
  heard_++;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    last_text_ = p.text;
    queue_.push_back(p);
  }
  if (on_phrase_) on_phrase_(p);
}

std::string Ears::last_text() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return last_text_;
}

std::vector<Phrase> Ears::take_heard() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<Phrase> out;
  out.swap(queue_);
  return out;
}

void Ears::say(const std::string& text, float conf) {
  Phrase p;
  p.text = text;
  p.conf = p.raw_conf = std::max(0.f, std::min(1.f, conf));  // as given: a written word is not calibrated
  p.written = true;
  p.start = p.end = seconds_fed();
  Word w;
  w.text = text;
  w.conf = p.conf;
  p.words.push_back(w);
  heard_++;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    last_text_ = text;
    queue_.push_back(p);
  }
  if (on_phrase_) on_phrase_(p);
}

}  // namespace ears
}  // namespace tifa
