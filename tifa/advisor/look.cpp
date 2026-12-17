// T.I.F.A.: her eyes' matcher inside her own head (look.h). The Pi's tifa_eyes.py, step for step.
#include "look.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>

#include "ort_min.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace tifa {
namespace look {

namespace {

// The model's own mean and deviation (preprocessor_config.json beside it: CLIP's).
const float kMean[3] = {0.48145466f, 0.4578275f, 0.40821073f};
const float kDeviation[3] = {0.26862954f, 0.26130258f, 0.27577711f};

// ---- Pillow's resampling (libImaging/Resample.c), for an 8 bit picture.
constexpr int kPrecisionBits = 32 - 8 - 2;

inline double bicubic(double x) {
  const double a = -0.5;
  if (x < 0.0) x = -x;
  if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
  if (x < 2.0) return (((x - 5) * x + 8) * x - 4) * a;
  return 0.0;
}

// For each place along the new length: which of the old places it is made from (bounds: the first, and how many)
// and how much of each (kk, in fixed point). Returns how many coefficients a place has room for.
int coefficients(int in_size, int out_size, std::vector<int>& bounds, std::vector<std::int32_t>& kk) {
  const double scale = static_cast<double>(static_cast<float>(in_size) - 0.f) / out_size;
  const double filterscale = scale < 1.0 ? 1.0 : scale;
  const double support = 2.0 * filterscale;  // the bicubic filter reaches 2 each way
  const int ksize = static_cast<int>(std::ceil(support)) * 2 + 1;
  std::vector<double> pre(static_cast<std::size_t>(out_size) * static_cast<std::size_t>(ksize));
  bounds.assign(static_cast<std::size_t>(out_size) * 2u, 0);
  for (int xx = 0; xx < out_size; ++xx) {
    const double center = 0.0 + (xx + 0.5) * scale;
    double ww = 0.0;
    const double ss = 1.0 / filterscale;
    int xmin = static_cast<int>(center - support + 0.5);
    if (xmin < 0) xmin = 0;
    int xmax = static_cast<int>(center + support + 0.5);
    if (xmax > in_size) xmax = in_size;
    xmax -= xmin;
    double* k = &pre[static_cast<std::size_t>(xx) * static_cast<std::size_t>(ksize)];
    int x = 0;
    for (x = 0; x < xmax; ++x) {
      const double w = bicubic((x + xmin - center + 0.5) * ss);
      k[x] = w;
      ww += w;
    }
    for (x = 0; x < xmax; ++x)
      if (ww != 0.0) k[x] /= ww;
    for (; x < ksize; ++x) k[x] = 0;
    bounds[static_cast<std::size_t>(xx) * 2u] = xmin;
    bounds[static_cast<std::size_t>(xx) * 2u + 1u] = xmax;
  }
  kk.resize(pre.size());
  for (std::size_t i = 0; i < pre.size(); ++i)
    kk[i] = pre[i] < 0 ? static_cast<std::int32_t>(-0.5 + pre[i] * (1 << kPrecisionBits)) : static_cast<std::int32_t>(0.5 + pre[i] * (1 << kPrecisionBits));
  return ksize;
}

inline std::uint8_t clip8(std::int32_t v) {
  v >>= kPrecisionBits;
  return static_cast<std::uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// ---- The onnxruntime library, opened by name.
void* open_library(const std::string& name) {
#if defined(_WIN32)
  return static_cast<void*>(LoadLibraryA(name.c_str()));
#else
  return dlopen(name.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}
void* symbol_of(void* library, const char* name) {
#if defined(_WIN32)
  return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
  return dlsym(library, name);
#endif
}
std::string library_error() {
#if defined(_WIN32)
  return "error " + std::to_string(static_cast<unsigned long>(GetLastError()));
#else
  const char* e = dlerror();
  return e != nullptr ? std::string(e) : std::string("no reason given");
#endif
}

}  // namespace

Rgb to_rgb(const std::uint8_t* pixels, int width, int height, int channels, bool bottom_up) {
  Rgb out;
  if (pixels == nullptr || width <= 0 || height <= 0 || width > 8192 || height > 8192 || (channels != 3 && channels != 4)) return out;
  out.w = width;
  out.h = height;
  out.px.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3u);
  for (int y = 0; y < height; ++y) {
    const std::uint8_t* row = pixels + static_cast<std::size_t>(bottom_up ? height - 1 - y : y) * static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
    std::uint8_t* to = &out.px[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 3u];
    for (int x = 0; x < width; ++x) {
      to[0] = row[0];
      to[1] = row[1];
      to[2] = row[2];
      to += 3;
      row += channels;
    }
  }
  return out;
}

void border_colour(const Rgb& im, std::uint8_t out[3]) {
  out[0] = out[1] = out[2] = 0;
  if (im.empty()) return;
  // Top row, bottom row, left column, right column (the corners twice, as numpy's concatenate has them): always an
  // even count, so the median is the mean of the two middle values, cut to a whole number.
  std::vector<std::uint8_t> edge;
  edge.reserve(static_cast<std::size_t>(2 * im.w + 2 * im.h));
  for (int c = 0; c < 3; ++c) {
    edge.clear();
    auto at = [&](int x, int y) { return im.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(im.w) + static_cast<std::size_t>(x)) * 3u + static_cast<std::size_t>(c)]; };
    for (int x = 0; x < im.w; ++x) edge.push_back(at(x, 0));
    for (int x = 0; x < im.w; ++x) edge.push_back(at(x, im.h - 1));
    for (int y = 0; y < im.h; ++y) edge.push_back(at(0, y));
    for (int y = 0; y < im.h; ++y) edge.push_back(at(im.w - 1, y));
    std::sort(edge.begin(), edge.end());
    const std::size_t n = edge.size();
    out[c] = static_cast<std::uint8_t>((static_cast<int>(edge[n / 2 - 1]) + static_cast<int>(edge[n / 2])) / 2);
  }
}

