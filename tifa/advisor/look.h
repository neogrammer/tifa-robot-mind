// T.I.F.A.: her eyes' matcher inside her own head (25 November 2026; item 4 of the user's list of 23 November).
//
// Until now a picture her eyes kept went to the Raspberry Pi 5 in the user's house (~/tifa-vision/tifa_eyes.py:
// CLIP ViT-B/16 as ONNX, her 67 names), which said which of her names it looks most like and how sure it is: its
// share of the vote. With the Pi out of reach she had no first guess by look. This is the same matcher, step for
// step, run where she is: the picture half of the same model, by the onnxruntime the app already ships, with her
// names' vectors worked out beforehand on the Pi (the model's text half is not needed and not shipped).
//
// No change to her mind: a look goes into an observation as it did ("looks": picture, kind, sure), whoever made it.
//
// The steps are the Pi's (tifa_eyes.py, look()), so the same picture gives the same answer:
//   1. the picture as RGB, padded to a square with the colour of its border (the median of its four edges);
//   2. made 224 by 224 as Pillow's resize(..., BICUBIC) makes it, bit for bit (her pictures are small crops);
//   3. each pixel over 255, less the model's mean, over its deviation; the model's picture half; the vector's length
//      made 1; its cosine with each name's vector, times 100, through a softmax: each name's share of the vote.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tifa {
namespace look {

// A picture, top row first, three bytes a pixel.
struct Rgb {
  int w = 0, h = 0;
  std::vector<std::uint8_t> px;
  bool empty() const { return w <= 0 || h <= 0 || px.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3u; }
};

// Pixels as a body has them (3 or 4 bytes a pixel, the rows top first or bottom first, as Unity's textures are) as
// a picture. Empty for anything else.
Rgb to_rgb(const std::uint8_t* pixels, int width, int height, int channels, bool bottom_up);
// The colour of a picture's border: the median of its top row, bottom row, left and right columns, a channel at a
// time, as numpy's median over them (the mean of the two middle values, then cut to a whole number).
void border_colour(const Rgb& im, std::uint8_t out[3]);
// The picture in the middle of a square of its longer side, the rest in its border's colour.
Rgb pad_square(const Rgb& im);
// The picture at another size, as Pillow's Image.resize((w, h), Image.BICUBIC) gives it (libImaging/Resample.c, an
// 8 bit picture: two passes, across then down, in fixed point).
Rgb resize_bicubic(const Rgb& im, int out_w, int out_h);
// What the model is given: 1 x 3 x size x size, a channel at a time, each value (v / 255 - mean) / deviation.
std::vector<float> to_input(const Rgb& im);
// Steps 1 and 2 and the model's input, in one: the picture as the model sees it.
std::vector<float> prepare(const Rgb& im);
constexpr int kSize = 224;

// Her names and their vectors: a text file, a name a line, and numpy's file of the vectors (names x width, float32,
// each of length 1), as tifa_eyes.py keeps them beside the model on the Pi.
struct Names {
  std::vector<std::string> names;
  std::vector<float> vectors;  // names.size() rows of `width`
  int width = 0;
};
bool read_names(const std::string& names_txt, const std::string& vectors_npy, Names& out, std::string& err);
// numpy's .npy, a two-dimensional little-endian float32 array in C order: its rows, columns and values.
bool read_npy(const std::string& path, int& rows, int& cols, std::vector<float>& values, std::string& err);

struct Answer {
  std::string name;  // the name it looks most like
  float sure = 0.f;  // its share of the vote
  std::vector<std::pair<std::string, float>> top;  // the three best, for the log
  double ms = 0.0;   // how long the look took
};
// From a picture's vector (any length) to the answer: cosines, times 100, softmax.
Answer vote(const Names& names, const std::vector<float>& embedding);

// The matcher: the model opened once, then asked a picture at a time (one at a time: a second caller waits).
class Matcher {
 public:
  struct Options {
    std::string model;    // vision_model.onnx
    std::string names;    // names.txt
    std::string vectors;  // names.npy
    std::string runtime;  // the onnxruntime library to open; empty: by its usual name (libonnxruntime.so, onnxruntime.dll)
    int threads = 2;      // as the Pi's
  };
  Matcher();
  ~Matcher();
  Matcher(const Matcher&) = delete;
  Matcher& operator=(const Matcher&) = delete;
  bool open(const Options& o, std::string& err);
  void close();
  bool ready() const;
  int names() const;
  std::string runtime_version() const;
  // A look at a picture. False with the reason when it could not be made.
  bool match(const Rgb& picture, Answer& out, std::string& err);
  // The model's vector for a prepared picture (for the tests).
  bool embed(const std::vector<float>& input, std::vector<float>& out, std::string& err);
  int looks() const;

 private:
  struct Impl;
  Impl* impl_;
};

}  // namespace look
}  // namespace tifa
