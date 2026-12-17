// The tests of her eyes' matcher in her own head (25 November 2026; advisor/look.h, include/tifa/look_c_api.h). Each
// test is a claim: the picture made ready for the model as the Pi makes it (Pillow's own answers are kept here, from
// tools/look_reference.py's twin lookgen: the same pictures, made by the same small rule on both sides), numpy's file
// of her names' vectors, the vote, and the C API through the shared library, as the Unity app uses it.
//
// The last tests run the real model: set TIFA_LOOK_DIR to a folder with vision_model.onnx, names.txt and names.npy
// (the Pi's, ~/tifa-vision/clip/Xenova__clip-vit-base-patch16 and ~/tifa-vision/names.txt), TIFA_LOOK_RUNTIME to an
// onnxruntime library (Python's package has one: onnxruntime/capi/libonnxruntime.so.N), and TIFA_LOOK_REFERENCE to
// the folder tools/look_reference.py wrote (her pictures as pixels, and what Python's onnxruntime with Pillow, the
// Pi's own way, makes of each). Without them those tests are skipped.
// Run: ./tifa_look_tests
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "look.h"
#include "ort_min.h"
#include "tifa/look_c_api.h"

namespace {

int g_failures = 0;
int g_checks = 0;
int g_skipped = 0;

#define CHECK(cond)                                                                     \
  do {                                                                                  \
    ++g_checks;                                                                         \
    if (!(cond)) {                                                                      \
      ++g_failures;                                                                     \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                     \
    }                                                                                   \
  } while (0)

#define CHECK_MSG(cond, msg)                                                            \
  do {                                                                                  \
    ++g_checks;                                                                         \
    if (!(cond)) {                                                                      \
      ++g_failures;                                                                     \
      std::printf("  FAIL %s:%d  %s  (%s)\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); \
    }                                                                                   \
  } while (0)

struct Test {
  const char* name;
  std::function<void()> fn;
};
std::vector<Test>& tests() {
  static std::vector<Test> t;
  return t;
}
struct Register {
  Register(const char* name, std::function<void()> fn) { tests().push_back({name, std::move(fn)}); }
};
#define TEST(name)                         \
  void test_##name();                      \
  Register reg_##name(#name, test_##name); \
  void test_##name()

using tifa::look::Rgb;

// The pictures of the reference: noise from a small rule, or smooth bands, the same on both sides.
Rgb noise(int w, int h, std::uint32_t seed) {
  Rgb im;
  im.w = w;
  im.h = h;
  im.px.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3u);
  std::uint32_t x = seed & 0x7fffffffu;
  for (auto& v : im.px) {
    x = (x * 1103515245u + 12345u) & 0x7fffffffu;
    v = static_cast<std::uint8_t>((x >> 16) & 255u);
  }
  return im;
}
Rgb smooth(int w, int h, int seed) {
  Rgb im;
  im.w = w;
  im.h = h;
  im.px.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3u);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      std::uint8_t* p = &im.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 3u];
      p[0] = static_cast<std::uint8_t>((x * 255) / (w > 1 ? w - 1 : 1));
      p[1] = static_cast<std::uint8_t>((y * 255) / (h > 1 ? h - 1 : 1));
      p[2] = static_cast<std::uint8_t>((seed * 37 + x * 3 + y * 5) & 255);
    }
  return im;
}
std::uint64_t fnv(const void* data, std::size_t n) {
  std::uint64_t h = 0xcbf29ce484222325ull;
  const unsigned char* b = static_cast<const unsigned char*>(data);
  for (std::size_t i = 0; i < n; ++i) {
    h ^= b[i];
    h *= 0x100000001b3ull;
  }
  return h;
}
std::string hex(std::uint64_t v) {
  char buf[24];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(v));
  return buf;
}
std::string temp_path(const std::string& name) {
  const char* dir = std::getenv("TMPDIR");
#if defined(_WIN32)
  if (dir == nullptr) dir = std::getenv("TEMP");
  return std::string(dir != nullptr ? dir : ".") + "\\tifa-look-test-" + name;
#else
  return std::string(dir != nullptr ? dir : "/tmp") + "/tifa-look-test-" + name;
#endif
}
// numpy's file of a table of float32, as numpy.save writes it (version 1.0, the header padded to 64).
void write_npy(const std::string& path, int rows, int cols, const std::vector<float>& values, const char* descr = "<f4", bool fortran = false) {
  std::string header = std::string("{'descr': '") + descr + "', 'fortran_order': " + (fortran ? "True" : "False") + ", 'shape': (" + std::to_string(rows) + ", " + std::to_string(cols) + "), }";
  while ((10 + header.size() + 1) % 64 != 0) header += ' ';
  header += '\n';
  std::ofstream f(path, std::ios::binary);
  f.write("\x93NUMPY\x01\x00", 8);
  const unsigned char len[2] = {static_cast<unsigned char>(header.size() & 255u), static_cast<unsigned char>(header.size() >> 8)};
  f.write(reinterpret_cast<const char*>(len), 2);
  f.write(header.data(), static_cast<std::streamsize>(header.size()));
  f.write(reinterpret_cast<const char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(float)));
}

