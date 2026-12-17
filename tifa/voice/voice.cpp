// tifa_voice (iteration 12): lines said with Piper.
#include "voice.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../ears/audio.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#define POPEN _popen
#define PCLOSE _pclose
#else
#include <sys/stat.h>
#define POPEN popen
#define PCLOSE pclose
#endif

namespace tifa {
namespace voice {

namespace {

std::string quoted(const std::string& s) { return "\"" + s + "\""; }

bool file_exists(const std::string& path) {
  if (path.empty()) return false;
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::fclose(f);
  return true;
}

std::string join_path(const std::string& dir, const std::string& name) {
  if (dir.empty()) return name;
  const char last = dir.back();
  return dir + (last == '/' || last == '\\' ? "" : "/") + name;
}

}  // namespace

std::string piper_command(const Options& o, const std::string& wav_path, bool loud) {
  std::string cmd = quoted(o.piper) + " --model " + quoted(o.model) + " --output_file " + quoted(wav_path);
  if (loud && o.loud_pace > 0.f && std::fabs(o.loud_pace - 1.f) > 1e-3f) {
    char buf[32];
    std::snprintf(buf, sizeof buf, " --length_scale %.2f", static_cast<double>(o.loud_pace));
    cmd += buf;
  }
#ifdef _WIN32
  // cmd.exe drops the outer quotes of a command that starts with one: a
  // second pair keeps the program's own path whole.
  cmd = "\"" + cmd + "\"";
#endif
  return cmd;
}

bool louder(std::vector<std::int16_t>& samples, float gain) {
  if (gain <= 1.f + 1e-4f) return false;
  for (auto& s : samples) {
    const float x = static_cast<float>(s) / 32768.f * gain;
    // A soft limit: linear to 0.7 of full scale, eased above it, never past 1.
    const float a = std::fabs(x);
    const float y = a <= 0.7f ? a : 0.7f + 0.3f * std::tanh((a - 0.7f) / 0.3f);
    s = static_cast<std::int16_t>(std::lround((x < 0.f ? -y : y) * 32767.f));
  }
  return true;
}

bool Voice::piper_present() const { return file_exists(o_.piper); }

bool Voice::make_wav(const std::string& text, bool loud, std::string& wav_path, std::string& err) {
  wav_path = join_path(o_.out_dir, "tifa-says-" + std::to_string(++serial_ % 20) + ".wav");
  if (!file_exists(o_.piper)) {
    err = "Piper is not at " + o_.piper + " (--piper gives where it is)";
    return false;
  }
  if (!file_exists(o_.model)) {
    err = "the voice " + o_.model + " is not there (--voice gives the .onnx file; its .json must be beside it)";
    return false;
  }
  std::remove(wav_path.c_str());
  const std::string cmd = piper_command(o_, wav_path, loud);
  std::FILE* p = POPEN(cmd.c_str(), "w");
  if (!p) {
    err = "could not run Piper: " + cmd;
    return false;
  }
  // One line of text, so Piper makes one file of it.
  std::string line = text;
  for (auto& c : line)
    if (c == '\n' || c == '\r') c = ' ';
  std::fputs((line + "\n").c_str(), p);
  const int rc = PCLOSE(p);
  if (!file_exists(wav_path)) {
    err = "Piper made no sound (exit " + std::to_string(rc) + "): " + cmd;
    return false;
  }
  if (loud && o_.loud_gain > 1.f) {
    // Louder: the file is read (the ears' reader brings it to 16 kHz mono,
    // which keeps the pitch and the length), scaled, and written back.
    ears::Samples s;
    std::string werr;
    if (ears::read_wav(wav_path, s, werr)) {
      louder(s, o_.loud_gain);
      ears::write_wav(wav_path, s, ears::kRate, werr);
    }
  }
  return true;
}

bool Voice::play(const std::string& wav_path, std::string& err) {
  if (o_.dry) return true;
#ifdef _WIN32
  if (o_.player.empty()) {
    if (!PlaySoundA(wav_path.c_str(), nullptr, SND_FILENAME | SND_SYNC | SND_NODEFAULT)) {
      err = "Windows could not play " + wav_path;
      return false;
    }
    return true;
  }
#endif
  std::string player = o_.player;
  if (player.empty()) {
    // The usual players, whichever is there.
    for (const char* cand : {"aplay -q", "paplay", "ffplay -nodisp -autoexit -loglevel quiet", "afplay"}) {
      std::string probe = cand;
      probe = probe.substr(0, probe.find(' '));
      if (std::system(("command -v " + probe + " >/dev/null 2>&1").c_str()) == 0) {
        player = cand;
        break;
      }
    }
    if (player.empty()) {
      err = "no program to play sound with (aplay, paplay, ffplay or afplay): give one with --player, or hear the WAV files in " +
            (o_.out_dir.empty() ? std::string("this folder") : o_.out_dir);
      return false;
    }
  }
  const int rc = std::system((player + " " + quoted(wav_path)).c_str());
  if (rc != 0) {
    err = player + " could not play " + wav_path;
    return false;
  }
  return true;
}

bool Voice::say(const std::string& text, bool loud, std::string& wav_path, std::string& err) {
  if (!make_wav(text, loud, wav_path, err)) return false;
  said_++;
  return play(wav_path, err);
}

}  // namespace voice
}  // namespace tifa
