// tifa_ears (iteration 12): sound in.
#include "audio.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <fcntl.h>
#include <io.h>
#endif

namespace tifa {
namespace ears {

namespace {

std::uint32_t u32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint16_t u16(const unsigned char* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }

void put32(std::vector<unsigned char>& v, std::uint32_t x) {
  for (int i = 0; i < 4; ++i) v.push_back(static_cast<unsigned char>((x >> (8 * i)) & 0xFF));
}
void put16(std::vector<unsigned char>& v, std::uint16_t x) {
  v.push_back(static_cast<unsigned char>(x & 0xFF));
  v.push_back(static_cast<unsigned char>((x >> 8) & 0xFF));
}

}  // namespace

bool read_wav(const std::string& path, Samples& out, std::string& err, int* rate_in, int* channels_in) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    err = "cannot open " + path;
    return false;
  }
  std::vector<unsigned char> bytes;
  unsigned char buf[65536];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
  std::fclose(f);
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
    err = path + " is not a WAV file";
    return false;
  }
  int rate = 0, channels = 0, bits = 0, format = 0;
  size_t at = 12;
  const unsigned char* data = nullptr;
  size_t data_len = 0;
  while (at + 8 <= bytes.size()) {
    const std::uint32_t len = u32(bytes.data() + at + 4);
    const unsigned char* body = bytes.data() + at + 8;
    const size_t have = bytes.size() - at - 8;
    if (std::memcmp(bytes.data() + at, "fmt ", 4) == 0 && len >= 16 && have >= 16) {
      format = u16(body);
      channels = u16(body + 2);
      rate = static_cast<int>(u32(body + 4));
      bits = u16(body + 14);
    } else if (std::memcmp(bytes.data() + at, "data", 4) == 0) {
      data = body;
      data_len = len < have ? len : have;
    }
    at += 8 + len + (len & 1);
  }
  if (!data || rate <= 0 || channels <= 0) {
    err = path + " has no sound in it that I can read";
    return false;
  }
  if ((format != 1 && format != 0xFFFE) || bits != 16) {
    err = path + " is not 16-bit PCM (give the ears a 16-bit WAV)";
    return false;
  }
  Samples raw(data_len / 2);
  for (size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<std::int16_t>(u16(data + 2 * i));
  if (rate_in) *rate_in = rate;
  if (channels_in) *channels_in = channels;
  out = to_mono_16k(raw, rate, channels);
  return true;
}

namespace {

Samples resample_16k(const Samples& mono, int rate) {
  if (rate == kRate || rate <= 0 || mono.size() < 2) return mono;
  const double step = static_cast<double>(rate) / kRate;
  Samples out;
  out.reserve(static_cast<size_t>(static_cast<double>(mono.size()) / step) + 1);
  for (double pos = 0.0; pos < static_cast<double>(mono.size() - 1); pos += step) {
    const size_t i = static_cast<size_t>(pos);
    const double frac = pos - static_cast<double>(i);
    out.push_back(static_cast<std::int16_t>(std::lround(mono[i] * (1.0 - frac) + mono[i + 1] * frac)));
  }
  return out;
}

}  // namespace

bool read_wav_stereo(const std::string& path, Samples& left, Samples& right, std::string& err) {
  // Read it raw (read_wav mixes the channels): channel 0 is the left.
  Samples mixed;
  int rate = 0, channels = 0;
  if (!read_wav(path, mixed, err, &rate, &channels)) return false;
  if (channels != 2) {
    err = path + " has " + std::to_string(channels) + " channel" + (channels == 1 ? "" : "s") + ", not two (a stereo pair)";
    return false;
  }
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    err = "cannot open " + path;
    return false;
  }
  std::vector<unsigned char> bytes;
  unsigned char buf[65536];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
  std::fclose(f);
  size_t at = 12;
  const unsigned char* data = nullptr;
  size_t data_len = 0;
  while (at + 8 <= bytes.size()) {
    const std::uint32_t len = u32(bytes.data() + at + 4);
    const size_t have = bytes.size() - at - 8;
    if (std::memcmp(bytes.data() + at, "data", 4) == 0) {
      data = bytes.data() + at + 8;
      data_len = len < have ? len : have;
    }
    at += 8 + len + (len & 1);
  }
  Samples l, r;
  for (size_t i = 0; data && i + 4 <= data_len; i += 4) {
    l.push_back(static_cast<std::int16_t>(u16(data + i)));
    r.push_back(static_cast<std::int16_t>(u16(data + i + 2)));
  }
  left = resample_16k(l, rate);
  right = resample_16k(r, rate);
  return true;
}