// Pillow 12.3.0 numpy 2.5.3: each picture, the colour of its border, and the picture padded to a square, made 224 by 224, and
// as the model's input (little-endian float32), each as its bytes' FNV-1a.
struct PiCase {
  const char* kind;
  int w, h, seed;
  int border[3];
  std::uint64_t square, resized, input;
};
const PiCase kPiCases[] = {
  {"noise", 94, 264, 1, {122, 128, 129}, 0xa0db2ca7aa1f61a0ull, 0x6ab6ab445f75c49eull, 0x7e6815b9a7219aa0ull},
  {"noise", 37, 21, 2, {126, 123, 133}, 0x75e72dd0e3132508ull, 0x87f3cf1d427c49e2ull, 0x5f77a02b41c7a14aull},
  {"noise", 300, 180, 3, {125, 126, 124}, 0x421290a90ac9f714ull, 0x10406f58afac68afull, 0x37633b1a1fb4fcfcull},
  {"noise", 224, 100, 4, {129, 127, 123}, 0x707ad769130e82e0ull, 0x707ad769130e82e0ull, 0xcbabf8d923f3a4c2ull},
  {"noise", 1, 7, 5, {133, 70, 120}, 0x3014439daaea8151ull, 0x819f07e69530309full, 0x062f8032a0edfe3dull},
  {"noise", 5, 5, 6, {166, 81, 107}, 0xd7f745bc3583e7ddull, 0x5af11d8a2bb04073ull, 0x94fabaa017ad30afull},
  {"noise", 500, 500, 7, {128, 129, 127}, 0xe92de6122811bdf9ull, 0x4364d7b8cf8fdb36ull, 0xca61149f1bb33848ull},
  {"noise", 64, 64, 8, {118, 132, 124}, 0x6b1ce6a8c557313cull, 0xb875ea4b53751e27ull, 0x57dd45fa772adfeaull},
  {"noise", 224, 224, 9, {126, 123, 132}, 0xa761ce49404e74c2ull, 0xa761ce49404e74c2ull, 0x328af9b44f1acaf8ull},
  {"noise", 223, 225, 10, {120, 128, 124}, 0x353c787819353900ull, 0x07e3f8fc7084c71dull, 0xa1337f8380b2fc07ull},
  {"smooth", 94, 264, 11, {127, 127, 134}, 0x9778366e55c322a3ull, 0xa464367b2cd010b6ull, 0x59f739ef3be74141ull},
  {"smooth", 410, 266, 12, {127, 127, 126}, 0xa644ade73cdd08efull, 0x2d58b01e54cbead7ull, 0xb3ddc050eb6fad3full},
  {"smooth", 2, 2, 13, {127, 127, 229}, 0xce1da35816168193ull, 0xa6d8db9f8bc5ad2dull, 0xcecd15930da86105ull},
  {"noise", 640, 3, 14, {129, 130, 128}, 0x879367f84d1fd1f0ull, 0x4a2b2c5c64fa557bull, 0x6f704308a243c4aeull},
  {"smooth", 123, 457, 15, {127, 127, 121}, 0x276d34f0f1141276ull, 0x094175b9525dc69bull, 0x3f25e7d5f6319a9bull},
};
struct ResizeCase {
  int w, h, ow, oh, seed;
  std::uint64_t resized;
};
const ResizeCase kResizeCases[] = {
  {31, 17, 64, 48, 21, 0xe47ff4ea475c5408ull},
  {200, 120, 50, 90, 22, 0x692c1c5e66778d36ull},
  {9, 300, 9, 20, 23, 0x78600d366c781f1cull},
  {80, 6, 30, 6, 24, 0x2270a076140e9e6bull},
  {3, 3, 224, 224, 25, 0xf720cdfa2817546eull},
  {1000, 2, 7, 5, 26, 0xb579c91d2a1d12abull},
};