Rgb pad_square(const Rgb& im) {
  Rgb out;
  if (im.empty()) return out;
  const int side = (std::max)(im.w, im.h);
  std::uint8_t colour[3];
  border_colour(im, colour);
  out.w = out.h = side;
  out.px.resize(static_cast<std::size_t>(side) * static_cast<std::size_t>(side) * 3u);
  for (std::size_t i = 0; i < out.px.size(); i += 3) {
    out.px[i] = colour[0];
    out.px[i + 1] = colour[1];
    out.px[i + 2] = colour[2];
  }
  const int ox = (side - im.w) / 2, oy = (side - im.h) / 2;
  for (int y = 0; y < im.h; ++y)
    std::memcpy(&out.px[(static_cast<std::size_t>(y + oy) * static_cast<std::size_t>(side) + static_cast<std::size_t>(ox)) * 3u],
                &im.px[static_cast<std::size_t>(y) * static_cast<std::size_t>(im.w) * 3u], static_cast<std::size_t>(im.w) * 3u);
  return out;
}

Rgb resize_bicubic(const Rgb& im, int out_w, int out_h) {
  Rgb out;
  if (im.empty() || out_w <= 0 || out_h <= 0) return out;
  if (out_w == im.w && out_h == im.h) return im;
  const bool across = out_w != im.w, down = out_h != im.h;
  std::vector<int> bounds_h, bounds_v;
  std::vector<std::int32_t> kk_h, kk_v;
  const int ksize_h = coefficients(im.w, out_w, bounds_h, kk_h);
  const int ksize_v = coefficients(im.h, out_h, bounds_v, kk_v);
  // The rows of the picture the downward pass will use.
  const int first = bounds_v[0];
  const int last = bounds_v[static_cast<std::size_t>(out_h) * 2u - 2u] + bounds_v[static_cast<std::size_t>(out_h) * 2u - 1u];
  const Rgb* from = &im;
  Rgb mid;
  if (across) {
    for (int i = 0; i < out_h; ++i) bounds_v[static_cast<std::size_t>(i) * 2u] -= first;
    mid.w = out_w;
    mid.h = last - first;
    mid.px.resize(static_cast<std::size_t>(mid.w) * static_cast<std::size_t>(mid.h) * 3u);
    for (int yy = 0; yy < mid.h; ++yy) {
      const std::uint8_t* row = &im.px[static_cast<std::size_t>(yy + first) * static_cast<std::size_t>(im.w) * 3u];
      std::uint8_t* to = &mid.px[static_cast<std::size_t>(yy) * static_cast<std::size_t>(mid.w) * 3u];
      for (int xx = 0; xx < out_w; ++xx) {
        const int xmin = bounds_h[static_cast<std::size_t>(xx) * 2u], xmax = bounds_h[static_cast<std::size_t>(xx) * 2u + 1u];
        const std::int32_t* k = &kk_h[static_cast<std::size_t>(xx) * static_cast<std::size_t>(ksize_h)];
        std::int32_t s0 = 1 << (kPrecisionBits - 1), s1 = s0, s2 = s0;
        for (int x = 0; x < xmax; ++x) {
          const std::uint8_t* p = row + static_cast<std::size_t>(x + xmin) * 3u;
          s0 += static_cast<std::int32_t>(p[0]) * k[x];
          s1 += static_cast<std::int32_t>(p[1]) * k[x];
          s2 += static_cast<std::int32_t>(p[2]) * k[x];
        }
        to[0] = clip8(s0);
        to[1] = clip8(s1);
        to[2] = clip8(s2);
        to += 3;
      }
    }
    from = &mid;
  }
  if (!down) return mid;
  out.w = from->w;
  out.h = out_h;
  out.px.resize(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 3u);
  for (int yy = 0; yy < out_h; ++yy) {
    const int ymin = bounds_v[static_cast<std::size_t>(yy) * 2u], ymax = bounds_v[static_cast<std::size_t>(yy) * 2u + 1u];
    const std::int32_t* k = &kk_v[static_cast<std::size_t>(yy) * static_cast<std::size_t>(ksize_v)];
    std::uint8_t* to = &out.px[static_cast<std::size_t>(yy) * static_cast<std::size_t>(out.w) * 3u];
    for (int xx = 0; xx < out.w; ++xx) {
      std::int32_t s0 = 1 << (kPrecisionBits - 1), s1 = s0, s2 = s0;
      for (int y = 0; y < ymax; ++y) {
        const std::uint8_t* p = &from->px[(static_cast<std::size_t>(y + ymin) * static_cast<std::size_t>(from->w) + static_cast<std::size_t>(xx)) * 3u];
        s0 += static_cast<std::int32_t>(p[0]) * k[y];
        s1 += static_cast<std::int32_t>(p[1]) * k[y];
        s2 += static_cast<std::int32_t>(p[2]) * k[y];
      }
      to[0] = clip8(s0);
      to[1] = clip8(s1);
      to[2] = clip8(s2);
      to += 3;
    }
  }
  return out;
}

