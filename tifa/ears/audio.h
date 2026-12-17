// tifa_ears (iteration 12): sound in. Everything the ears hear is 16-bit
// samples at 16 kHz, one channel: what the recognizer wants. Sound comes from
// the microphone (Windows, through waveIn), from a WAV file (any 16-bit WAV
// is brought to 16 kHz mono), or as raw samples on stdin (so any recording
// tool can feed her, on any system).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tifa {
namespace ears {

constexpr int kRate = 16000;        // samples a second
constexpr int kChunk = kRate / 10;  // a tenth of a second at a time

using Samples = std::vector<std::int16_t>;

// A 16-bit WAV read whole and brought to 16 kHz mono (channels averaged, the
// rate changed by linear interpolation). rate_in and channels_in say what
// the file was. False with err for anything but a 16-bit PCM WAV.
bool read_wav(const std::string& path, Samples& out, std::string& err, int* rate_in = nullptr, int* channels_in = nullptr);
bool write_wav(const std::string& path, const Samples& samples, int rate, std::string& err);
Samples to_mono_16k(const Samples& in, int rate, int channels);
// Two channels (iteration 14): a stereo pair of microphones, left and right,
// each brought to 16 kHz. False with err for anything but a 16-bit PCM WAV
// with two channels.
bool read_wav_stereo(const std::string& path, Samples& left, Samples& right, std::string& err);
bool write_wav_stereo(const std::string& path, const Samples& left, const Samples& right, int rate, std::string& err);
// How loud a stretch of sound is, 0 to 1 (the root mean square over full scale).
float loudness(const Samples& s);

// A source of sound: up to a chunk a call, false when there is no more.
class Source {
 public:
  virtual ~Source() = default;
  virtual bool read(Samples& out) = 0;
  virtual bool live() const = 0;  // real time (a microphone), or as fast as it comes (a file)
  virtual std::string name() const = 0;
  // Two channels (iteration 14): a source that has them hands out left and
  // right as well, for where a noise came from. read() gives the two mixed;
  // a source with one channel gives it as both.
  virtual bool stereo() const { return false; }
  virtual bool read2(Samples& left, Samples& right) {
    if (!read(left)) return false;
    right = left;
    return true;
  }
};

// A WAV file, played at its own pace (paced) or as fast as it can be read.
// stereo: keep its two channels apart (a two-channel file only).
std::unique_ptr<Source> wav_source(const std::string& path, bool paced, std::string& err, bool stereo = false);
// Raw 16-bit little-endian samples at 16 kHz on stdin, one channel, or two
// interleaved (left first) with stereo: on Linux, say,
//   arecord -q -f S16_LE -r 16000 -c 1 | tifa_ears --stdin
//   arecord -q -f S16_LE -r 16000 -c 2 | tifa_ears --stdin --stereo
std::unique_ptr<Source> stdin_source(bool stereo = false);
// The microphone, on Windows (waveIn; device -1 is the default one), one
// channel, or a stereo pair with stereo. Elsewhere err says to use --stdin
// with a recording tool.
std::unique_ptr<Source> mic_source(int device, std::string& err, bool stereo = false);

}  // namespace ears
}  // namespace tifa