TEST(a_picture_is_made_ready_for_the_model_as_the_pi_makes_it_bit_for_bit) {
  // tifa_eyes.py, look(): the border's colour by numpy's median, the picture in the middle of a square of it, the
  // square made 224 by 224 by Pillow's bicubic, each value over 255 less the mean over the deviation. Fifteen
  // pictures, tall, wide, tiny, large, already 224: every stage the same bytes as Pillow and numpy give.
  for (const auto& c : kPiCases) {
    const Rgb im = std::string(c.kind) == "noise" ? noise(c.w, c.h, static_cast<std::uint32_t>(c.seed)) : smooth(c.w, c.h, c.seed);
    const std::string what = std::string(c.kind) + " " + std::to_string(c.w) + " by " + std::to_string(c.h);
    std::uint8_t border[3];
    tifa::look::border_colour(im, border);
    CHECK_MSG(border[0] == c.border[0] && border[1] == c.border[1] && border[2] == c.border[2],
              what + ": border " + std::to_string(border[0]) + " " + std::to_string(border[1]) + " " + std::to_string(border[2]));
    const Rgb sq = tifa::look::pad_square(im);
    const int side = c.w > c.h ? c.w : c.h;
    CHECK_MSG(sq.w == side && sq.h == side && fnv(sq.px.data(), sq.px.size()) == c.square, what + ": the square " + hex(fnv(sq.px.data(), sq.px.size())));
    const Rgb rs = tifa::look::resize_bicubic(sq, 224, 224);
    CHECK_MSG(rs.w == 224 && rs.h == 224 && fnv(rs.px.data(), rs.px.size()) == c.resized, what + ": at 224 " + hex(fnv(rs.px.data(), rs.px.size())));
    const std::vector<float> in = tifa::look::prepare(im);
    CHECK_MSG(in.size() == 3u * 224u * 224u && fnv(in.data(), in.size() * sizeof(float)) == c.input, what + ": the input " + hex(fnv(in.data(), in.size() * sizeof(float))));
  }
}

TEST(a_picture_is_resized_as_pillows_bicubic_resizes_it_larger_or_smaller_each_way) {
  // Pillow's Image.resize((w, h), Image.BICUBIC) on pictures that are not square: larger both ways, smaller one way
  // and larger the other, one length kept, three pixels to 224, a thousand to seven.
  for (const auto& c : kResizeCases) {
    const Rgb rs = tifa::look::resize_bicubic(noise(c.w, c.h, static_cast<std::uint32_t>(c.seed)), c.ow, c.oh);
    CHECK_MSG(rs.w == c.ow && rs.h == c.oh && fnv(rs.px.data(), rs.px.size()) == c.resized,
              std::to_string(c.w) + " by " + std::to_string(c.h) + " to " + std::to_string(c.ow) + " by " + std::to_string(c.oh) + ": " + hex(fnv(rs.px.data(), rs.px.size())));
  }
  // The same size is the same picture; nothing comes of nothing.
  const Rgb im = noise(12, 9, 3);
  CHECK(tifa::look::resize_bicubic(im, 12, 9).px == im.px);
  CHECK(tifa::look::resize_bicubic(Rgb{}, 224, 224).empty() && tifa::look::resize_bicubic(im, 0, 5).empty() && tifa::look::pad_square(Rgb{}).empty() && tifa::look::prepare(Rgb{}).empty());
}