std::vector<float> to_input(const Rgb& im) {
  std::vector<float> out;
  if (im.empty()) return out;
  const std::size_t n = static_cast<std::size_t>(im.w) * static_cast<std::size_t>(im.h);
  out.resize(n * 3u);
  for (std::size_t i = 0; i < n; ++i)
    for (std::size_t c = 0; c < 3; ++c) out[c * n + i] = (static_cast<float>(im.px[i * 3u + c]) / 255.0f - kMean[c]) / kDeviation[c];
  return out;
}

std::vector<float> prepare(const Rgb& im) { return to_input(resize_bicubic(pad_square(im), kSize, kSize)); }

bool read_npy(const std::string& path, int& rows, int& cols, std::vector<float>& values, std::string& err) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    err = "cannot read " + path;
    return false;
  }
  unsigned char head[10];
  f.read(reinterpret_cast<char*>(head), 10);
  if (!f || std::memcmp(head, "\x93NUMPY", 6) != 0) {
    err = path + " is not a numpy file";
    return false;
  }
  std::size_t header_len = 0;
  if (head[6] == 1) {
    header_len = static_cast<std::size_t>(head[8]) | (static_cast<std::size_t>(head[9]) << 8);
  } else if (head[6] == 2 || head[6] == 3) {
    unsigned char more[2];
    f.read(reinterpret_cast<char*>(more), 2);
    header_len = static_cast<std::size_t>(head[8]) | (static_cast<std::size_t>(head[9]) << 8) | (static_cast<std::size_t>(more[0]) << 16) | (static_cast<std::size_t>(more[1]) << 24);
  } else {
    err = path + ": a numpy file of a version I do not know";
    return false;
  }
  if (!f || header_len == 0 || header_len > 65536) {
    err = path + ": its header is not one I can read";
    return false;
  }
  std::string header(header_len, '\0');
  f.read(&header[0], static_cast<std::streamsize>(header_len));
  if (!f) {
    err = path + " is cut short";
    return false;
  }
  if (header.find("'<f4'") == std::string::npos || header.find("'fortran_order': False") == std::string::npos) {
    err = path + ": not little-endian float32 in C order (" + header.substr(0, 80) + ")";
    return false;
  }
  const std::size_t shape = header.find("'shape': (");
  long r = 0, c = 0;
  if (shape == std::string::npos || std::sscanf(header.c_str() + shape + 10, "%ld, %ld", &r, &c) != 2 || r <= 0 || c <= 0 || r > 100000 || c > 100000) {
    err = path + ": not a table of rows and columns (" + header.substr(0, 80) + ")";
    return false;
  }
  values.resize(static_cast<std::size_t>(r) * static_cast<std::size_t>(c));
  f.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(float)));
  if (!f) {
    err = path + " is cut short";
    return false;
  }
  rows = static_cast<int>(r);
  cols = static_cast<int>(c);
  return true;
}

