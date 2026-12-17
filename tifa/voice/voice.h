// tifa_voice (iteration 12): her voice, a program of its own. It is given
// lines to say and says them with Piper, an offline text-to-speech program
// (GPL-3.0, so it lives in a program of its own that the mind only talks to
// over a socket, and never inside the mind). What she says is built by the
// mind from templates read out of her state; the voice only reads it out.
// Called out loud (a warning she gives unasked), a line is said louder, and
// Piper is asked to say it a little faster (some voices take no notice).
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace tifa {
namespace voice {

struct Options {
  std::string piper;      // the piper program (piper.exe on Windows)
  std::string model;      // a voice: en_US-lessac-medium.onnx (its .json beside it)
  std::string out_dir;    // where the WAV files go (the current folder if empty)
  std::string player;     // a program to play a WAV with, if not the built-in way ("" on Windows: PlaySound)
  bool dry = false;       // make the WAV files but play nothing (tests, a machine with no speakers)
  float loud_gain = 1.8f; // how much louder a line called out is
  float loud_pace = 0.9f; // and Piper's length scale for it (below 1: faster, where the voice allows)
};

// The command that makes a WAV of the text, for the record and the tests
// (the text itself goes to Piper's standard input, never on the command line).
std::string piper_command(const Options& o, const std::string& wav_path, bool loud);

// Louder, with a soft limit so that nothing clips harshly: each sample is
// scaled, then eased toward full scale. True if anything was changed.
bool louder(std::vector<std::int16_t>& samples, float gain);

class Voice {
 public:
  explicit Voice(Options o) : o_(std::move(o)) {}
  // Say a line: make the WAV with Piper (louder if asked), then play it,
  // waiting until it is over. False with err if Piper or the player failed;
  // the WAV's path is in wav_path either way, when one was made.
  bool say(const std::string& text, bool loud, std::string& wav_path, std::string& err);
  // The two halves on their own.
  bool make_wav(const std::string& text, bool loud, std::string& wav_path, std::string& err);
  bool play(const std::string& wav_path, std::string& err);
  int lines_said() const { return said_.load(); }
  const Options& options() const { return o_; }
  // Whether Piper is there to be run (the program file exists).
  bool piper_present() const;

 private:
  Options o_;
  std::atomic<int> said_{0};
  int serial_ = 0;
};

}  // namespace voice
}  // namespace tifa