TEST(pixels_as_a_body_has_them_become_her_picture_whichever_way_up_and_with_or_without_a_fourth_byte) {
  // Unity's textures are bottom row first and four bytes a pixel; a PNG read elsewhere is top first and three.
  const std::uint8_t rgb[2 * 2 * 3] = {1, 2, 3, 4, 5, 6, /* row 2 */ 7, 8, 9, 10, 11, 12};
  const std::uint8_t rgba_up[2 * 2 * 4] = {7, 8, 9, 255, 10, 11, 12, 0, /* the top row, last */ 1, 2, 3, 77, 4, 5, 6, 255};
  const Rgb a = tifa::look::to_rgb(rgb, 2, 2, 3, false), b = tifa::look::to_rgb(rgba_up, 2, 2, 4, true);
  CHECK(!a.empty() && a.w == 2 && a.h == 2 && a.px == b.px && a.px[0] == 1 && a.px[11] == 12);
  CHECK(tifa::look::to_rgb(nullptr, 2, 2, 3, false).empty() && tifa::look::to_rgb(rgb, 0, 2, 3, false).empty() && tifa::look::to_rgb(rgb, 2, 2, 2, false).empty() &&
        tifa::look::to_rgb(rgb, 2, 9000, 3, false).empty());
  // The border's colour: an even count always (the corners twice), so the mean of the two middle values, cut down.
  Rgb two;
  two.w = 2;
  two.h = 1;
  two.px = {10, 0, 255, 13, 0, 255};  // the edge values of red: 10, 13, 10, 13, 10, 13 -> (10 + 13) / 2 = 11
  std::uint8_t colour[3];
  tifa::look::border_colour(two, colour);
  CHECK(colour[0] == 11 && colour[1] == 0 && colour[2] == 255);
}

