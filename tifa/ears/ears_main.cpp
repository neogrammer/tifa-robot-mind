// tifa_ears (iteration 12): her ears, a program of its own, like her eyes.
// It listens to the microphone (or a WAV file, or raw sound on stdin), turns
// what it hears into her words with Vosk, and hands them to the body with
// how sure it is of each, over TCP (port 7779) as JSON lines:
//
//   body -> ears:  {"cmd":"heard"}
//   ears -> body:  {"heard":[{"word":"careful that is hot","conf":0.83,"t":12.4,"check":"careful that is hot"}],"fed":12.5}
//
// "word" is what the ears made of it, in her vocabulary (the mind maps it
// onto the word it knows, as it does with a typed one); "conf" how sure the
// ears are, 0 to 1 (two recognizers listen, one that knows only her words
// and one with the whole language that checks it; see hearing.h); "t" when
// it ended, seconds since the ears started; "check" what the free
// recognizer heard there. The body puts each into the observation's "heard"
// with the speaker's position and the conf. The mind acts on a word at 0.6
// or more, asks back below that, and takes a "stop" from 0.3.
//
// Other lines:  {"cmd":"status"}  how the ears are doing;  {"cmd":"grammar"}
// the phrases they listen for;  {"cmd":"say","word":"help","conf":0.9}  a
// word given in writing (a typed word, a test);  {"cmd":"ping"}.
//
//   tifa_ears [--port 7779] [--model DIR] [--mic [N] | --wav FILE | --stdin] [--fast] [--once]
//             [--no-check] [--free] [--quiet] [--stereo] [--mic-spacing 0.15] [--calibration FILE]
//   tifa_ears --write-stereo-test FILE
//   tifa_ears --calibrate DIR [--model DIR] [--calibration FILE]
//
// The confidence calibrated (iteration 15, calibration.h): the ears read a
// table from --calibration FILE, else TIFA_EARS_CALIBRATION, else
// tifa-ears-calibration.json in the model folder, and map how far the two
// recognizers agreed onto the chance the phrase is right, from recordings;
// without one, conf is the raw agreement, as before. --calibrate DIR hears
// every WAV in a folder named for what was said (as tools/make-ears-samples
// names them: stop.wav, tifa-come-here.wav; a .txt beside a WAV lists its
// phrases instead, one a line; a name that is none of her phrases means
// nothing of hers was said), prints how sure the ears were of each phrase
// against right or wrong, and writes the table where the ears will read it
// (the model folder, or --calibration FILE). Record your own voice in your
// own room, a few of each phrase, and the table says what 0.6 means there.
//
// Her name (iteration 14): the small model has no word "tifa", so the
// grammar has the words it hears her name as ("tiefer", "tivo", "shiva" and
// the rest, tifa::name_forms()) in its place, and they are written back as
// "tifa". --stereo (iteration 14): the sound has two channels, a stereo pair
// of microphones side by side (--mic-spacing metres apart, 0.15 unless said)
// with the left first: a stereo microphone, a two-channel WAV, or two
// channels interleaved on stdin. Each noise then comes with the angle off
// straight ahead it came from, + to her left: {"placed":false,"bearing":25,
// "relative":true,"front_back":true} (a pair cannot tell front from back).
// --write-stereo-test FILE writes two seconds of quiet with a clap from 40
// degrees to the left, to check the pair: tifa_ears --once --stereo --wav FILE.
//
// --model DIR is the Vosk model folder (or the TIFA_VOSK_MODEL environment
// variable): vosk-model-small-en-us-0.15, unzipped. --mic reads the
// microphone (Windows; N picks a device, the default one otherwise); --wav
// plays a file at its own pace (--fast: as fast as it reads) and --stdin
// takes raw 16-bit 16 kHz mono samples, so any recording tool can feed her.
// --once hears a WAV, prints what it made of it and exits: the way to check
// the model and the microphone recording. --no-check listens with her
// grammar alone (a phrase is sure unless mixed with unknown words); --free
// sends the whole-language recognizer's words instead (open vocabulary, its
// own confidences). Without Vosk built in (CMake's VOSK_DIR), the ears still
// serve: words given in writing only.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "calibration.h"
#include "hearing.h"
#include "net.h"
#include "server.h"