bool read_names(const std::string& names_txt, const std::string& vectors_npy, Names& out, std::string& err) {
  out = Names{};
  std::ifstream f(names_txt);
  if (!f) {
    err = "cannot read " + names_txt;
    return false;
  }
  std::string line;
  while (std::getline(f, line)) {
    const char* ws = " \t\r\n";
    const std::size_t a = line.find_first_not_of(ws);
    if (a == std::string::npos) continue;
    const std::size_t b = line.find_last_not_of(ws);
    out.names.push_back(line.substr(a, b - a + 1));
  }
  int rows = 0, cols = 0;
  if (!read_npy(vectors_npy, rows, cols, out.vectors, err)) return false;
  if (out.names.empty() || rows != static_cast<int>(out.names.size())) {
    err = std::to_string(out.names.size()) + " names in " + names_txt + ", " + std::to_string(rows) + " vectors in " + vectors_npy + ": they do not belong together";
    return false;
  }
  out.width = cols;
  return true;
}

Answer vote(const Names& names, const std::vector<float>& embedding) {
  Answer a;
  const std::size_t n = names.names.size(), w = static_cast<std::size_t>(names.width);
  if (n == 0 || w == 0 || embedding.size() != w || names.vectors.size() != n * w) return a;
  double len = 0.0;
  for (const float v : embedding) len += static_cast<double>(v) * static_cast<double>(v);
  len = std::sqrt(len);
  if (!(len > 0.0)) return a;
  std::vector<double> z(n);
  double most = -1e30;
  for (std::size_t i = 0; i < n; ++i) {
    double dot = 0.0;
    const float* row = &names.vectors[i * w];
    for (std::size_t k = 0; k < w; ++k) dot += static_cast<double>(row[k]) * static_cast<double>(embedding[k]);
    z[i] = 100.0 * dot / len;
    most = (std::max)(most, z[i]);
  }
  double total = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    z[i] = std::exp(z[i] - most);
    total += z[i];
  }
  std::vector<std::size_t> order(n);
  for (std::size_t i = 0; i < n; ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return z[x] > z[y]; });
  for (std::size_t k = 0; k < (std::min)(n, static_cast<std::size_t>(3)); ++k) a.top.emplace_back(names.names[order[k]], static_cast<float>(z[order[k]] / total));
  a.name = a.top[0].first;
  a.sure = a.top[0].second;
  return a;
}