TEST(her_names_vectors_are_read_from_numpys_file_and_one_that_is_not_theirs_is_refused) {
  const std::string npy = temp_path("names.npy"), txt = temp_path("names.txt");
  write_npy(npy, 3, 4, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
  {
    std::ofstream f(txt);
    f << "chair\n\n  coat stand \r\nplant\n";
  }
  int rows = 0, cols = 0;
  std::vector<float> values;
  std::string err;
  CHECK_MSG(tifa::look::read_npy(npy, rows, cols, values, err) && rows == 3 && cols == 4 && values.size() == 12 && values[5] == 1.f && values[4] == 0.f, err);
  tifa::look::Names names;
  CHECK_MSG(tifa::look::read_names(txt, npy, names, err) && names.names.size() == 3 && names.names[1] == "coat stand" && names.width == 4, err);
  // Two names for three vectors, a file of doubles, one in Fortran's order, one cut short, one that is no numpy file.
  {
    std::ofstream f(txt);
    f << "chair\nplant\n";
  }
  err.clear();
  CHECK(!tifa::look::read_names(txt, npy, names, err) && err.find("do not belong together") != std::string::npos);
  write_npy(npy, 3, 4, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, "<f8");
  CHECK(!tifa::look::read_npy(npy, rows, cols, values, err) && err.find("float32") != std::string::npos);
  write_npy(npy, 3, 4, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, "<f4", true);
  CHECK(!tifa::look::read_npy(npy, rows, cols, values, err));
  write_npy(npy, 3, 4, {1, 0, 0, 0, 0, 1});
  CHECK(!tifa::look::read_npy(npy, rows, cols, values, err) && err.find("cut short") != std::string::npos);
  {
    std::ofstream f(npy, std::ios::binary);
    f << "not numpy at all";
  }
  CHECK(!tifa::look::read_npy(npy, rows, cols, values, err) && err.find("not a numpy file") != std::string::npos);
  CHECK(!tifa::look::read_npy(temp_path("no-such-file.npy"), rows, cols, values, err));
  std::remove(npy.c_str());
  std::remove(txt.c_str());
}

TEST(the_vote_is_each_names_share_of_a_softmax_over_a_hundred_times_its_cosine) {
  // Three names at right angles; a picture's vector of any length, mostly along the second.
  tifa::look::Names names;
  names.names = {"chair", "stool", "plant"};
  names.width = 3;
  names.vectors = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  const std::vector<float> v = {0.60f * 7.f, 0.64f * 7.f, 0.48f * 7.f};  // its cosines: 0.60, 0.64, 0.48 (its length 7)
  const tifa::look::Answer a = tifa::look::vote(names, v);
  const double e0 = std::exp(100.0 * (0.60 - 0.64)), e1 = 1.0, e2 = std::exp(100.0 * (0.48 - 0.64)), all = e0 + e1 + e2;
  CHECK_MSG(a.name == "stool" && std::fabs(a.sure - e1 / all) < 1e-5, a.name + " " + std::to_string(a.sure));
  CHECK(a.top.size() == 3 && a.top[0].first == "stool" && a.top[1].first == "chair" && a.top[2].first == "plant" && std::fabs(a.top[1].second - e0 / all) < 1e-5 &&
        std::fabs(a.top[2].second - e2 / all) < 1e-7);
  CHECK(std::fabs(a.top[0].second + a.top[1].second + a.top[2].second - 1.f) < 1e-5f);
  // A vector as wide as another model's, or of no length, gives no answer.
  CHECK(tifa::look::vote(names, {1.f, 0.f}).name.empty() && tifa::look::vote(names, {0.f, 0.f, 0.f}).name.empty());
}

TEST(the_matcher_says_plainly_why_it_cannot_open_and_a_look_before_it_is_open_is_no_look) {
  // Through the C API, as the app asks: options that are not JSON, a key it does not know, a file that is not there.
  CHECK(tifa_advisor_look_open("not json") == 0 && std::string(tifa_advisor_look_error()).find("not a JSON object") != std::string::npos);
  CHECK(tifa_advisor_look_open("{\"model\":\"m\",\"names\":\"n\",\"vectors\":\"v\",\"speed\":3}") == 0 && std::string(tifa_advisor_look_error()).find("unknown option") != std::string::npos);
  CHECK(tifa_advisor_look_open("{\"model\":\"m\"}") == 0 && std::string(tifa_advisor_look_error()).find("wants") != std::string::npos);
  CHECK(tifa_advisor_look_open("{\"model\":\"/no/such/model.onnx\",\"names\":\"/no/such/names.txt\",\"vectors\":\"/no/such/names.npy\"}") == 0 &&
        std::string(tifa_advisor_look_error()).find("cannot read") != std::string::npos);
  const std::uint8_t px[2 * 2 * 4] = {0};
  CHECK(std::string(tifa_advisor_look_match(px, 2, 2, 4, 1)).empty() && std::string(tifa_advisor_look_error()).find("not open") != std::string::npos);
  CHECK(std::string(tifa_advisor_look_match(px, 2, 2, 5, 1)).empty() && std::string(tifa_advisor_look_error()).find("not a picture") != std::string::npos);
  CHECK(std::string(tifa_advisor_look_status()).find("\"ready\":false") != std::string::npos);
  // Names and vectors that are there, a model that is not, and then an onnxruntime library that is not.
  const std::string npy = temp_path("open.npy"), txt = temp_path("open.txt"), model = temp_path("open.onnx");
  write_npy(npy, 2, 4, {1, 0, 0, 0, 0, 1, 0, 0});
  {
    std::ofstream f(txt);
    f << "chair\nplant\n";
  }
  tifa::look::Matcher m;
  tifa::look::Matcher::Options o;
  o.model = model;
  o.names = txt;
  o.vectors = npy;
  o.runtime = temp_path("no-such-onnxruntime.so");
  std::string err;
  std::remove(model.c_str());
  CHECK(!m.open(o, err) && err.find("cannot read the model") != std::string::npos && !m.ready());
  {
    std::ofstream f(model, std::ios::binary);
    f << "not a model";
  }
  err.clear();
  CHECK_MSG(!m.open(o, err) && err.find("no onnxruntime library to open") != std::string::npos && !m.ready() && m.names() == 0, err);
  tifa::look::Answer a;
  CHECK(!m.match(noise(8, 8, 1), a, err) && err.find("not open") != std::string::npos);
  std::remove(npy.c_str());
  std::remove(txt.c_str());
  std::remove(model.c_str());
}

// ---- The real model (TIFA_LOOK_DIR, TIFA_LOOK_RUNTIME, TIFA_LOOK_REFERENCE).
struct Real {
  bool there = false;
  std::string dir, runtime, reference;
};
Real real() {
  Real r;
  const char* d = std::getenv("TIFA_LOOK_DIR");
  const char* rt = std::getenv("TIFA_LOOK_RUNTIME");
  const char* ref = std::getenv("TIFA_LOOK_REFERENCE");
  r.dir = d != nullptr ? d : "";
  r.runtime = rt != nullptr ? rt : "";
  r.reference = ref != nullptr ? ref : "";
  r.there = !r.dir.empty() && !r.reference.empty();
  return r;
}
std::string options_json(const Real& r) {
  return "{\"model\":\"" + r.dir + "/vision_model.onnx\",\"names\":\"" + r.dir + "/names.txt\",\"vectors\":\"" + r.dir + "/names.npy\",\"runtime\":\"" + r.runtime +
         "\",\"threads\":2}";
}
struct RefLine {
  std::string picture, name;
  int w = 0, h = 0;
  float sure = 0.f;
};
std::vector<RefLine> reference(const Real& r) {
  std::vector<RefLine> out;
  std::ifstream f(r.reference + "/reference.txt");
  std::string line;
  while (std::getline(f, line)) {
    // picture <tab> width <tab> height <tab> name <tab> sure
    std::vector<std::string> part;
    std::stringstream ss(line);
    std::string p;
    while (std::getline(ss, p, '\t')) part.push_back(p);
    if (part.size() < 5 || part[0].empty() || part[0][0] == '#') continue;
    RefLine l;
    l.picture = part[0];
    l.w = std::atoi(part[1].c_str());
    l.h = std::atoi(part[2].c_str());
    l.name = part[3];
    l.sure = static_cast<float>(std::atof(part[4].c_str()));
    out.push_back(l);
  }
  return out;
}
std::vector<std::uint8_t> pixels_of(const Real& r, const RefLine& l) {
  std::ifstream f(r.reference + "/" + l.picture + ".rgb", std::ios::binary);
  std::vector<std::uint8_t> px(static_cast<std::size_t>(l.w) * static_cast<std::size_t>(l.h) * 3u);
  f.read(reinterpret_cast<char*>(px.data()), static_cast<std::streamsize>(px.size()));
  if (!f) px.clear();
  return px;
}

TEST(with_the_real_model_every_one_of_her_pictures_gets_the_look_the_pis_own_way_gives_it) {
  const Real r = real();
  if (!r.there) {
    std::printf("  (skipped: TIFA_LOOK_DIR and TIFA_LOOK_REFERENCE are not set)\n");
    ++g_skipped;
    return;
  }
  const std::vector<RefLine> ref = reference(r);
  CHECK_MSG(ref.size() >= 10, std::to_string(ref.size()) + " pictures in " + r.reference + "/reference.txt");
  CHECK_MSG(tifa_advisor_look_open(options_json(r).c_str()) == 1, tifa_advisor_look_error());
  const std::string status = tifa_advisor_look_status();
  CHECK_MSG(status.find("\"ready\":true") != std::string::npos && status.find("\"names\":67") != std::string::npos, status);
  std::printf("  %s\n", status.c_str());
  int same = 0, close = 0, sure_same = 0, sure_ref = 0;
  double worst = 0.0, ms = 0.0;
  std::string odd;
  for (const auto& l : ref) {
    const std::vector<std::uint8_t> px = pixels_of(r, l);
    if (px.empty()) {
      odd += " " + l.picture + " (no pixels)";
      continue;
    }
    const std::string got = tifa_advisor_look_match(px.data(), l.w, l.h, 3, 0);
    // {"name":"chair","sure":0.830,"top":[...],"ms":412.0}
    const std::size_t n0 = got.find("\"name\":\""), s0 = got.find("\"sure\":"), m0 = got.find("\"ms\":");
    if (n0 == std::string::npos || s0 == std::string::npos || m0 == std::string::npos) {
      odd += " " + l.picture + " (" + got + tifa_advisor_look_error() + ")";
      continue;
    }
    const std::string name = got.substr(n0 + 8, got.find('"', n0 + 8) - (n0 + 8));
    const double sure = std::atof(got.c_str() + s0 + 7);
    ms += std::atof(got.c_str() + m0 + 5);
    if (name == l.name) same++;
    else odd += " " + l.picture + " (" + name + ", not " + l.name + ")";
    const double off = std::fabs(sure - l.sure);
    if (off <= 0.0051) close++;
    worst = off > worst ? off : worst;
    // Her eyes' bar (Mind::kLookSure, 0.7): on the same side of it.
    if (l.sure >= 0.7f) sure_ref++;
    if ((l.sure >= 0.7f) == (sure >= 0.7)) sure_same++;
  }
  const int n = static_cast<int>(ref.size());
  std::printf("  %d pictures: the same name %d, sure within 0.005 of the reference %d (the furthest off %.4f), on the same side of her bar of 0.7 %d (over it %d), %.0f ms a look\n", n,
              same, close, worst, sure_same, sure_ref, n > 0 ? ms / n : 0.0);
  CHECK_MSG(same == n && close == n && sure_same == n, odd);
  // The pixels bottom row first with a fourth byte, as Unity hands them: the same look.
  if (!ref.empty()) {
    const RefLine& l = ref[0];
    const std::vector<std::uint8_t> px = pixels_of(r, l);
    std::vector<std::uint8_t> up(static_cast<std::size_t>(l.w) * static_cast<std::size_t>(l.h) * 4u, 200);
    for (int y = 0; y < l.h; ++y)
      for (int x = 0; x < l.w; ++x)
        std::memcpy(&up[(static_cast<std::size_t>(l.h - 1 - y) * static_cast<std::size_t>(l.w) + static_cast<std::size_t>(x)) * 4u],
                    &px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(l.w) + static_cast<std::size_t>(x)) * 3u], 3);
    const std::string a = tifa_advisor_look_match(px.data(), l.w, l.h, 3, 0), b = tifa_advisor_look_match(up.data(), l.w, l.h, 4, 1);
    CHECK_MSG(!a.empty() && a.substr(0, a.find("\"ms\"")) == b.substr(0, b.find("\"ms\"")), a + " / " + b);
  }
  // Two threads asking at once: each gets its own picture's look (one look at a time inside).
  if (ref.size() >= 2) {
    std::string got[2];
    std::thread t0([&] { const auto px = pixels_of(r, ref[0]); for (int i = 0; i < 3; ++i) got[0] = tifa_advisor_look_match(px.data(), ref[0].w, ref[0].h, 3, 0); });
    std::thread t1([&] { const auto px = pixels_of(r, ref[1]); for (int i = 0; i < 3; ++i) got[1] = tifa_advisor_look_match(px.data(), ref[1].w, ref[1].h, 3, 0); });
    t0.join();
    t1.join();
    CHECK_MSG(got[0].find("\"name\":\"" + ref[0].name + "\"") != std::string::npos && got[1].find("\"name\":\"" + ref[1].name + "\"") != std::string::npos, got[0] + " / " + got[1]);
  }
  CHECK(std::string(tifa_advisor_look_status()).find("\"looks\":") != std::string::npos);
  tifa_advisor_look_close();
  CHECK(std::string(tifa_advisor_look_status()).find("\"ready\":false") != std::string::npos);
  // Closed and opened again, it looks again.
  CHECK_MSG(tifa_advisor_look_open(options_json(r).c_str()) == 1, tifa_advisor_look_error());
  if (!ref.empty()) {
    const auto px = pixels_of(r, ref[0]);
    CHECK(std::string(tifa_advisor_look_match(px.data(), ref[0].w, ref[0].h, 3, 0)).find("\"name\":\"" + ref[0].name + "\"") != std::string::npos);
  }
  tifa_advisor_look_close();
}

