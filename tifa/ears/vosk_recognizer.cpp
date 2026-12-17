// tifa_ears (iteration 12): Vosk behind the recognizer interface. Compiled
// with TIFA_HAVE_VOSK when CMake finds libvosk; otherwise the factory says
// so and the ears run with sure words only (--say) or the tests' scripts.
#include "hearing.h"

#ifdef TIFA_HAVE_VOSK
#include <vosk_api.h>

#include "tifa/json_min.h"
#endif

namespace tifa {
namespace ears {

#ifdef TIFA_HAVE_VOSK

namespace {

class VoskEars : public Recognizer {
 public:
  // owns_model: this recognizer frees the model too (one model, one
  // recognizer). Over a shared model (vosk_recognizer_pair) it does not:
  // Vosk counts the recognizers that use a model and frees it with the last.
  VoskEars(VoskModel* model, VoskRecognizer* rec, bool grammar, bool owns_model = true)
      : model_(model), rec_(rec), grammar_(grammar), owns_model_(owns_model) {}
  ~VoskEars() override {
    vosk_recognizer_free(rec_);
    if (owns_model_) vosk_model_free(model_);
  }
  bool accept(const std::int16_t* samples, size_t n, std::vector<Word>& out) override {
    const int done = vosk_recognizer_accept_waveform_s(rec_, samples, static_cast<int>(n));
    if (done <= 0) return false;
    parse(vosk_recognizer_result(rec_), out);
    return true;
  }
  void flush(std::vector<Word>& out) override {
    out.clear();
    parse(vosk_recognizer_final_result(rec_), out);  // Vosk goes on listening after a final result
  }
  std::string name() const override { return grammar_ ? "Vosk (her words)" : "Vosk (the whole language)"; }

 private:
  // Vosk's result: {"result": [{"conf": 0.9, "start": 1.2, "end": 1.5, "word": "stop"}, ...], "text": "..."}.
  // Times are seconds into everything this recognizer has been fed: they
  // carry on from one utterance to the next.
  static void parse(const char* text, std::vector<Word>& out) {
    json::Value v;
    std::string err;
    if (!text || !json::Value::parse(text, v, err)) return;
    for (const auto& jw : v["result"].items()) {
      Word w;
      w.text = jw["word"].as_string();
      w.conf = static_cast<float>(jw["conf"].as_number(1.0));
      w.start = jw["start"].as_number();
      w.end = jw["end"].as_number();
      if (!w.text.empty()) out.push_back(w);
    }
  }
  VoskModel* model_;
  VoskRecognizer* rec_;
  bool grammar_;
  bool owns_model_;
};

}  // namespace

std::unique_ptr<Recognizer> vosk_recognizer(const std::string& model_dir, const std::string& grammar, std::string& err) {
  vosk_set_log_level(-1);
  VoskModel* model = vosk_model_new(model_dir.c_str());
  if (!model) {
    err = "cannot load the Vosk model in " + model_dir + " (a folder with am/, conf/, graph/ and ivector/ inside it)";
    return nullptr;
  }
  VoskRecognizer* rec = grammar.empty() ? vosk_recognizer_new(model, static_cast<float>(kRate)) : vosk_recognizer_new_grm(model, static_cast<float>(kRate), grammar.c_str());
  if (!rec) {
    vosk_model_free(model);
    err = "cannot make a Vosk recognizer";
    return nullptr;
  }
  vosk_recognizer_set_words(rec, 1);
  return std::unique_ptr<Recognizer>(new VoskEars(model, rec, !grammar.empty()));
}

bool vosk_recognizer_pair(const std::string& model_dir, const std::string& grammar, bool want_check,
                          std::unique_ptr<Recognizer>& main, std::unique_ptr<Recognizer>& check, std::string& err) {
  main.reset();
  check.reset();
  vosk_set_log_level(-1);
  VoskModel* model = vosk_model_new(model_dir.c_str());
  if (!model) {
    err = "cannot load the Vosk model in " + model_dir + " (a folder with am/, conf/, graph/ and ivector/ inside it)";
    return false;
  }
  VoskRecognizer* m = grammar.empty() ? vosk_recognizer_new(model, static_cast<float>(kRate)) : vosk_recognizer_new_grm(model, static_cast<float>(kRate), grammar.c_str());
  VoskRecognizer* c = want_check ? vosk_recognizer_new(model, static_cast<float>(kRate)) : nullptr;
  // Each recognizer holds the model now; ours is let go, so the model goes
  // with the last recognizer.
  vosk_model_free(model);
  if (!m || (want_check && !c)) {
    if (m) vosk_recognizer_free(m);
    if (c) vosk_recognizer_free(c);
    err = "cannot make a Vosk recognizer";
    return false;
  }
  vosk_recognizer_set_words(m, 1);
  main.reset(new VoskEars(model, m, !grammar.empty(), false));
  if (c) {
    vosk_recognizer_set_words(c, 1);
    check.reset(new VoskEars(model, c, false, false));
  }
  return true;
}

bool vosk_built_in() { return true; }

#else

std::unique_ptr<Recognizer> vosk_recognizer(const std::string&, const std::string&, std::string& err) {
  err = "Vosk is not built in: point CMake at it with -DVOSK_DIR=<folder with vosk_api.h and libvosk> and build again";
  return nullptr;
}

bool vosk_recognizer_pair(const std::string&, const std::string&, bool, std::unique_ptr<Recognizer>& main,
                          std::unique_ptr<Recognizer>& check, std::string& err) {
  main.reset();
  check.reset();
  err = "Vosk is not built in: point CMake at it with -DVOSK_DIR=<folder with vosk_api.h and libvosk> and build again";
  return false;
}

bool vosk_built_in() { return false; }

#endif

}  // namespace ears
}  // namespace tifa