struct Matcher::Impl {
  std::mutex lock;
  void* library = nullptr;
  const ort::Api* api = nullptr;
  ort::Env* env = nullptr;
  ort::Session* session = nullptr;
  ort::MemoryInfo* memory = nullptr;
  std::string input, output, version;
  Names names;
  int looks = 0;

  // A status as a reason; freed.
  std::string reason(ort::Status* s) const {
    if (s == nullptr) return std::string();
    const char* m = ort::at<ort::GetErrorMessageFn>(api, ort::kGetErrorMessage)(s);
    std::string text = m != nullptr ? m : "no reason given";
    ort::at<ort::ReleaseFn<ort::Status>>(api, ort::kReleaseStatus)(s);
    return text.empty() ? std::string("no reason given") : text;
  }
  void close() {
    if (api != nullptr) {
      if (memory != nullptr) ort::at<ort::ReleaseFn<ort::MemoryInfo>>(api, ort::kReleaseMemoryInfo)(memory);
      if (session != nullptr) ort::at<ort::ReleaseFn<ort::Session>>(api, ort::kReleaseSession)(session);
      if (env != nullptr) ort::at<ort::ReleaseFn<ort::Env>>(api, ort::kReleaseEnv)(env);
    }
    memory = nullptr;
    session = nullptr;
    env = nullptr;
    api = nullptr;
    // The library stays open: onnxruntime keeps threads and tables of its own, and unloading it under them is not
    // safe on every platform. (Opened again, the same library is handed back.)
    library = nullptr;
    input.clear();
    output.clear();
    names = Names{};
  }
  bool embed(const std::vector<float>& in, std::vector<float>& out, std::string& err) {
    if (session == nullptr) {
      err = "her eyes' matcher is not open";
      return false;
    }
    if (in.size() != static_cast<std::size_t>(3 * kSize * kSize)) {
      err = "not a picture made ready for the model";
      return false;
    }
    const std::int64_t shape[4] = {1, 3, kSize, kSize};
    ort::Value* given = nullptr;
    std::string why = reason(ort::at<ort::CreateTensorWithDataFn>(api, ort::kCreateTensorWithDataAsOrtValue)(
        memory, const_cast<float*>(in.data()), in.size() * sizeof(float), shape, 4, ort::kTensorFloat, &given));
    if (!why.empty() || given == nullptr) {
      err = "the picture could not be handed to the model: " + why;
      return false;
    }
    const char* in_names[1] = {input.c_str()};
    const char* out_names[1] = {output.c_str()};
    const ort::Value* ins[1] = {given};
    ort::Value* outs[1] = {nullptr};
    why = reason(ort::at<ort::RunFn>(api, ort::kRun)(session, nullptr, in_names, ins, 1, out_names, 1, outs));
    const auto release_value = ort::at<ort::ReleaseFn<ort::Value>>(api, ort::kReleaseValue);
    release_value(given);
    if (!why.empty() || outs[0] == nullptr) {
      err = "the model did not run: " + why;
      return false;
    }
    bool ok = false;
    ort::TensorTypeAndShapeInfo* info = nullptr;
    why = reason(ort::at<ort::GetTensorTypeAndShapeFn>(api, ort::kGetTensorTypeAndShape)(outs[0], &info));
    if (why.empty() && info != nullptr) {
      std::size_t count = 0;
      why = reason(ort::at<ort::GetTensorShapeElementCountFn>(api, ort::kGetTensorShapeElementCount)(info, &count));
      ort::at<ort::ReleaseFn<ort::TensorTypeAndShapeInfo>>(api, ort::kReleaseTensorTypeAndShapeInfo)(info);
      void* data = nullptr;
      if (why.empty()) why = reason(ort::at<ort::GetTensorMutableDataFn>(api, ort::kGetTensorMutableData)(outs[0], &data));
      if (why.empty() && data != nullptr && count > 0 && count <= 65536) {
        out.assign(static_cast<const float*>(data), static_cast<const float*>(data) + count);
        ok = true;
      } else if (why.empty()) {
        why = "an answer of " + std::to_string(count) + " numbers";
      }
    }
    release_value(outs[0]);
    if (!ok) err = "the model's answer could not be read: " + why;
    return ok;
  }
};