int main(int argc, char** argv) {
  int port = 7779, mic_device = -1;
  std::string model_dir, wav_path, source_kind, write_test, calibrate_dir, calibration_path;
  bool fast = false, once = false, no_check = false, free_words = false, quiet = false, stereo = false;
  float spacing = tifa::ears::kMicSpacing;
  if (const char* env = std::getenv("TIFA_VOSK_MODEL")) model_dir = env;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--model") == 0 && i + 1 < argc) model_dir = argv[++i];
    else if (std::strcmp(argv[i], "--wav") == 0 && i + 1 < argc) {
      wav_path = argv[++i];
      source_kind = "wav";
    } else if (std::strcmp(argv[i], "--stdin") == 0) source_kind = "stdin";
    else if (std::strcmp(argv[i], "--mic") == 0) {
      source_kind = "mic";
      if (i + 1 < argc && argv[i + 1][0] != '-') mic_device = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--fast") == 0) fast = true;
    else if (std::strcmp(argv[i], "--once") == 0) once = true;
    else if (std::strcmp(argv[i], "--no-check") == 0) no_check = true;
    else if (std::strcmp(argv[i], "--free") == 0) free_words = true;
    else if (std::strcmp(argv[i], "--quiet") == 0) quiet = true;
    else if (std::strcmp(argv[i], "--stereo") == 0) stereo = true;  // iteration 14
    else if (std::strcmp(argv[i], "--mic-spacing") == 0 && i + 1 < argc) spacing = static_cast<float>(std::atof(argv[++i]));
    else if (std::strcmp(argv[i], "--write-stereo-test") == 0 && i + 1 < argc) write_test = argv[++i];
    else if (std::strcmp(argv[i], "--calibrate") == 0 && i + 1 < argc) calibrate_dir = argv[++i];  // iteration 15
    else if (std::strcmp(argv[i], "--calibration") == 0 && i + 1 < argc) calibration_path = argv[++i];
    else {
      std::fprintf(stderr, "tifa_ears: I do not know the flag %s (see the top of ears/ears_main.cpp)\n", argv[i]);
      return 2;
    }
  }
  if (!write_test.empty()) {
    // Two seconds, quiet but for a clap at one second from 40 degrees to the
    // left: it reaches the left microphone first, by spacing * sin(40) / speed.
    const int n = 2 * tifa::ears::kRate;
    tifa::ears::Samples l(static_cast<size_t>(n), 0), r(static_cast<size_t>(n), 0);
    const double delay = spacing * std::sin(40.0 / 57.29577951308232) / tifa::ears::kSoundSpeed * tifa::ears::kRate;  // samples
    std::uint32_t seed = 12345u;
    for (int i = 0; i < n; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const double hiss = (static_cast<double>(seed >> 8) / 16777216.0 - 0.5) * 60.0;  // a little room noise
      l[static_cast<size_t>(i)] = static_cast<std::int16_t>(hiss);
      r[static_cast<size_t>(i)] = static_cast<std::int16_t>(-hiss);
    }
    auto clap = [&](double t) {  // a decaying burst at t seconds
      if (t < 0.0 || t > 0.15) return 0.0;
      return 21000.0 * std::exp(-t * 30.0) * std::sin(t * 2.0 * 3.14159265358979 * 900.0) * (1.0 + 0.5 * std::sin(t * 2.0 * 3.14159265358979 * 2300.0));
    };
    for (int i = 0; i < n; ++i) {
      const double t = static_cast<double>(i) / tifa::ears::kRate - 1.0;
      l[static_cast<size_t>(i)] = static_cast<std::int16_t>(l[static_cast<size_t>(i)] + clap(t));
      r[static_cast<size_t>(i)] = static_cast<std::int16_t>(r[static_cast<size_t>(i)] + clap(t - delay / tifa::ears::kRate));
    }
    std::string werr;
    if (!tifa::ears::write_wav_stereo(write_test, l, r, tifa::ears::kRate, werr)) {
      std::fprintf(stderr, "tifa_ears: %s\n", werr.c_str());
      return 1;
    }
    std::printf("tifa_ears: wrote %s: a clap from 40 degrees to the left, microphones %.2f m apart; check it with: tifa_ears --once --stereo --wav %s\n",
                write_test.c_str(), spacing, write_test.c_str());
    return 0;
  }
  if (source_kind.empty()) {
#ifdef _WIN32
    source_kind = "mic";
#else
    source_kind = "none";
#endif
  }
  if (once && source_kind != "wav") {
    std::fprintf(stderr, "tifa_ears: --once goes with --wav FILE\n");
    return 2;
  }

  // The recognizers.
  std::unique_ptr<tifa::ears::Recognizer> main_rec, check_rec;
  std::string err;
  if (!model_dir.empty()) {
    main_rec = tifa::ears::vosk_recognizer(model_dir, free_words ? std::string() : tifa::ears::grammar_json(), err);
    if (!main_rec) {
      std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
      return 1;
    }
    if (!no_check && !free_words) {
      check_rec = tifa::ears::vosk_recognizer(model_dir, std::string(), err);
      if (!check_rec) {
        std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
        return 1;
      }
    }
    if (free_words) {
      // The whole language is the main recognizer; nothing checks it.
      std::printf("tifa_ears: Vosk model %s, the whole language (--free)\n", model_dir.c_str());
    } else {
      std::printf("tifa_ears: Vosk model %s, her %zu phrases%s\n", model_dir.c_str(), tifa::ears::grammar_phrases().size() - 1,
                  no_check ? " (unchecked: --no-check)" : ", checked against the whole language");
    }
  } else {
    std::printf("tifa_ears: no model (--model DIR or TIFA_VOSK_MODEL): %s; only words given in writing are heard\n",
                tifa::ears::vosk_built_in() ? "listening is off" : "Vosk is not built in either");
    main_rec = tifa::ears::scripted_recognizer({});
  }
  // The calibration table (iteration 15): made from recordings, or read.
  if (calibration_path.empty()) calibration_path = tifa::ears::Calibration::default_path(model_dir);
  if (!calibrate_dir.empty()) {
    if (model_dir.empty() || free_words || no_check) {
      std::fprintf(stderr, "tifa_ears: --calibrate needs the model (--model DIR or TIFA_VOSK_MODEL) and both recognizers (no --free, no --no-check)\n");
      return 2;
    }
    auto hear = [&](const std::string& path) {
      std::vector<tifa::ears::Phrase> out;
      std::string herr;
      auto m = tifa::ears::vosk_recognizer(model_dir, tifa::ears::grammar_json(), herr);
      auto c = m ? tifa::ears::vosk_recognizer(model_dir, std::string(), herr) : nullptr;
      if (!m || !c) {
        std::fprintf(stderr, "tifa_ears: %s\n", herr.c_str());
        return out;
      }
      tifa::ears::Ears one(std::move(m), std::move(c));
      auto src = tifa::ears::wav_source(path, false, herr);
      if (!src) {
        std::fprintf(stderr, "tifa_ears: %s: %s\n", path.c_str(), herr.c_str());
        return out;
      }
      tifa::ears::Samples chunk;
      while (src->read(chunk)) one.feed(chunk);
      one.finish();
      return one.take_heard();
    };
    tifa::ears::CalibrationRun run;
    if (!tifa::ears::judge_recordings(calibrate_dir, hear, run, err)) {
      std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
      return 1;
    }
    for (const auto& line : run.report) std::printf("tifa_ears: %s\n", line.c_str());
    std::printf("tifa_ears: %d recordings: %d phrases right, %d wrong, %d missed\n", run.files, run.right, run.wrong, run.missed);
    const tifa::ears::Calibration table = tifa::ears::calibrate(run.samples);
    if (table.empty()) {
      std::printf("tifa_ears: too few phrases heard to make a table (two at least): nothing written; the ears stay uncalibrated\n");
      return 1;
    }
    std::printf("tifa_ears: the table (raw agreement to the chance the phrase is right):");
    for (const auto& pt : table.points) std::printf(" %.0f%%->%.0f%%", static_cast<double>(pt.first) * 100.0, static_cast<double>(pt.second) * 100.0);
    std::printf("\n");
    if (calibration_path.empty()) {
      std::fprintf(stderr, "tifa_ears: nowhere to write the table (no model folder): give --calibration FILE\n");
      return 1;
    }
    if (!table.save(calibration_path, err)) {
      std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
      return 1;
    }
    std::printf("tifa_ears: wrote %s: the ears read it at start (--calibration FILE or TIFA_EARS_CALIBRATION name another)\n", calibration_path.c_str());
    return 0;
  }
  tifa::ears::Ears ears(std::move(main_rec), std::move(check_rec), free_words);
  ears.set_mic_spacing(spacing);
  {
    tifa::ears::Calibration table;
    std::string cerr_;
    if (!calibration_path.empty() && table.load(calibration_path, cerr_)) {
      if (!table.empty()) {
        ears.set_calibration([table](float raw) { return table.apply(raw); });
        std::printf("tifa_ears: confidence calibrated by %s (%d recordings, %zu points)\n", calibration_path.c_str(), table.recordings, table.points.size());
      }
    } else if (!calibration_path.empty() && cerr_.find("cannot read") == std::string::npos) {
      std::fprintf(stderr, "tifa_ears: %s: the ears stay uncalibrated\n", cerr_.c_str());
    }
  }
  if (!quiet)
    ears.on_phrase([](const tifa::ears::Phrase& p) {
      char raw[48] = "", side[64] = "";
      if (p.raw_conf != p.conf) std::snprintf(raw, sizeof raw, ", %.0f%% before the table", static_cast<double>(p.raw_conf) * 100.0);
      if (p.has_bearing)  // who spoke, from the voice's direction (iteration 15)
        std::snprintf(side, sizeof side, "; from %.0f degrees to the %s (or behind)", static_cast<double>(std::fabs(p.bearing)), p.bearing >= 0.f ? "left" : "right");
      std::printf("tifa_ears: heard \"%s\" (%.0f%% sure%s%s%s%s) at %.1f s\n", p.text.c_str(), p.conf * 100.f, raw, p.check.empty() ? "" : "; the check heard: ",
                  p.check.c_str(), side, p.end);
      std::fflush(stdout);
    });

  // The sound.
  std::unique_ptr<tifa::ears::Source> source;
  if (source_kind == "wav") source = tifa::ears::wav_source(wav_path, !fast && !once, err, stereo);
  else if (source_kind == "stdin") source = tifa::ears::stdin_source(stereo);
  else if (source_kind == "mic") source = tifa::ears::mic_source(mic_device, err, stereo);
  if (!source && source_kind != "none") {
    std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
    return 1;
  }
  if (source) std::printf("tifa_ears: listening to %s\n", source->name().c_str());
  else std::printf("tifa_ears: no sound source (--mic on Windows, --wav FILE, or --stdin from a recording tool)\n");
  std::fflush(stdout);

  // Two channels (iteration 14): the pair's sound, with a bearing per noise.
  auto hear_all = [&]() {
    tifa::ears::Samples chunk, right;
    if (source->stereo())
      while (source->read2(chunk, right)) ears.feed2(chunk, right);
    else
      while (source->read(chunk)) ears.feed(chunk);
  };
  auto noise_words = [](const tifa::ears::Noise& nz) {
    if (!nz.has_bearing) return std::string();
    char b[96];
    std::snprintf(b, sizeof b, ", from %.0f degrees to the %s (or behind)", static_cast<double>(std::fabs(nz.bearing)), nz.bearing >= 0.f ? "left" : "right");
    return std::string(b);
  };
  if (once) {
    hear_all();
    ears.finish();
    for (const auto& nz : ears.take_noises())
      std::printf("tifa_ears: a noise at %.1f s, %.0f%% loud%s (no phrase in it)\n", nz.at, nz.level * 100.f, noise_words(nz).c_str());
    std::printf("tifa_ears: %d phrases and %d noises in %.1f seconds of sound\n", ears.phrases_heard(), ears.noises_heard(), ears.seconds_fed());
    return 0;
  }

  // The port first (Tifa on the Quest 2: with the port taken, by ears
  // already running, the listening thread was left running as main
  // returned, and the program aborted instead of saying why and exiting).
  if (!tifa::net::net_start(err)) {
    std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
    return 1;
  }
  int bound = 0;
  const tifa::net::sock_t ls = tifa::net::listen_on(port, bound, err);
  if (ls == tifa::net::kNoSocket) {
    std::fprintf(stderr, "tifa_ears: %s\n", err.c_str());
    return 1;
  }

  // Listening on its own thread; serving the body on this one.
  std::atomic<bool> sound_over{source == nullptr};
  std::thread listener;
  if (source)
    listener = std::thread([&]() {
      hear_all();
      ears.finish();
      sound_over = true;
      if (!quiet) std::printf("tifa_ears: the sound ended (%d phrases); still serving\n", ears.phrases_heard());
    });

  std::printf("tifa_ears: listening on port %d; waiting for a body\n", bound);
  std::fflush(stdout);
  auto status = [&]() {
    tifa::ears::Status st;
    st.source = source ? source->name() : std::string("none");
    st.model = model_dir;
    st.sound_over = sound_over.load();
    return st;
  };
  for (;;) {
    const tifa::net::sock_t s = tifa::net::accept_one(ls);
    if (s == tifa::net::kNoSocket) break;
    if (!quiet) std::printf("tifa_ears: a body connected\n");
    tifa::ears::serve(s, ears, status);
    tifa::net::close_socket(s);
    if (!quiet) std::printf("tifa_ears: the body hung up\n");
  }
  tifa::net::close_socket(ls);
  if (listener.joinable()) listener.join();
  return 0;
}