bool write_wav_stereo(const std::string& path, const Samples& left, const Samples& right, int rate, std::string& err) {
  const size_t frames = left.size() < right.size() ? left.size() : right.size();
  std::vector<unsigned char> v;
  v.insert(v.end(), {'R', 'I', 'F', 'F'});
  put32(v, static_cast<std::uint32_t>(36 + frames * 4));
  v.insert(v.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  put32(v, 16);
  put16(v, 1);
  put16(v, 2);
  put32(v, static_cast<std::uint32_t>(rate));
  put32(v, static_cast<std::uint32_t>(rate * 4));
  put16(v, 4);
  put16(v, 16);
  v.insert(v.end(), {'d', 'a', 't', 'a'});
  put32(v, static_cast<std::uint32_t>(frames * 4));
  for (size_t i = 0; i < frames; ++i) {
    put16(v, static_cast<std::uint16_t>(left[i]));
    put16(v, static_cast<std::uint16_t>(right[i]));
  }
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) {
    err = "cannot write " + path;
    return false;
  }
  const bool ok = std::fwrite(v.data(), 1, v.size(), f) == v.size();
  std::fclose(f);
  if (!ok) err = "could not write all of " + path;
  return ok;
}

bool write_wav(const std::string& path, const Samples& samples, int rate, std::string& err) {
  std::vector<unsigned char> v;
  v.insert(v.end(), {'R', 'I', 'F', 'F'});
  put32(v, static_cast<std::uint32_t>(36 + samples.size() * 2));
  v.insert(v.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  put32(v, 16);
  put16(v, 1);
  put16(v, 1);
  put32(v, static_cast<std::uint32_t>(rate));
  put32(v, static_cast<std::uint32_t>(rate * 2));
  put16(v, 2);
  put16(v, 16);
  v.insert(v.end(), {'d', 'a', 't', 'a'});
  put32(v, static_cast<std::uint32_t>(samples.size() * 2));
  for (std::int16_t s : samples) put16(v, static_cast<std::uint16_t>(s));
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) {
    err = "cannot write " + path;
    return false;
  }
  const bool ok = std::fwrite(v.data(), 1, v.size(), f) == v.size();
  std::fclose(f);
  if (!ok) err = "could not write all of " + path;
  return ok;
}

Samples to_mono_16k(const Samples& in, int rate, int channels) {
  if (channels < 1) channels = 1;
  Samples mono;
  mono.reserve(in.size() / static_cast<size_t>(channels));
  for (size_t i = 0; i + static_cast<size_t>(channels) <= in.size(); i += static_cast<size_t>(channels)) {
    int sum = 0;
    for (int c = 0; c < channels; ++c) sum += in[i + static_cast<size_t>(c)];
    mono.push_back(static_cast<std::int16_t>(sum / channels));
  }
  if (rate == kRate || rate <= 0 || mono.empty()) return mono;
  const double step = static_cast<double>(rate) / kRate;
  Samples out;
  out.reserve(static_cast<size_t>(static_cast<double>(mono.size()) / step) + 1);
  for (double pos = 0.0; pos < static_cast<double>(mono.size() - 1); pos += step) {
    const size_t i = static_cast<size_t>(pos);
    const double frac = pos - static_cast<double>(i);
    out.push_back(static_cast<std::int16_t>(std::lround(mono[i] * (1.0 - frac) + mono[i + 1] * frac)));
  }
  return out;
}

float loudness(const Samples& s) {
  if (s.empty()) return 0.f;
  double sum = 0.0;
  for (std::int16_t x : s) sum += static_cast<double>(x) * static_cast<double>(x);
  return static_cast<float>(std::sqrt(sum / static_cast<double>(s.size())) / 32768.0);
}