Matcher::Matcher() : impl_(new Impl) {}
Matcher::~Matcher() {
  close();
  delete impl_;
}

void Matcher::close() {
  std::lock_guard<std::mutex> hold(impl_->lock);
  impl_->close();
}
bool Matcher::ready() const { return impl_->session != nullptr; }
int Matcher::names() const { return static_cast<int>(impl_->names.names.size()); }
std::string Matcher::runtime_version() const { return impl_->version; }
int Matcher::looks() const { return impl_->looks; }

bool Matcher::open(const Options& o, std::string& err) {
  std::lock_guard<std::mutex> hold(impl_->lock);
  Impl& m = *impl_;
  m.close();
  if (!read_names(o.names, o.vectors, m.names, err)) return false;
  {
    std::ifstream model(o.model, std::ios::binary);
    if (!model) {
      err = "cannot read the model, " + o.model;
      m.close();
      return false;
    }
  }
  // The library: the one named, or by its usual names.
  std::vector<std::string> tries;
  if (!o.runtime.empty()) {
    tries.push_back(o.runtime);
  } else {
#if defined(_WIN32)
    tries = {"onnxruntime.dll"};
#elif defined(__APPLE__)
    tries = {"libonnxruntime.dylib"};
#else
    tries = {"libonnxruntime.so", "libonnxruntime.so.1"};
#endif
  }
  std::string why;
  for (const auto& name : tries) {
    m.library = open_library(name);
    if (m.library != nullptr) break;
    why += (why.empty() ? "" : "; ") + name + ": " + library_error();
  }
  if (m.library == nullptr) {
    err = "no onnxruntime library to open (" + why + ")";
    m.close();
    return false;
  }
  const auto base_fn = reinterpret_cast<ort::GetApiBaseFn>(symbol_of(m.library, "OrtGetApiBase"));
  const ort::ApiBase* base = base_fn != nullptr ? base_fn() : nullptr;
  if (base == nullptr || base->GetApi == nullptr) {
    err = "the onnxruntime library has no OrtGetApiBase";
    m.close();
    return false;
  }
  const char* version = base->GetVersionString != nullptr ? base->GetVersionString() : nullptr;
  m.version = version != nullptr ? version : "";
  // Any version from 1 to the library's own hands out the one table; 8 (onnxruntime 1.8, 2021) has every place used.
  m.api = base->GetApi(8);
  if (m.api == nullptr) {
    err = "the onnxruntime library (" + m.version + ") is older than 1.8";
    m.close();
    return false;
  }
  why = m.reason(ort::at<ort::CreateEnvFn>(m.api, ort::kCreateEnv)(ort::kLogError, "tifa-look", &m.env));
  ort::SessionOptions* options = nullptr;
  if (why.empty()) why = m.reason(ort::at<ort::CreateSessionOptionsFn>(m.api, ort::kCreateSessionOptions)(&options));
  if (why.empty()) why = m.reason(ort::at<ort::SetOptionIntFn>(m.api, ort::kSetIntraOpNumThreads)(options, (std::max)(1, (std::min)(8, o.threads))));
  if (why.empty()) why = m.reason(ort::at<ort::SetOptionIntFn>(m.api, ort::kSetInterOpNumThreads)(options, 1));
  if (why.empty()) why = m.reason(ort::at<ort::SetOptionIntFn>(m.api, ort::kSetSessionGraphOptimizationLevel)(options, ort::kEnableAll));
  // Its threads sleep between looks instead of spinning (a headset's battery, and the frame rate beside it). An
  // onnxruntime that does not know the entry says so and is left as it is.
  if (why.empty()) (void)m.reason(ort::at<ort::AddSessionConfigEntryFn>(m.api, ort::kAddSessionConfigEntry)(options, "session.intra_op.allow_spinning", "0"));
  if (why.empty()) {
#if defined(_WIN32)
    std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, o.model.c_str(), -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, o.model.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
    why = m.reason(ort::at<ort::CreateSessionFn>(m.api, ort::kCreateSession)(m.env, wide.c_str(), options, &m.session));
#else
    why = m.reason(ort::at<ort::CreateSessionFn>(m.api, ort::kCreateSession)(m.env, o.model.c_str(), options, &m.session));
#endif
  }
  if (options != nullptr) ort::at<ort::ReleaseFn<ort::SessionOptions>>(m.api, ort::kReleaseSessionOptions)(options);
  // The model's one input, and of its outputs the picture's vector ("image_embeds", or its first).
  ort::Allocator* allocator = nullptr;
  if (why.empty()) why = m.reason(ort::at<ort::GetAllocatorWithDefaultOptionsFn>(m.api, ort::kGetAllocatorWithDefaultOptions)(&allocator));
  std::size_t inputs = 0, outputs = 0;
  if (why.empty()) why = m.reason(ort::at<ort::SessionGetCountFn>(m.api, ort::kSessionGetInputCount)(m.session, &inputs));
  if (why.empty()) why = m.reason(ort::at<ort::SessionGetCountFn>(m.api, ort::kSessionGetOutputCount)(m.session, &outputs));
  if (why.empty() && (inputs != 1 || outputs < 1)) why = "a model with " + std::to_string(inputs) + " inputs and " + std::to_string(outputs) + " outputs is not the picture half of her matcher's";
  auto name_of = [&](int place, std::size_t i, std::string& into) {
    char* text = nullptr;
    const std::string bad = m.reason(ort::at<ort::SessionGetNameFn>(m.api, place)(m.session, i, allocator, &text));
    if (text != nullptr) {
      into = text;
      (void)m.reason(ort::at<ort::AllocatorFreeFn>(m.api, ort::kAllocatorFree)(allocator, text));
    }
    return bad;
  };
  if (why.empty()) why = name_of(ort::kSessionGetInputName, 0, m.input);
  for (std::size_t i = 0; why.empty() && i < outputs; ++i) {
    std::string name;
    why = name_of(ort::kSessionGetOutputName, i, name);
    if (i == 0 || name == "image_embeds") m.output = name;
    if (name == "image_embeds") break;
  }
  if (why.empty()) why = m.reason(ort::at<ort::CreateCpuMemoryInfoFn>(m.api, ort::kCreateCpuMemoryInfo)(ort::kArenaAllocator, ort::kMemTypeDefault, &m.memory));
  if (why.empty() && (m.input.empty() || m.output.empty())) why = "the model's input or output has no name";
  if (!why.empty()) {
    err = "her eyes' matcher could not be opened (onnxruntime " + m.version + "): " + why;
    m.close();
    return false;
  }
  // One look at nothing, so that the model is what her names' vectors were made with (its vector as wide as theirs)
  // and the first real look does not pay for the model's start.
  std::vector<float> blank(static_cast<std::size_t>(3 * kSize * kSize), 0.f), vec;
  if (!m.embed(blank, vec, err)) {
    m.close();
    return false;
  }
  if (static_cast<int>(vec.size()) != m.names.width) {
    err = "the model's vector has " + std::to_string(vec.size()) + " numbers, her names' vectors " + std::to_string(m.names.width) + ": they do not belong together";
    m.close();
    return false;
  }
  return true;
}

bool Matcher::embed(const std::vector<float>& input, std::vector<float>& out, std::string& err) {
  std::lock_guard<std::mutex> hold(impl_->lock);
  return impl_->embed(input, out, err);
}

bool Matcher::match(const Rgb& picture, Answer& out, std::string& err) {
  if (picture.empty()) {
    err = "no picture";
    return false;
  }
  const auto t0 = std::chrono::steady_clock::now();
  const std::vector<float> input = prepare(picture);
  std::lock_guard<std::mutex> hold(impl_->lock);
  std::vector<float> vec;
  if (!impl_->embed(input, vec, err)) return false;
  out = vote(impl_->names, vec);
  if (out.name.empty()) {
    err = "the model's vector could not be set against her names";
    return false;
  }
  out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  impl_->looks++;
  return true;
}

}  // namespace look
}  // namespace tifa