TEST(with_the_real_model_names_that_are_not_the_models_are_refused_at_opening) {
  // Her names' vectors must be the ones made with this model: 512 numbers each. A table of another width is said so.
  const Real r = real();
  if (!r.there) {
    std::printf("  (skipped: TIFA_LOOK_DIR and TIFA_LOOK_REFERENCE are not set)\n");
    ++g_skipped;
    return;
  }
  const std::string npy = temp_path("narrow.npy"), txt = temp_path("narrow.txt");
  write_npy(npy, 2, 4, {1, 0, 0, 0, 0, 1, 0, 0});
  {
    std::ofstream f(txt);
    f << "chair\nplant\n";
  }
  tifa::look::Matcher m;
  tifa::look::Matcher::Options o;
  o.model = r.dir + "/vision_model.onnx";
  o.names = txt;
  o.vectors = npy;
  o.runtime = r.runtime;
  std::string err;
  CHECK_MSG(!m.open(o, err) && err.find("do not belong together") != std::string::npos && !m.ready(), err);
  std::remove(npy.c_str());
  std::remove(txt.c_str());
}

}  // namespace

int main() {
  std::printf("tifa_look_tests: her eyes' matcher in her own head (%s)\n", tifa_advisor_version());
  for (const auto& t : tests()) {
    const int before = g_failures;
    t.fn();
    std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    std::fflush(stdout);
  }
  std::printf("\n%zu tests, %d checks, %d failures, %d skipped\n", tests().size(), g_checks, g_failures, g_skipped);
  return g_failures == 0 ? 0 : 1;
}