namespace {

class WavSource : public Source {
 public:
  WavSource(Samples s, bool paced, std::string path) : samples_(std::move(s)), paced_(paced), path_(std::move(path)) {}
  bool read(Samples& out) override {
    if (at_ >= samples_.size()) return false;
    const size_t n = samples_.size() - at_ < static_cast<size_t>(kChunk) ? samples_.size() - at_ : static_cast<size_t>(kChunk);
    out.assign(samples_.begin() + static_cast<std::ptrdiff_t>(at_), samples_.begin() + static_cast<std::ptrdiff_t>(at_ + n));
    at_ += n;
    if (paced_) std::this_thread::sleep_for(std::chrono::milliseconds(1000 * static_cast<long>(n) / kRate));
    return true;
  }
  bool live() const override { return paced_; }
  std::string name() const override { return "the file " + path_; }

 private:
  Samples samples_;
  size_t at_ = 0;
  bool paced_;
  std::string path_;
};

// Two channels kept apart (iteration 14).
class StereoWavSource : public Source {
 public:
  StereoWavSource(Samples l, Samples r, bool paced, std::string path) : l_(std::move(l)), r_(std::move(r)), paced_(paced), path_(std::move(path)) {}
  bool read(Samples& out) override {
    Samples l, r;
    if (!read2(l, r)) return false;
    out.resize(l.size());
    for (size_t i = 0; i < l.size(); ++i) out[i] = static_cast<std::int16_t>((static_cast<int>(l[i]) + static_cast<int>(r[i])) / 2);
    return true;
  }
  bool read2(Samples& left, Samples& right) override {
    const size_t len = l_.size() < r_.size() ? l_.size() : r_.size();
    if (at_ >= len) return false;
    const size_t n = len - at_ < static_cast<size_t>(kChunk) ? len - at_ : static_cast<size_t>(kChunk);
    left.assign(l_.begin() + static_cast<std::ptrdiff_t>(at_), l_.begin() + static_cast<std::ptrdiff_t>(at_ + n));
    right.assign(r_.begin() + static_cast<std::ptrdiff_t>(at_), r_.begin() + static_cast<std::ptrdiff_t>(at_ + n));
    at_ += n;
    if (paced_) std::this_thread::sleep_for(std::chrono::milliseconds(1000 * static_cast<long>(n) / kRate));
    return true;
  }
  bool stereo() const override { return true; }
  bool live() const override { return paced_; }
  std::string name() const override { return "the file " + path_ + " (two channels)"; }

 private:
  Samples l_, r_;
  size_t at_ = 0;
  bool paced_;
  std::string path_;
};

class StdinSource : public Source {
 public:
  explicit StdinSource(bool stereo) : stereo_(stereo) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
  }
  bool read(Samples& out) override {
    if (stereo_) {
      Samples l, r;
      if (!read2(l, r)) return false;
      out.resize(l.size());
      for (size_t i = 0; i < l.size(); ++i) out[i] = static_cast<std::int16_t>((static_cast<int>(l[i]) + static_cast<int>(r[i])) / 2);
      return true;
    }
    out.resize(static_cast<size_t>(kChunk));
    const size_t n = std::fread(out.data(), 2, out.size(), stdin);
    if (n == 0) return false;
    out.resize(n);
    return true;
  }
  bool read2(Samples& left, Samples& right) override {
    if (!stereo_) return Source::read2(left, right);
    Samples frames(static_cast<size_t>(kChunk) * 2);
    const size_t n = std::fread(frames.data(), 4, static_cast<size_t>(kChunk), stdin);
    if (n == 0) return false;
    left.resize(n);
    right.resize(n);
    for (size_t i = 0; i < n; ++i) {
      left[i] = frames[2 * i];
      right[i] = frames[2 * i + 1];
    }
    return true;
  }
  bool stereo() const override { return stereo_; }
  bool live() const override { return true; }
  std::string name() const override { return stereo_ ? "raw samples on stdin (two channels)" : "raw samples on stdin"; }

 private:
  bool stereo_;
};

