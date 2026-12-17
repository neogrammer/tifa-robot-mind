// tifa_voice (iteration 12): her voice, a program of its own, like her eyes
// and her ears. The bridge (or anything else) sends it lines to say, over
// TCP (port 7780) as JSON lines, and it says them one after another with
// Piper, offline text to speech:
//
//   bridge -> voice:  {"say":"Jo, stop! The hot silver box is dangerous.","loud":true}
//
// Nothing comes back for a line to say (so the sender never waits on the
// speaking). Called out loud, a line is said louder (and Piper is asked to
// say it a little faster).
// Other lines:  {"cmd":"status"}  how many lines are waiting and said, and
// what was said last;  {"cmd":"stop"}  drop what is waiting;  {"cmd":"ping"}.
//
//   tifa_voice [--port 7780] [--piper PATH] [--voice FILE.onnx] [--out DIR] [--dry] [--player CMD]
//              [--speak "a line"] [--quiet]
//
// --piper is the Piper program (piper.exe; or the TIFA_PIPER environment
// variable) and --voice the voice model (TIFA_PIPER_VOICE), a .onnx file with
// its .json beside it. --out is where the WAV files go (the current folder
// otherwise; each line's file is overwritten after twenty). --dry makes the
// files and plays nothing. --player gives a program to play a WAV with (on
// Windows the built-in player is used; elsewhere aplay, paplay, ffplay or
// afplay, whichever is there). --speak says one line and exits: the way to
// check Piper and the voice.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "net.h"
#include "speaker.h"
#include "voice.h"

using tifa::voice::Line;

int main(int argc, char** argv) {
  int port = 7780;
  tifa::voice::Options o;
  std::string speak;
  bool quiet = false;
  if (const char* env = std::getenv("TIFA_PIPER")) o.piper = env;
  if (const char* env = std::getenv("TIFA_PIPER_VOICE")) o.model = env;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--piper") == 0 && i + 1 < argc) o.piper = argv[++i];
    else if (std::strcmp(argv[i], "--voice") == 0 && i + 1 < argc) o.model = argv[++i];
    else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) o.out_dir = argv[++i];
    else if (std::strcmp(argv[i], "--player") == 0 && i + 1 < argc) o.player = argv[++i];
    else if (std::strcmp(argv[i], "--speak") == 0 && i + 1 < argc) speak = argv[++i];
    else if (std::strcmp(argv[i], "--dry") == 0) o.dry = true;
    else if (std::strcmp(argv[i], "--quiet") == 0) quiet = true;
    else {
      std::fprintf(stderr, "tifa_voice: I do not know the flag %s (see the top of voice/voice_main.cpp)\n", argv[i]);
      return 2;
    }
  }
  if (o.piper.empty()) o.piper = "piper";
  tifa::voice::Voice voice(o);
  if (!voice.piper_present())
    std::printf("tifa_voice: Piper is not at \"%s\" (--piper PATH, or TIFA_PIPER); lines will be printed, not said\n", o.piper.c_str());
  else
    std::printf("tifa_voice: Piper at %s, voice %s%s\n", o.piper.c_str(), o.model.empty() ? "(none: --voice FILE.onnx)" : o.model.c_str(),
                o.dry ? " (dry: nothing is played)" : "");
  std::fflush(stdout);

  auto say_now = [&](const Line& l) {
    std::string wav, err;
    if (!voice.piper_present() || o.model.empty()) {
      std::printf("tifa_voice: (not said) %s\"%s\"\n", l.loud ? "LOUD " : "", l.text.c_str());
      std::fflush(stdout);
      return;
    }
    if (!quiet) {
      std::printf("tifa_voice: %s\"%s\"\n", l.loud ? "LOUD " : "", l.text.c_str());
      std::fflush(stdout);
    }
    if (!voice.say(l.text, l.loud, wav, err)) {
      std::fprintf(stderr, "tifa_voice: %s\n", err.c_str());
    }
  };
  if (!speak.empty()) {
    say_now(Line{speak, false});
    return voice.lines_said() > 0 ? 0 : 1;
  }

  // Lines wait in a queue; one thread says them in order.
  tifa::voice::Speaker speaker(say_now);
  std::string err;
  if (!tifa::net::net_start(err)) {
    std::fprintf(stderr, "tifa_voice: %s\n", err.c_str());
    return 1;
  }
  int bound = 0;
  const tifa::net::sock_t ls = tifa::net::listen_on(port, bound, err);
  if (ls == tifa::net::kNoSocket) {
    std::fprintf(stderr, "tifa_voice: %s\n", err.c_str());
    return 1;
  }
  std::printf("tifa_voice: listening on port %d; waiting for lines to say\n", bound);
  std::fflush(stdout);
  for (;;) {
    const tifa::net::sock_t s = tifa::net::accept_one(ls);
    if (s == tifa::net::kNoSocket) break;
    if (!quiet) std::printf("tifa_voice: connected\n");
    tifa::voice::serve(s, speaker, voice.piper_present(), o.model);
    tifa::net::close_socket(s);
    if (!quiet) std::printf("tifa_voice: hung up\n");
  }
  tifa::net::close_socket(ls);
  return 0;
}