#ifdef _WIN32
// The microphone through waveIn: a ring of buffers a tenth of a second each,
// handed back as they fill. No callback thread: the reader polls, which keeps
// everything on the ears' own thread.
class MicSource : public Source {
 public:
  explicit MicSource(bool stereo) : channels_(stereo ? 2 : 1) {}
  bool open(int device, std::string& err) {
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = static_cast<WORD>(channels_);
    fmt.nSamplesPerSec = kRate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = static_cast<WORD>(2 * channels_);
    fmt.nAvgBytesPerSec = kRate * 2 * static_cast<DWORD>(channels_);
    const UINT id = device < 0 ? WAVE_MAPPER : static_cast<UINT>(device);
    if (waveInOpen(&in_, id, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
      err = "cannot open the microphone (waveInOpen failed: is one plugged in, and allowed in Windows' microphone privacy settings?)";
      return false;
    }
    for (int i = 0; i < kBuffers; ++i) {
      bufs_[i].resize(static_cast<size_t>(kChunk) * static_cast<size_t>(channels_));
      WAVEHDR& h = hdrs_[i];
      std::memset(&h, 0, sizeof h);
      h.lpData = reinterpret_cast<LPSTR>(bufs_[i].data());
      h.dwBufferLength = static_cast<DWORD>(bufs_[i].size() * 2);
      waveInPrepareHeader(in_, &h, sizeof h);
      waveInAddBuffer(in_, &h, sizeof h);
    }
    waveInStart(in_);
    opened_ = true;
    return true;
  }
  ~MicSource() override {
    if (!opened_) return;
    waveInStop(in_);
    waveInReset(in_);
    for (int i = 0; i < kBuffers; ++i) waveInUnprepareHeader(in_, &hdrs_[i], sizeof hdrs_[i]);
    waveInClose(in_);
  }
  bool read(Samples& out) override {
    if (channels_ == 2) {
      Samples l, r;
      read2(l, r);
      out.resize(l.size());
      for (size_t i = 0; i < l.size(); ++i) out[i] = static_cast<std::int16_t>((static_cast<int>(l[i]) + static_cast<int>(r[i])) / 2);
      return true;
    }
    return next_buffer(out);
  }
  bool read2(Samples& left, Samples& right) override {
    if (channels_ != 2) return Source::read2(left, right);
    Samples frames;
    next_buffer(frames);
    const size_t n = frames.size() / 2;
    left.resize(n);
    right.resize(n);
    for (size_t i = 0; i < n; ++i) {
      left[i] = frames[2 * i];
      right[i] = frames[2 * i + 1];
    }
    return true;
  }
  bool stereo() const override { return channels_ == 2; }
  bool live() const override { return true; }
  std::string name() const override { return channels_ == 2 ? "the microphone (two channels)" : "the microphone"; }

 private:
  bool next_buffer(Samples& out) {
    for (;;) {
      WAVEHDR& h = hdrs_[next_];
      if (h.dwFlags & WHDR_DONE) {
        const size_t n = h.dwBytesRecorded / 2;
        out.assign(bufs_[next_].begin(), bufs_[next_].begin() + static_cast<std::ptrdiff_t>(n));
        h.dwFlags &= ~WHDR_DONE;
        h.dwBytesRecorded = 0;
        waveInAddBuffer(in_, &h, sizeof h);
        next_ = (next_ + 1) % kBuffers;
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  static constexpr int kBuffers = 8;
  int channels_ = 1;
  HWAVEIN in_ = nullptr;
  WAVEHDR hdrs_[kBuffers];
  Samples bufs_[kBuffers];
  int next_ = 0;
  bool opened_ = false;
};
#endif

}  // namespace

std::unique_ptr<Source> wav_source(const std::string& path, bool paced, std::string& err, bool stereo) {
  if (stereo) {
    Samples l, r;
    if (!read_wav_stereo(path, l, r, err)) return nullptr;
    return std::unique_ptr<Source>(new StereoWavSource(std::move(l), std::move(r), paced, path));
  }
  Samples s;
  if (!read_wav(path, s, err)) return nullptr;
  return std::unique_ptr<Source>(new WavSource(std::move(s), paced, path));
}

std::unique_ptr<Source> stdin_source(bool stereo) { return std::unique_ptr<Source>(new StdinSource(stereo)); }

std::unique_ptr<Source> mic_source(int device, std::string& err, bool stereo) {
#ifdef _WIN32
  std::unique_ptr<MicSource> m(new MicSource(stereo));
  if (!m->open(device, err)) return nullptr;
  return std::unique_ptr<Source>(m.release());
#else
  (void)device;
  err = std::string("the microphone is read through waveIn on Windows only; here, feed the ears with a recording tool: ") +
        (stereo ? "arecord -q -f S16_LE -r 16000 -c 2 | tifa_ears --stdin --stereo" : "arecord -q -f S16_LE -r 16000 -c 1 | tifa_ears --stdin");
  return nullptr;
#endif
}

}  // namespace ears
}  // namespace tifa
