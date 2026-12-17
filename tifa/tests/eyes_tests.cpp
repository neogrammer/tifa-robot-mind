// The eyes' tests (iteration 10): tifa_eyes on frames from a small ray-cast
// renderer (eyes/synth.h) whose things have known places, sizes, colours and
// warmth; faces on OpenCV's sample pictures with the YuNet and SFace models;
// and whole lives in the text world seen only through the eyes. Each test is
// a claim from the docs. Run: ./tifa_eyes_tests
//
// The face tests need the two models (TIFA_FACE_MODELS=DIR, default
// <source>/models) and OpenCV's samples/data pictures (TIFA_OPENCV_SAMPLES=DIR,
// for lena.jpg and messi5.jpg). Without them they say so and are skipped.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "hints.h"
#include "scenarios.h"
#include "server.h"
#include "synth.h"
#include "tifa/mind.h"
#include "tifa/protocol.h"
#include "vision.h"
#include "tifa/eyes_c_api.h"
#include "wire.h"

#ifndef TIFA_SOURCE_DIR
#define TIFA_SOURCE_DIR "."
#endif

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

using tifa::eyes::Camera;
using tifa::eyes::Eyes;
using tifa::eyes::Frame;
using tifa::eyes::Snapshot;
using tifa::eyes::Thing;
using tifa::eyes::RoomView;
using tifa::eyes::room_view;
using tifa::Doorway;
namespace synth = tifa::eyes::synth;

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
  char buf[256];
  std::snprintf(buf, sizeof buf, f, a, b, c);
  return buf;
}

// ---------------------------------------------------------------- scenes

synth::Shape shape(synth::Shape::Kind kind, float x, float y, float w, float d, float h, cv::Vec3b bgr, float temperature = 0.3f, float yaw = 0.f) {
  synth::Shape s;
  s.kind = kind;
  s.x = x;
  s.y = y;
  s.w = w;
  s.d = d;
  s.h = h;
  s.bgr = bgr;
  s.temperature = temperature;
  s.yaw = yaw;
  return s;
}

// A room with six things: a red ball, a hot silver box (a stove) turned a
// little, a person in green, a black dock, a brown crate and a blue pot.
synth::Scene the_room() {
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Ball, 5.f, 6.f, 0.4f, 0.4f, 0.4f, {40, 40, 220}));
  s.shapes.push_back(shape(synth::Shape::Box, 6.f, 4.f, 0.8f, 0.8f, 1.2f, {200, 195, 190}, 0.95f, 20.f));
  s.shapes.push_back(shape(synth::Shape::Pillar, 7.f, 7.f, 0.45f, 0.45f, 1.75f, {60, 130, 60}, 0.5f));
  s.shapes.push_back(shape(synth::Shape::Plate, 3.5f, 3.5f, 0.8f, 0.8f, 0.08f, {25, 25, 25}));
  s.shapes.push_back(shape(synth::Shape::Box, 4.5f, 7.5f, 1.0f, 0.6f, 0.5f, {40, 90, 150}));
  s.shapes.push_back(shape(synth::Shape::Pillar, 8.f, 5.f, 0.4f, 0.4f, 0.6f, {200, 80, 30}));
  return s;
}

// A camera on her head (0.9 m up), at (x, y), looking at a point on the floor plane.
Camera head(float x, float y, float at_x, float at_y, float at_z = 0.4f) { return Camera::looking_at(x, y, 0.9f, at_x, at_y, at_z, 90.f); }

const cv::Size kColor(640, 480), kDepth(320, 240);

const Thing* nearest(const std::vector<Thing>& things, float x, float y, float within) {
  const Thing* best = nullptr;
  float bd = within;
  for (const auto& t : things) {
    const float d = std::hypot(t.x - x, t.y - y);
    if (d <= bd) {
      bd = d;
      best = &t;
    }
  }
  return best;
}

const tifa::Quality* quality(const tifa::Sighting& s, const std::string& key) {
  for (const auto& q : s.qualities)
    if (q.key == key) return &q;
  return nullptr;
}

// ---------------------------------------------------------------- faces

std::string models_dir() {
  const char* env = std::getenv("TIFA_FACE_MODELS");
  return env ? std::string(env) : std::string(TIFA_SOURCE_DIR) + "/models";
}
bool readable(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return f.good();
}
std::string sample(const std::string& name) {
  std::vector<std::string> dirs;
  if (const char* env = std::getenv("TIFA_OPENCV_SAMPLES")) dirs.push_back(env);
  dirs.push_back(std::string(TIFA_SOURCE_DIR) + "/models");
  dirs.push_back(std::string(TIFA_SOURCE_DIR) + "/../ocv/src/samples/data");
  for (const auto& d : dirs)
    if (readable(d + "/" + name)) return d + "/" + name;
  return "";
}
tifa::eyes::Config face_config() {
  tifa::eyes::Config cfg;
  cfg.yunet_model = models_dir() + "/face_detection_yunet_2023mar.onnx";
  cfg.sface_model = models_dir() + "/face_recognition_sface_2021dec.onnx";
  return cfg;
}
// The faces can be tested here: the models and the two pictures are at hand.
bool faces_at_hand() {
  const auto cfg = face_config();
  if (readable(cfg.yunet_model) && readable(cfg.sface_model) && !sample("lena.jpg").empty() && !sample("messi5.jpg").empty()) return true;
  std::printf("  skipped: no face models in %s, or no lena.jpg and messi5.jpg (set TIFA_FACE_MODELS and TIFA_OPENCV_SAMPLES)\n",
              models_dir().c_str());
  g_skipped++;
  return false;
}
// The photo turned about its upright axis: the far side narrows.
cv::Mat turned(const cv::Mat& img, float deg) {
  const float a = deg * 3.14159265f / 180.f, w = static_cast<float>(img.cols), h = static_cast<float>(img.rows);
  const float left = 0.5f * w * (1.f - std::cos(a)), right = w - left, shrink = 0.25f * std::sin(a);
  const std::vector<cv::Point2f> src = {{0, 0}, {w, 0}, {w, h}, {0, h}};
  const std::vector<cv::Point2f> dst = {{left, h * shrink}, {right, 0}, {right, h}, {left, h * (1.f - shrink)}};
  cv::Mat out;
  cv::warpPerspective(img, out, cv::getPerspectiveTransform(src, dst), img.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(90, 90, 90));
  return out;
}
// A face from a photo, cut out with some room round it, to wear on a pillar.
cv::Mat face_from(tifa::eyes::FaceBook& fb, const cv::Mat& photo) {
  const auto found = fb.find(photo);
  if (found.empty()) return cv::Mat();
  cv::Rect r = found[0].box;
  r.x -= r.width / 4;
  r.width += r.width / 2;
  r.y -= r.height / 4;
  r.height += r.height / 3;
  r &= cv::Rect(0, 0, photo.cols, photo.rows);
  return photo(r).clone();
}

// ---------------------------------------------------------------- the text world, through the eyes

cv::Vec3b paint(const std::string& color, bool person) {
  if (color == "silver") return {205, 200, 195};
  if (color == "red") return {40, 40, 210};
  if (color == "black") return {25, 25, 25};
  if (color == "brown") return {40, 90, 150};
  if (color == "blue") return {200, 90, 40};
  if (color == "white") return {245, 245, 245};
  return person ? cv::Vec3b(70, 140, 70) : cv::Vec3b(128, 128, 128);
}

// What one room of the text world looks like: each thing's shape, colour,
// size and warmth made solid. Size is half its biggest extent, in metres:
// its height for a box, so that no box is wider than 0.7 m (the text world
// lets her stand half a metre from a thing's centre to touch it).
synth::Scene scene_of(const sim::World& w, int place, float room = 10.f) {
  synth::Scene sc;
  sc.x0 = static_cast<float>(place) * room;
  sc.x1 = sc.x0 + room;
  for (int i = 0; i < w.count(); ++i) {
    const sim::Object& o = w.object(i);
    if (static_cast<int>(o.x / room) != place) continue;
    std::string form = "box", color;
    float size = 0.4f, warm = 0.3f;
    for (const auto& q : o.far_qualities) {
      if (q.key == "shape") form = q.tag;
      if (q.key == "color") color = q.tag;
      if (q.key == "size") size = q.num;
    }
    for (const auto& q : o.near_qualities)
      if (q.key == "temperature") warm = q.num;
    const cv::Vec3b bgr = paint(color, o.person);
    if (form == "round") sc.shapes.push_back(shape(synth::Shape::Ball, o.x, o.y, 2.f * size, 2.f * size, 2.f * size, bgr, warm));
    else if (form == "upright") sc.shapes.push_back(shape(synth::Shape::Pillar, o.x, o.y, size < 0.6f ? 0.35f : 0.45f, 0.f, 2.f * size, bgr, warm));
    else if (form == "flat") sc.shapes.push_back(shape(synth::Shape::Plate, o.x, o.y, 2.f * size, 2.f * size, 0.08f, bgr, warm));
    else sc.shapes.push_back(shape(synth::Shape::Box, o.x, o.y, (std::min)(0.7f, 2.f * size), (std::min)(0.7f, 2.f * size), 2.f * size, bgr, warm));
  }
  return sc;
}

// What the body knows that the eyes cannot see yet (as Unity's TifaEntity).
std::vector<tifa::eyes::Hint> hints_of(const sim::World& w, int place, float room = 10.f) {
  std::vector<tifa::eyes::Hint> out;
  for (int i = 0; i < w.count(); ++i) {
    const sim::Object& o = w.object(i);
    if (static_cast<int>(o.x / room) != place) continue;
    tifa::eyes::Hint h;
    h.x = o.x;
    h.y = o.y;
    h.person = o.person;
    h.dock = o.dock;
    if (o.person) {
      h.state = o.state;
      h.face = o.name;
    }
    for (const auto& q : o.far_qualities) {
      if (q.key == "age") h.age = q.tag;
      if (q.key == "sex") h.sex = q.tag;
      if (q.key == "finish" || q.key == "detail") h.details.push_back(q);
    }
    out.push_back(h);
  }
  return out;
}

// How near the floor comes into view: where the lowest row of pixels meets it.
float closest_of(const Camera& cam, int rows) {
  const tifa::eyes::Vec3 low = tifa::eyes::normalized(cam.ray(0.5f * 320.f, static_cast<float>(rows) - 0.5f, 320, rows));
  if (low.z >= -1e-3f) return 1e9f;
  const float t = -cam.pos.z / low.z;
  return std::hypot(low.x * t, low.y * t);
}

// One life in the text world, seen only through the eyes: each tick the
// room is rendered from her head, the eyes read it, the body adds its
// hints, and the mind gets that in place of the world's own sightings. Her
// head turns to where she looks, up to 72 degrees a tick (360 a second).
struct EyesLife {
  sim::World& world;
  tifa::Mind& mind;
  Eyes eyes;
  float hx = 1.f, hy = 0.f;  // which way the head faces
  bool looking = false;
  float lx = 0.f, ly = 0.f;
  int frames = 0, focused = 0;
  // Pass the tracker's velocity on to the mind, as TifaEyes.cs does
  // (iteration 11): metres a second to units a tick.
  bool velocity = false;
  EyesLife(sim::World& w, tifa::Mind& m) : world(w), mind(m) {}
  tifa::Intent step() {
    tifa::Observation obs = world.observe();
    const synth::Scene sc = scene_of(world, obs.place);
    const Camera cam = Camera::looking_at(world.x(), world.y(), 1.f, world.x() + 3.f * hx, world.y() + 3.f * hy, 0.4f, 90.f);
    Frame f = synth::frame_of(sc, cam, looking, lx, ly, cv::Size(320, 240), cv::Size(320, 240));
    f.dt = 0.2;
    Snapshot snap = eyes.see(f);
    tifa::eyes::add_hints(snap, hints_of(world, obs.place));
    frames++;
    focused += snap.focus >= 0 ? 1 : 0;
    obs.sightings = snap.sightings;
    if (velocity)
      for (size_t i = 0; i < obs.sightings.size() && i < snap.vx.size(); ++i) {
        if (snap.vx[i] == 0.f && snap.vy[i] == 0.f) continue;  // iteration 15: no velocity until the tracker's evidence is in
        obs.sightings[i].has_velocity = true;
        obs.sightings[i].vx = snap.vx[i] * static_cast<float>(f.dt);
        obs.sightings[i].vy = snap.vy[i] * static_cast<float>(f.dt);
      }
    obs.view.known = true;
    obs.view.dx = hx;
    obs.view.dy = hy;
    obs.view.fov = 90.f;
    obs.view.closest = closest_of(cam, 240);
    const tifa::Intent in = mind.tick(obs);
    world.apply(in);
    if (in.looks) {
      looking = true;
      lx = in.look_x;
      ly = in.look_y;
      const float want = std::atan2(ly - world.y(), lx - world.x()), now = std::atan2(hy, hx);
      float turn = want - now;
      while (turn > 3.14159265f) turn -= 6.2831853f;
      while (turn < -3.14159265f) turn += 6.2831853f;
      const float most = 72.f * 3.14159265f / 180.f;
      const float a = now + (std::max)(-most, (std::min)(most, turn));
      if (std::hypot(lx - world.x(), ly - world.y()) > 0.3f) {
        hx = std::cos(a);
        hy = std::sin(a);
      }
    }
    return in;
  }
};

// ---------------------------------------------------------------- finding things

TEST(everything_standing_up_off_the_floor_is_found_and_placed) {
  Eyes eyes;
  const synth::Scene room = the_room();
  const Frame f = synth::frame_of(room, head(1.5f, 5.f, 6.f, 5.5f), false, 0.f, 0.f, kColor, kDepth);
  const auto things = eyes.detect(f);
  CHECK_MSG(things.size() == room.shapes.size(), std::to_string(things.size()) + " things");
  for (const auto& s : room.shapes) {
    const Thing* t = nearest(things, s.x, s.y, 0.15f);
    CHECK_MSG(t != nullptr, fmt("nothing found within 0.15 of (%.1f, %.1f)", s.x, s.y));
  }
  // At the coarse 160 by 120 depth too.
  const Frame coarse = synth::frame_of(room, head(1.5f, 5.f, 6.f, 5.5f), false, 0.f, 0.f, kColor, cv::Size(160, 120));
  const auto coarse_things = eyes.detect(coarse);
  int placed = 0;
  for (const auto& s : room.shapes) placed += nearest(coarse_things, s.x, s.y, 0.2f) ? 1 : 0;
  CHECK_MSG(coarse_things.size() == room.shapes.size() && placed == 6, std::to_string(coarse_things.size()));
}

TEST(the_room_is_not_a_thing) {
  // Walls and floor, from all sides and close up to a wall: nothing.
  Eyes eyes;
  synth::Scene empty;
  int found = 0;
  for (float a = 0.f; a < 6.28f; a += 0.5f) {
    const Frame f = synth::frame_of(empty, head(5.f, 5.f, 5.f + 3.f * std::cos(a), 5.f + 3.f * std::sin(a)), false, 0.f, 0.f, kColor, kDepth);
    found += static_cast<int>(eyes.detect(f).size());
  }
  const Frame wall = synth::frame_of(empty, head(1.2f, 5.f, 0.f, 5.f, 1.f), false, 0.f, 0.f, kColor, kDepth);
  found += static_cast<int>(eyes.detect(wall).size());
  // The same without telling the eyes where the room ends: a wall is still the room.
  Frame no_extent = synth::frame_of(empty, head(2.f, 5.f, 0.f, 5.f, 1.f), false, 0.f, 0.f, kColor, kDepth);
  no_extent.extent.known = false;
  found += static_cast<int>(eyes.detect(no_extent).size());
  CHECK_MSG(found == 0, std::to_string(found));
}

TEST(two_things_side_by_side_are_two_things) {
  // A box just behind another, overlapping in view: the jump in depth splits them.
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 5.f, 5.f, 0.6f, 0.6f, 0.6f, {40, 40, 200}));
  s.shapes.push_back(shape(synth::Shape::Box, 5.9f, 5.3f, 0.6f, 0.6f, 1.0f, {200, 90, 40}));
  const auto things = eyes.detect(synth::frame_of(s, head(2.f, 5.f, 5.5f, 5.1f), false, 0.f, 0.f, kColor, kDepth));
  CHECK_MSG(things.size() == 2, std::to_string(things.size()));
  CHECK(nearest(things, 5.f, 5.f, 0.2f) && nearest(things, 5.9f, 5.3f, 0.25f));
}

// ---------------------------------------------------------------- focus and periphery

TEST(in_focus_a_thing_is_read_whole_and_the_rest_roughly) {
  Eyes eyes;
  const Camera cam = head(1.5f, 5.f, 6.f, 5.5f);
  const Snapshot snap = eyes.see(synth::frame_of(the_room(), cam, true, 6.f, 4.f, kColor, kDepth));  // looking at the stove
  CHECK(snap.focus >= 0);
  if (snap.focus < 0) return;
  const tifa::Sighting& stove = snap.sightings[static_cast<size_t>(snap.focus)];
  CHECK(std::hypot(stove.x - 6.f, stove.y - 4.f) < 0.15f);
  const float d = std::hypot(stove.x - cam.pos.x, stove.y - cam.pos.y);
  for (const char* key : {"kind", "shape", "color", "size", "temperature"}) {
    const tifa::Quality* q = quality(stove, key);
    CHECK_MSG(q && q->confidence >= tifa::kSeenClearly, key);
  }
  const tifa::Quality* t = quality(stove, "temperature");
  CHECK(t && std::fabs(t->num - 0.95f) < 0.02f && std::fabs(t->confidence - (0.9f - 0.06f * (d - 2.5f))) < 0.02f);
  CHECK(quality(stove, "kind")->tag == "object" && quality(stove, "shape")->tag == "box" && quality(stove, "color")->tag == "silver");
  CHECK(std::fabs(quality(stove, "size")->num - 0.6f) < 0.08f);
  // The rest of the room: roughly, never clearly, and no temperature.
  for (size_t i = 0; i < snap.sightings.size(); ++i) {
    if (static_cast<int>(i) == snap.focus) continue;
    bool rough = true;
    for (const auto& q : snap.sightings[i].qualities) rough = rough && q.confidence < tifa::kSeenClearly && q.confidence >= tifa::kGlimpsed;
    CHECK(rough && !quality(snap.sightings[i], "temperature") && quality(snap.sightings[i], "kind")->confidence == 0.5f);
  }
  // Looking where nothing is, or nowhere: nothing in focus.
  Eyes e2;
  CHECK(e2.see(synth::frame_of(the_room(), cam, true, 2.5f, 8.5f, kColor, kDepth)).focus == -1);
  CHECK(e2.see(synth::frame_of(the_room(), cam, false, 0.f, 0.f, kColor, kDepth)).focus == -1);
}

TEST(shapes_colours_and_sizes_are_read_in_her_terms) {
  // Each thing in focus from three metres off: her words for shape and
  // colour, and size as half its biggest extent.
  struct Want {
    float x, y;
    const char* shape;
    const char* color;
    float size;
  };
  const Want wants[] = {{5.f, 6.f, "round", "red", 0.2f},     {6.f, 4.f, "box", "silver", 0.6f},  {7.f, 7.f, "upright", "green", 0.875f},
                        {3.5f, 3.5f, "flat", "black", 0.4f},  {4.5f, 7.5f, "box", "brown", 0.5f}, {8.f, 5.f, "round", "blue", 0.3f}};
  for (const auto& w : wants) {
    Eyes eyes;
    const float ang = std::atan2(5.f - w.y, 1.f - w.x);
    const Camera cam = head(w.x + 3.f * std::cos(ang), w.y + 3.f * std::sin(ang), w.x, w.y);
    const Snapshot snap = eyes.see(synth::frame_of(the_room(), cam, true, w.x, w.y, kColor, kDepth));
    CHECK_MSG(snap.focus >= 0, w.color);
    if (snap.focus < 0) continue;
    const tifa::Sighting& s = snap.sightings[static_cast<size_t>(snap.focus)];
    const tifa::Quality *sh = quality(s, "shape"), *co = quality(s, "color"), *sz = quality(s, "size");
    CHECK_MSG(sh && sh->tag == w.shape && sh->confidence >= tifa::kSeenClearly, std::string(w.shape) + ": " + (sh ? sh->tag + fmt(" %.2f", sh->confidence) : "none"));
    CHECK_MSG(co && co->tag == w.color && co->confidence >= tifa::kSeenClearly, std::string(w.color) + ": " + (co ? co->tag : "none"));
    CHECK_MSG(sz && std::fabs(sz->num - w.size) < 0.08f, std::string(w.color) + fmt(": size %.2f", sz ? sz->num : -1.f));
  }
  // The person: kind person by build (no face to see), clearly enough to count.
  Eyes eyes;
  const Snapshot snap = eyes.see(synth::frame_of(the_room(), head(4.5f, 6.f, 7.f, 7.f), true, 7.f, 7.f, kColor, kDepth));
  CHECK(snap.focus >= 0 && quality(snap.sightings[static_cast<size_t>(snap.focus)], "kind")->tag == "person" &&
        quality(snap.sightings[static_cast<size_t>(snap.focus)], "kind")->confidence >= tifa::kSeenClearly);
  // A box turned 45 degrees is as big as one seen face-on.
  float sizes[2] = {0.f, 0.f};
  for (int k = 0; k < 2; ++k) {
    synth::Scene s;
    s.shapes.push_back(shape(synth::Shape::Box, 5.f, 5.f, 0.8f, 0.8f, 0.5f, {40, 90, 150}, 0.3f, k == 0 ? 0.f : 45.f));
    Eyes e;
    const Snapshot sn = e.see(synth::frame_of(s, head(2.f, 5.f, 5.f, 5.f), true, 5.f, 5.f, kColor, kDepth));
    if (sn.focus >= 0) sizes[k] = quality(sn.sightings[static_cast<size_t>(sn.focus)], "size")->num;
  }
  CHECK_MSG(std::fabs(sizes[0] - 0.4f) < 0.05f && std::fabs(sizes[1] - 0.4f) < 0.05f, fmt("%.2f %.2f", sizes[0], sizes[1]));
  // Too few pixels to see its faces (a ball far off at 160 by 120): its shape is doubtful.
  Eyes faraway;
  const Snapshot sn = faraway.see(synth::frame_of(the_room(), head(1.5f, 5.f, 5.f, 6.f), true, 5.f, 6.f, kColor, cv::Size(160, 120)));
  CHECK(sn.focus >= 0 && quality(sn.sightings[static_cast<size_t>(sn.focus)], "shape")->confidence < tifa::kSeenClearly);
}

TEST(a_colour_word_that_turns_with_the_light_is_doubtful) {
  // Tifa on the Quest, phase 2: on the headset a greyish pink box read pink
  // from one side and grey from the other, up close, and each visit made two
  // new things of it, about forty in seventeen minutes. A word that changes
  // when the line between grey and a colour moves a little either way is
  // doubtful.
  float share = 0.f;
  bool steady = true;
  const std::vector<cv::Vec3b> greyish_pink(40, cv::Vec3b(180, 180, 215));  // BGR; saturation 0.16
  const std::vector<cv::Vec3b> pinkish_grey(40, cv::Vec3b(172, 172, 215));  // saturation 0.20
  CHECK(tifa::eyes::color_of(greyish_pink, share, steady) == "silver" && !steady);
  CHECK(tifa::eyes::color_of(pinkish_grey, share, steady) == "pink" && !steady);
  CHECK(tifa::eyes::color_of(std::vector<cv::Vec3b>(40, cv::Vec3b(40, 40, 200)), share, steady) == "red" && steady);
  CHECK(tifa::eyes::color_of(std::vector<cv::Vec3b>(40, cv::Vec3b(150, 150, 150)), share, steady) == "silver" && steady);
  CHECK(tifa::eyes::color_of(std::vector<cv::Vec3b>(40, cv::Vec3b(150, 90, 40)), share, steady) == "blue" && steady);
  // In focus, a doubtful word goes out at a glimpse's confidence, below what
  // the mind takes as seen clearly; a steady one as before.
  Thing t;
  t.focus = true;
  t.color = "pink";
  t.color_share = 1.f;
  t.color_steady = false;
  const tifa::Sighting doubtful = tifa::eyes::to_sighting(t);
  CHECK(quality(doubtful, "color") != nullptr && quality(doubtful, "color")->confidence < tifa::kSeenClearly);
  t.color_steady = true;
  const tifa::Sighting clear = tifa::eyes::to_sighting(t);
  CHECK(quality(clear, "color") != nullptr && quality(clear, "color")->confidence >= tifa::kSeenClearly);
  // The tracker holds no such word against a thing: the box read silver,
  // then pink a step on, keeps its track, which a silver thing a little
  // further off would have taken for the colour alone; and the track keeps
  // the steady word.
  tifa::eyes::Config cfg;
  tifa::eyes::Tracker tracker(cfg);
  auto thing = [](float x, float y, const char* color, bool sure) {
    Thing th;
    th.x = x;
    th.y = y;
    th.distance = 4.f;
    th.height = th.footprint = 1.f;
    th.color = color;
    th.color_steady = sure;
    return th;
  };
  std::vector<Thing> first = {thing(5.f, 5.f, "silver", true)};
  tracker.update(first, 0.2, head(1.f, 5.f, 5.f, 5.f), 160, 120);
  std::vector<Thing> second = {thing(5.2f, 5.f, "pink", false), thing(5.5f, 5.f, "silver", true)};
  tracker.update(second, 0.2, head(1.f, 5.f, 5.f, 5.f), 160, 120);
  CHECK_MSG(first[0].track > 0 && second[0].track == first[0].track && second[1].track != first[0].track,
            fmt("%d: %d %d", first[0].track, second[0].track, second[1].track));
  bool kept = false;
  for (const auto& tr : tracker.tracks()) kept = kept || (tr.id == first[0].track && tr.color == "silver");
  CHECK(kept);
}

TEST(a_heat_view_reads_warmth_less_surely_further_off) {
  float conf[3] = {0.f, 0.f, 0.f};
  const float dists[3] = {2.f, 5.f, 8.f};
  for (int k = 0; k < 3; ++k) {
    synth::Scene s;
    s.shapes.push_back(shape(synth::Shape::Box, 9.f, 5.f, 0.6f, 0.6f, 0.9f, {205, 200, 195}, 0.95f));
    Eyes eyes;
    const Snapshot snap = eyes.see(synth::frame_of(s, head(9.f - dists[k], 5.f, 9.f, 5.f), true, 9.f, 5.f, kColor, kDepth));
    if (snap.focus < 0) continue;
    const tifa::Quality* t = quality(snap.sightings[static_cast<size_t>(snap.focus)], "temperature");
    CHECK(t && std::fabs(t->num - 0.95f) < 0.02f);
    conf[k] = t ? t->confidence : 0.f;
  }
  // Sure close up (as a near quality is), less sure the further off.
  CHECK_MSG(std::fabs(conf[0] - 0.9f) < 0.01f && conf[1] < conf[0] && conf[2] < conf[1] && conf[1] >= tifa::kSeenClearly && conf[2] < tifa::kSeenClearly,
            fmt("%.2f %.2f %.2f", conf[0], conf[1], conf[2]));
}

// ---------------------------------------------------------------- tracking

TEST(tracks_keep_their_ids_from_frame_to_frame_and_through_a_turn_of_the_head) {
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 6.f, 3.f, 0.6f, 0.6f, 0.6f, {40, 90, 150}));
  s.shapes.push_back(shape(synth::Shape::Ball, 5.f, 3.f, 0.4f, 0.4f, 0.4f, {40, 40, 210}));
  const Camera ahead = head(1.f, 5.f, 6.f, 5.f), away = head(1.f, 5.f, 1.f, 9.f);
  int box_id = -1, ball_id = -1;
  bool ball_kept = true;
  float vx = 0.f, vy = 0.f;
  for (int k = 0; k < 8; ++k) {
    s.shapes[1].y = 3.f + 0.4f * static_cast<float>(k);  // the ball rolls 2 m a second across the room
    Frame f = synth::frame_of(s, ahead, false, 0.f, 0.f, kColor, kDepth);
    f.dt = 0.2;
    eyes.see(f);
    for (const auto& t : eyes.last_things()) {
      if (std::hypot(t.x - 6.f, t.y - 3.f) < 0.3f) box_id = box_id < 0 ? t.track : box_id;
      if (std::hypot(t.x - 5.f, t.y - s.shapes[1].y) < 0.3f) {
        if (ball_id < 0) ball_id = t.track;
        ball_kept = ball_kept && t.track == ball_id;
        vx = t.vx;
        vy = t.vy;
      }
    }
  }
  CHECK(box_id > 0 && ball_id > 0 && box_id != ball_id && ball_kept);
  CHECK_MSG(std::fabs(vx) < 0.4f && std::fabs(vy - 2.f) < 0.4f, fmt("v = (%.2f, %.2f)", vx, vy));
  // The head turns away for two seconds and back: the box is the same track.
  for (int k = 0; k < 10; ++k) {
    Frame f = synth::frame_of(s, away, false, 0.f, 0.f, kColor, kDepth);
    eyes.see(f);
  }
  s.shapes.pop_back();
  s.shapes.push_back(shape(synth::Shape::Pillar, 4.f, 6.f, 0.4f, 0.4f, 0.6f, {200, 90, 40}));  // something new meanwhile
  eyes.see(synth::frame_of(s, ahead, false, 0.f, 0.f, kColor, kDepth));
  int box_again = -1, pot = -1;
  for (const auto& t : eyes.last_things()) {
    if (std::hypot(t.x - 6.f, t.y - 3.f) < 0.3f) box_again = t.track;
    if (std::hypot(t.x - 4.f, t.y - 6.f) < 0.3f) pot = t.track;
  }
  CHECK_MSG(box_again == box_id, std::to_string(box_again) + " vs " + std::to_string(box_id));
  CHECK(pot > 0 && pot != box_id && pot != ball_id);
}

TEST(something_coming_at_her_shows_in_its_velocity) {
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Ball, 8.f, 5.f, 0.4f, 0.4f, 0.4f, {40, 40, 210}));
  const Camera cam = head(1.f, 5.f, 6.f, 5.f);
  float vx = 0.f, vy = 0.f;
  for (int k = 0; k < 6; ++k) {
    s.shapes[0].x = 8.f - 0.8f * static_cast<float>(k);  // 0.8 m a tick toward her (4 m a second)
    Frame f = synth::frame_of(s, cam, true, s.shapes[0].x, 5.f, kColor, kDepth);
    f.dt = 0.2;
    const Snapshot snap = eyes.see(f);
    if (!snap.sightings.empty()) {
      vx = snap.vx[0];
      vy = snap.vy[0];
    }
  }
  CHECK_MSG(vx < -3.2f && std::fabs(vy) < 0.4f, fmt("v = (%.2f, %.2f)", vx, vy));
}

// ---------------------------------------------------------------- evidence for motion (iteration 15)

TEST(a_still_big_box_at_the_edge_of_the_view_while_the_head_turns_never_seems_to_move) {
  // A big box (1 m) seen while her head turns past it and back, so that it
  // runs off the edge of the view: its readings are cut by the edge (said so
  // on each), its track is the same throughout, and its velocity stays
  // nothing. In the user's Unity room such a box was read as coming at Jo.
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 4.f, 6.5f, 1.0f, 1.0f, 1.0f, {150, 80, 40}));
  int id = -1, cut = 0, seen = 0;
  bool same = true;
  float worst = 0.f;
  for (int k = 0; k < 24; ++k) {
    const int j = k < 12 ? k : 23 - k;  // out and back: the box from the middle of the view off its edge
    const float a = (26.6f - 6.f * static_cast<float>(j)) * 3.14159265f / 180.f;
    const Camera cam = head(1.f, 5.f, 1.f + 4.f * std::cos(a), 5.f + 4.f * std::sin(a));
    Frame f = synth::frame_of(s, cam, false, 0.f, 0.f, kColor, kDepth);
    f.dt = 0.2;
    const Snapshot snap = eyes.see(f);
    for (size_t i = 0; i < snap.sightings.size(); ++i) {
      if (std::hypot(snap.sightings[i].x - 4.f, snap.sightings[i].y - 6.5f) > 1.0f) continue;
      seen++;
      cut += snap.sightings[i].cut ? 1 : 0;
      if (id < 0) id = snap.tracks[i];
      same = same && snap.tracks[i] == id && snap.sightings[i].track == id;
      worst = (std::max)(worst, std::hypot(snap.vx[i], snap.vy[i]));
    }
  }
  CHECK_MSG(seen >= 8 && cut >= 2, std::to_string(seen) + " seen, " + std::to_string(cut) + " cut");
  CHECK(id > 0 && same);
  CHECK_MSG(worst == 0.f, fmt("%.2f m/s", worst));
}

TEST(a_jump_of_the_eyes_is_a_glitch_and_motion_is_believed_after_three_steps) {
  // A box whose reading jumps half a metre once and stays (a new side of it):
  // its velocity stays nothing. A ball rolling 2 m a second: nothing for its
  // first three frames, its velocity from the fourth, when three steps agree.
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 6.f, 3.f, 0.6f, 0.6f, 0.6f, {40, 90, 150}));
  s.shapes.push_back(shape(synth::Shape::Ball, 5.f, 6.f, 0.4f, 0.4f, 0.4f, {40, 40, 210}));
  const Camera cam = head(1.f, 5.f, 6.f, 5.f);
  float box_worst = 0.f;
  std::vector<float> ball_v;
  for (int k = 0; k < 8; ++k) {
    if (k == 3) s.shapes[0].x = 6.5f;  // the jump, once
    s.shapes[1].y = 6.f - 0.4f * static_cast<float>(k);
    Frame f = synth::frame_of(s, cam, false, 0.f, 0.f, kColor, kDepth);
    f.dt = 0.2;
    const Snapshot snap = eyes.see(f);
    for (size_t i = 0; i < snap.sightings.size(); ++i) {
      if (std::hypot(snap.sightings[i].x - s.shapes[0].x, snap.sightings[i].y - 3.f) < 0.5f) box_worst = (std::max)(box_worst, std::hypot(snap.vx[i], snap.vy[i]));
      if (std::hypot(snap.sightings[i].x - 5.f, snap.sightings[i].y - s.shapes[1].y) < 0.4f) ball_v.push_back(snap.vy[i]);
    }
  }
  CHECK_MSG(box_worst == 0.f, fmt("%.2f m/s", box_worst));
  CHECK(ball_v.size() == 8);
  if (ball_v.size() == 8) {
    CHECK_MSG(ball_v[0] == 0.f && ball_v[1] == 0.f && ball_v[2] == 0.f, fmt("%.2f %.2f %.2f", ball_v[0], ball_v[1], ball_v[2]));
    CHECK_MSG(ball_v[3] < -1.6f && ball_v[7] < -1.6f && ball_v[7] > -2.4f, fmt("%.2f %.2f", ball_v[3], ball_v[7]));
  }
}

TEST(a_reading_cut_by_the_edge_is_said_so_on_the_wire_and_the_mind_reads_it) {
  // The answer to the body marks a thing that runs off the edge of the view
  // "cut", with its track; the mind reads both (a step to or from a cut
  // reading is no evidence of motion: the mind's tests).
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 3.f, 7.6f, 1.0f, 1.0f, 1.0f, {150, 80, 40}));
  const Camera cam = head(1.f, 5.f, 5.f, 5.f);  // the box at the left edge of the view
  Frame f = synth::frame_of(s, cam, false, 0.f, 0.f, kColor, kDepth);
  f.dt = 0.2;
  const Snapshot snap = eyes.see(f);
  bool any_cut = false;
  for (const auto& si : snap.sightings) any_cut = any_cut || si.cut;
  CHECK(any_cut);
  const std::string line = tifa::eyes::wire::reply(snap);
  CHECK_MSG(line.find("\"cut\":true") != std::string::npos, line.substr(0, 200));
  tifa::json::Value v;
  std::string err;
  CHECK(tifa::json::Value::parse(line, v, err));
  tifa::json::Value obs = tifa::json::Value::object();
  obs.set("t", 1).set("place", 0).set("x", 1.0).set("y", 5.0).set("sightings", v["sightings"]).set("body", tifa::json::Value::object());
  tifa::Observation o;
  CHECK(tifa::observation_from_json(obs, o, err));
  bool read_cut = false;
  for (const auto& si : o.sightings) read_cut = read_cut || (si.cut && si.track > 0);
  CHECK_MSG(read_cut, err);
}

TEST(the_eyes_say_how_far_a_things_nearest_part_is) {
  // Tifa on the Quest 13: a hand reaches a thing's surface, not its middle.
  // The eyes measure how far the nearest part of each thing is from the
  // camera, on the floor, and say so ("nearest"); where its middle is stays
  // their guess from that and from how wide it looks.
  Eyes eyes;
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Box, 4.f, 5.f, 1.0f, 1.0f, 1.0f, {150, 80, 40}));  // its near face 2.5 m from her, its middle 3
  Frame f = synth::frame_of(s, head(1.f, 5.f, 4.f, 5.f), false, 0.f, 0.f, kColor, kDepth);
  f.dt = 0.2;
  const auto things = eyes.detect(f);
  CHECK_MSG(things.size() == 1, std::to_string(things.size()));
  if (!things.empty()) {
    CHECK_MSG(std::fabs(things[0].nearest - 2.5f) < 0.08f, fmt("nearest %.2f, distance %.2f", things[0].nearest, things[0].distance));
    CHECK_MSG(things[0].distance > things[0].nearest + 0.3f, fmt("nearest %.2f, distance %.2f", things[0].nearest, things[0].distance));
  }
  // A ball 0.4 across, its middle 2 m off: its nearest part 1.8 m off.
  {
    Eyes e2;
    synth::Scene b;
    b.shapes.push_back(shape(synth::Shape::Ball, 3.f, 5.f, 0.4f, 0.4f, 0.4f, {40, 40, 220}));
    const auto balls = e2.detect(synth::frame_of(b, head(1.f, 5.f, 3.f, 5.f), false, 0.f, 0.f, kColor, kDepth));
    CHECK_MSG(balls.size() == 1 && std::fabs(balls[0].nearest - 1.8f) < 0.08f, balls.empty() ? std::string("no ball") : fmt("nearest %.2f", balls[0].nearest));
  }
  // On the wire, and read by the mind as the sighting's nearest.
  const Snapshot snap = eyes.see(f);
  const std::string line = tifa::eyes::wire::reply(snap);
  CHECK_MSG(line.find("\"nearest\":") != std::string::npos, line.substr(0, 240));
  tifa::json::Value v;
  std::string err;
  CHECK(tifa::json::Value::parse(line, v, err));
  tifa::json::Value obs = tifa::json::Value::object();
  obs.set("t", 1).set("place", 0).set("x", 1.0).set("y", 5.0).set("sightings", v["sightings"]).set("body", tifa::json::Value::object());
  tifa::Observation o;
  CHECK_MSG(tifa::observation_from_json(obs, o, err), err);
  CHECK_MSG(o.sightings.size() == 1 && std::fabs(o.sightings[0].nearest - 2.5f) < 0.08f, o.sightings.empty() ? std::string("none") : fmt("%.2f", o.sightings[0].nearest));
  // Right up against a box with the head level, the box runs off the bottom
  // of the frame: its nearest part is under the view, and nothing is said of
  // how far it is (the mind goes by what the eyes measured from further off).
  {
    Eyes e3;
    synth::Scene c;
    c.shapes.push_back(shape(synth::Shape::Box, 1.9f, 5.f, 1.0f, 1.0f, 1.0f, {150, 80, 40}));  // its near face 0.4 m from her
    Frame g = synth::frame_of(c, head(1.f, 5.f, 1.9f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
    g.dt = 0.2;
    const auto close = e3.detect(g);
    CHECK_MSG(!close.empty(), "the box up close was not found");
    for (const auto& t : close) CHECK_MSG(t.nearest < 0.f, fmt("nearest %.2f said of a thing cut at the bottom", t.nearest));
    const std::string up_close = tifa::eyes::wire::reply(e3.see(g));
    CHECK_MSG(up_close.find("\"nearest\":") == std::string::npos, up_close.substr(0, 240));
  }
}

// ---------------------------------------------------------------- faces

TEST(faces_are_found_told_apart_and_doubted_when_far_or_side_on) {
  if (!faces_at_hand()) return;
  Eyes eyes(face_config());
  std::string err;
  CHECK_MSG(eyes.load_faces(err), err);
  auto& fb = eyes.faces();
  const cv::Mat lena = cv::imread(sample("lena.jpg")), messi = cv::imread(sample("messi5.jpg"));
  const cv::Rect whole_lena(0, 0, lena.cols, lena.rows);
  tifa::eyes::FaceBook::Seen seen;
  // Seen face-on and clearly: someone new, filed under the name she was introduced by.
  CHECK(fb.look(lena, whole_lena, "lena", seen) && seen.is_new && seen.name == "lena" && seen.conf >= tifa::kSeenClearly);
  // Smaller, somewhere else in the picture: still her.
  cv::Mat smaller, canvas(480, 640, CV_8UC3, cv::Scalar(90, 90, 90));
  cv::resize(lena, smaller, cv::Size(), 0.6, 0.6);
  smaller.copyTo(canvas(cv::Rect(200, 100, smaller.cols, smaller.rows)));
  CHECK(fb.look(canvas, cv::Rect(0, 0, 640, 480), "", seen) && seen.name == "lena" && !seen.is_new);
  // Turned far to the side: a face, but too doubtful to say whose for sure.
  CHECK(fb.look(turned(lena, 65.f), whole_lena, "", seen) && seen.conf < tifa::kSeenClearly);
  // A small face far off (Messi's, 30 pixels): doubtful, and not filed.
  const size_t known = fb.gallery().size();
  CHECK(fb.look(messi, cv::Rect(0, 0, messi.cols, messi.rows), "", seen) && seen.conf < tifa::kSeenClearly && fb.gallery().size() == known);
  // The same face close up: someone else, filed as someone new.
  const auto messi_faces = fb.find(messi);
  CHECK(!messi_faces.empty());
  if (!messi_faces.empty()) {
    cv::Rect r = messi_faces[0].box;
    r.x -= r.width;
    r.y -= r.height;
    r.width *= 3;
    r.height *= 3;
    r &= cv::Rect(0, 0, messi.cols, messi.rows);
    cv::Mat big;
    cv::resize(messi(r), big, cv::Size(), 4.0, 4.0, cv::INTER_CUBIC);
    CHECK(fb.look(big, cv::Rect(0, 0, big.cols, big.rows), "", seen) && seen.is_new && seen.name == "person 1" && seen.conf >= tifa::kSeenClearly);
  }
  // On a person in the room: a face worn on a pillar, near the top. Across
  // the room, a face she has never seen is only a doubtful glimpse of
  // someone, not filed; close up it is Lena, clearly. (A face she knows is
  // told from further off than a new one is filed from.)
  const cv::Mat face = face_from(fb, lena);
  float conf_near = 0.f, conf_far = 1.f;
  std::string name_near;
  Eyes stranger(face_config());
  CHECK(stranger.load_faces(err));
  for (float d : {3.f, 1.2f}) {
    synth::Scene s;
    synth::Shape p = shape(synth::Shape::Pillar, 5.f, 5.f, 0.42f, 0.42f, 1.7f, {60, 60, 160}, 0.5f, 180.f);
    p.face = face;
    s.shapes.push_back(p);
    const Camera cam = Camera::looking_at(5.f - d, 5.f, 1.2f, 5.f, 5.f, 1.45f, 70.f);
    Eyes& who = d < 2.f ? eyes : stranger;
    who.see(synth::frame_of(s, cam, true, 5.f, 5.f, kColor, kDepth));
    for (const auto& t : who.last_things())
      if (t.focus) {
        if (d < 2.f) {
          conf_near = t.face_conf;
          name_near = t.face;
        } else {
          conf_far = t.face_conf;
        }
      }
  }
  CHECK_MSG(name_near == "lena" && conf_near >= tifa::kSeenClearly && conf_far < tifa::kSeenClearly && stranger.faces().gallery().empty(),
            name_near + fmt(" %.2f %.2f", conf_near, conf_far));
}

TEST(introductions_name_new_faces_and_the_gallery_keeps_them) {
  if (!faces_at_hand()) return;
  const cv::Mat lena = cv::imread(sample("lena.jpg"));
  std::string err;
  Eyes eyes(face_config());
  CHECK(eyes.load_faces(err));
  synth::Scene s;
  synth::Shape p = shape(synth::Shape::Pillar, 5.f, 5.f, 0.42f, 0.42f, 1.7f, {60, 60, 160}, 0.5f, 180.f);
  p.face = face_from(eyes.faces(), lena);
  s.shapes.push_back(p);
  const Camera cam = Camera::looking_at(3.8f, 5.f, 1.2f, 5.f, 5.f, 1.45f, 70.f);
  Frame f = synth::frame_of(s, cam, true, 5.f, 5.f, kColor, kDepth);
  f.names.push_back(Frame::Name{5.05f, 4.95f, "jo"});  // "this is Jo"
  Snapshot snap = eyes.see(f);
  CHECK(snap.focus >= 0 && quality(snap.sightings[0], "face") && quality(snap.sightings[0], "face")->tag == "jo");
  CHECK(quality(snap.sightings[0], "kind")->tag == "person" && quality(snap.sightings[0], "kind")->confidence >= 0.9f);
  const std::string path = "tifa-eyes-test-faces.json";
  CHECK_MSG(eyes.faces().save(path, err), err);
  // Another session: the gallery is read back, and nobody says who she is.
  Eyes later(face_config());
  CHECK(later.load_faces(err) && later.faces().load(path, err) && later.faces().gallery().size() == 1);
  snap = later.see(synth::frame_of(s, cam, true, 5.f, 5.f, kColor, kDepth));
  CHECK(snap.focus >= 0 && quality(snap.sightings[0], "face") && quality(snap.sightings[0], "face")->tag == "jo");
  std::remove(path.c_str());
}

// ---------------------------------------------------------------- the body's hints

TEST(what_the_body_knows_is_added_where_the_eyes_cannot_see) {
  // Jo (a capsule with no face to see), the dock and a polished pot. In
  // focus, Jo gets her state, age, sex and her name; the pot its finish only
  // when in focus; the dock is the dock either way.
  synth::Scene s;
  s.shapes.push_back(shape(synth::Shape::Pillar, 6.f, 5.f, 0.45f, 0.45f, 1.7f, {70, 140, 70}, 0.5f));
  s.shapes.push_back(shape(synth::Shape::Plate, 4.f, 3.f, 0.8f, 0.8f, 0.08f, {25, 25, 25}));
  s.shapes.push_back(shape(synth::Shape::Pillar, 5.f, 7.f, 0.4f, 0.4f, 0.6f, {200, 90, 40}));
  std::vector<tifa::eyes::Hint> hints(3);
  hints[0].x = 6.f;
  hints[0].y = 5.f;
  hints[0].person = true;
  hints[0].state = "hurt";
  hints[0].age = "adult";
  hints[0].sex = "female";
  hints[0].face = "jo";
  hints[1].x = 4.f;
  hints[1].y = 3.f;
  hints[1].dock = true;
  hints[2].x = 5.f;
  hints[2].y = 7.f;
  hints[2].details.push_back(tifa::Quality::Tag("finish", "polished"));
  const Camera cam = head(2.f, 5.f, 5.f, 5.f);
  auto by_place = [](const Snapshot& sn, float x, float y) -> const tifa::Sighting* {
    for (const auto& si : sn.sightings)
      if (std::hypot(si.x - x, si.y - y) < 0.3f) return &si;
    return nullptr;
  };
  Eyes eyes;
  Snapshot on_jo = eyes.see(synth::frame_of(s, cam, true, 6.f, 5.f, kColor, kDepth));
  tifa::eyes::add_hints(on_jo, hints);
  const tifa::Sighting *jo = by_place(on_jo, 6.f, 5.f), *dock = by_place(on_jo, 4.f, 3.f), *pot = by_place(on_jo, 5.f, 7.f);
  CHECK(jo && dock && pot);
  if (!jo || !dock || !pot) return;
  CHECK(quality(*jo, "state") && quality(*jo, "state")->tag == "hurt" && quality(*jo, "state")->confidence >= tifa::kSeenClearly);
  CHECK(quality(*jo, "age") && quality(*jo, "sex") && quality(*jo, "face") && quality(*jo, "face")->tag == "jo");
  CHECK(quality(*dock, "kind")->tag == "dock" && quality(*dock, "kind")->confidence < tifa::kSeenClearly);
  CHECK(!quality(*pot, "finish"));
  // Looking at the pot instead: its finish; Jo from the corner of her eye
  // shows only that she is hurt, roughly, and no face, age or sex.
  Snapshot on_pot = eyes.see(synth::frame_of(s, cam, true, 5.f, 7.f, kColor, kDepth));
  tifa::eyes::add_hints(on_pot, hints);
  jo = by_place(on_pot, 6.f, 5.f);
  pot = by_place(on_pot, 5.f, 7.f);
  CHECK(jo && pot);
  if (!jo || !pot) return;
  CHECK(quality(*pot, "finish") && quality(*pot, "finish")->tag == "polished");
  CHECK(quality(*jo, "state") && quality(*jo, "state")->confidence < tifa::kSeenClearly && !quality(*jo, "face") && !quality(*jo, "age"));
  CHECK(quality(*jo, "kind")->tag == "person");
  // Someone fine, out of focus: no state at all (only trouble shows from afar).
  hints[0].state = "normal";
  Snapshot calm = eyes.see(synth::frame_of(s, cam, true, 5.f, 7.f, kColor, kDepth));
  tifa::eyes::add_hints(calm, hints);
  jo = by_place(calm, 6.f, 5.f);
  CHECK(jo && !quality(*jo, "state"));
  // Someone lying down is still a person: the body says so, whatever the build.
  synth::Scene down;
  down.shapes.push_back(shape(synth::Shape::Box, 6.f, 5.f, 1.7f, 0.5f, 0.3f, {70, 140, 70}, 0.5f));
  std::vector<tifa::eyes::Hint> lying(1);
  lying[0].x = 6.f;
  lying[0].y = 5.f;
  lying[0].person = true;
  lying[0].state = "unconscious";
  Snapshot sd = eyes.see(synth::frame_of(down, cam, false, 0.f, 0.f, kColor, kDepth));
  tifa::eyes::add_hints(sd, lying);
  CHECK(sd.sightings.size() == 1 && quality(sd.sightings[0], "kind")->tag == "person" && quality(sd.sightings[0], "state") &&
        quality(sd.sightings[0], "state")->tag == "unconscious");
}

// ---------------------------------------------------------------- the wire

TEST(the_eyes_see_the_inner_corner_of_a_room_that_goes_round_a_corner_pointing_at_her) {
  // Quest 4: a room 10 by 10 whose top-left quarter is a solid block as
  // tall as the walls (0..5, 5..10): the room is an L round the corner at
  // (5, 5). From (7.5, 2.5) looking at it, the two faces of the block run
  // away from her from that corner: a corner, pointing at her (convex).
  // The room's own corner at (10, 0), looked into, does not.
  synth::Scene l;
  synth::Shape block;
  block.kind = synth::Shape::Box;
  block.x = 2.5f;
  block.y = 7.5f;
  block.w = block.d = 5.f;
  block.h = l.wall_h;
  block.bgr = l.wall_bgr;
  l.shapes.push_back(block);
  Frame f = synth::frame_of(l, head(7.5f, 2.5f, 5.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  f.extent.known = false;
  const RoomView rv = room_view(f, tifa::eyes::Config{});
  bool inner = false, inner_convex = false;
  for (const auto& c : rv.corners)
    if (std::hypot(c.x - 5.f, c.y - 5.f) < 0.5f) {
      inner = true;
      inner_convex = c.convex;
    }
  CHECK_MSG(inner && inner_convex, std::to_string(rv.corners.size()) + " corners");
  Frame fc = synth::frame_of(l, head(7.5f, 2.5f, 10.f, 0.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fc.extent.known = false;
  const RoomView rc = room_view(fc, tifa::eyes::Config{});
  bool own = false, own_convex = true;
  for (const auto& c : rc.corners)
    if (std::hypot(c.x - 10.f, c.y) < 0.5f) {
      own = true;
      own_convex = c.convex;
    }
  CHECK_MSG(own && !own_convex, std::to_string(rc.corners.size()) + " corners looking into (10, 0)");
  // On the wire: "convex": true for the one, nothing for the other.
  Eyes eyes;
  tifa::json::Value reply;
  std::string err;
  CHECK(tifa::json::Value::parse(tifa::eyes::wire::reply(eyes.see(f)), reply, err));
  bool wired = false;
  for (const auto& jc : reply["corners"].items()) wired = wired || jc["convex"].as_bool();
  CHECK(wired);
}

TEST(the_eyes_read_the_rooms_corners_its_doorway_and_how_far_they_see) {
  // Two rooms, a wall at x = 10 with a doorway from y = 4 to 6 (iteration
  // 16). From (4, 5) looking east the eyes see the wall's two ends as
  // corners, the doorway as the gap the view goes on through, and the far
  // wall through it; a box in the room shortens the scan where it stands,
  // and makes no corner and no doorway. From (3, 3) looking into the
  // corner at (0, 0), that corner.
  synth::Scene two;
  two.x1 = 20.f;
  two.inner.push_back(synth::InnerWall{10.f, 4.f, 6.f});
  Frame f = synth::frame_of(two, head(4.f, 5.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  f.extent.known = false;
  const RoomView rv = room_view(f, tifa::eyes::Config{});
  CHECK_MSG(rv.scan.known() && rv.scan.fov == 90.f && rv.scan.dx > 0.99f, std::to_string(rv.scan.depth.size()));
  // The scan: the far wall through the door dead ahead, the near wall to the sides.
  const size_t n = rv.scan.depth.size();
  const float mid = rv.scan.depth[n / 2], side = rv.scan.depth[n / 8];
  CHECK_MSG(mid > 14.f && mid < 17.f, std::to_string(mid));
  CHECK_MSG(side > 6.f && side < 8.5f, std::to_string(side));
  // The doorway, as the two ends of the near wall.
  CHECK_MSG(rv.doorways.size() == 1, std::to_string(rv.doorways.size()));
  if (rv.doorways.size() == 1) {
    const Doorway& d = rv.doorways[0];
    const float ya = std::min(d.y0, d.y1), yb = std::max(d.y0, d.y1);
    CHECK_MSG(std::fabs(d.x0 - 10.f) < 0.4f && std::fabs(d.x1 - 10.f) < 0.4f && std::fabs(ya - 4.f) < 0.4f && std::fabs(yb - 6.f) < 0.4f,
              std::to_string(d.x0) + ", " + std::to_string(d.y0) + " to " + std::to_string(d.x1) + ", " + std::to_string(d.y1));
  }
  // The corners where the wall meets the outer walls.
  auto corner_near = [&](const RoomView& v, float x, float y) {
    for (const auto& c : v.corners)
      if (std::hypot(c.x - x, c.y - y) < 0.5f) return true;
    return false;
  };
  CHECK_MSG(corner_near(rv, 10.f, 0.f) && corner_near(rv, 10.f, 10.f), std::to_string(rv.corners.size()) + " corners");
  for (const auto& c : rv.corners) CHECK_MSG(c.x < 10.5f, fmt("a corner beyond the wall at (%.1f, %.1f)", c.x, c.y));
  // A box in the way shortens the scan there, and is no corner or doorway.
  synth::Scene boxed = two;
  synth::Shape box;
  box.kind = synth::Shape::Box;
  box.x = 7.f;
  box.y = 5.f;
  box.w = box.d = box.h = 1.f;
  boxed.shapes.push_back(box);
  Frame fb = synth::frame_of(boxed, head(4.f, 5.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fb.extent.known = false;
  const RoomView rb = room_view(fb, tifa::eyes::Config{});
  CHECK_MSG(rb.scan.depth[n / 2] > 2.f && rb.scan.depth[n / 2] < 3.f, std::to_string(rb.scan.depth[n / 2]));
  CHECK_MSG(rb.doorways.empty(), std::to_string(rb.doorways.size()) + " doorways with a box in front of the door");
  CHECK(!corner_near(rb, 7.f, 5.f) && !corner_near(rb, 6.5f, 4.5f));
  // The hidden test the mind makes of it: the far wall's spot is behind the box, the box's own spot is not.
  tifa::Observation o;
  o.x = 4.f;
  o.y = 5.f;
  o.scan = rb.scan;
  CHECK(tifa::hidden(o, 15.f, 5.f) && !tifa::hidden(o, 7.f, 5.f, 0.5f) && !tifa::hidden(o, 5.f, 2.f));
  // A corner of the room, looked into.
  Frame fc = synth::frame_of(two, head(3.f, 3.f, 0.f, 0.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fc.extent.known = false;
  const RoomView rc = room_view(fc, tifa::eyes::Config{});
  CHECK_MSG(corner_near(rc, 0.f, 0.f), std::to_string(rc.corners.size()) + " corners looking into (0, 0)");
  // On the wire: the reply carries the room, and the observation reads it.
  Eyes eyes;
  const Snapshot snap = eyes.see(f);
  tifa::json::Value reply;
  std::string err;
  CHECK(tifa::json::Value::parse(tifa::eyes::wire::reply(snap), reply, err));
  CHECK(reply["scan"].is_object() && reply["doorways"].items().size() == 1 && reply["corners"].items().size() >= 2);
  tifa::json::Value obs = tifa::json::Value::object();
  obs.set("t", 1).set("x", 4.f).set("y", 5.f).set("sightings", reply["sightings"]).set("scan", reply["scan"]).set("corners", reply["corners"]);
  tifa::json::Value ds = tifa::json::Value::array();
  for (const auto& jd : reply["doorways"].items())
    ds.push(tifa::json::Value::array().push(jd["x0"].as_number()).push(jd["y0"].as_number()).push(jd["x1"].as_number()).push(jd["y1"].as_number()));
  obs.set("doorways", ds);
  tifa::Observation got;
  CHECK_MSG(tifa::observation_from_json(obs, got, err), err);
  CHECK(got.scan.known() && got.scan.depth.size() == n && got.doorways.size() == 1 && got.corners.size() == snap.corners.size());
}

TEST(a_box_as_tall_as_the_twins_beside_a_wall_is_no_wall_no_doorway_and_no_corner_with_the_head_down_at_it) {
  // Tifa on the Quest 8: in the q12 run on the headset the twins and the
  // cool big box, 1.6 m cubes, read as walls (kWall was 1.6, and with the
  // head aimed at the floor a near thing runs off the top of the view), and
  // their faces made doorways and corners out in the hall. A 1.6 m cube
  // 0.8 m from the wall at x = 10, by the doorway's upper edge, looked at
  // with the head down from 3 m (its top in view) and from 1.4 m (its top
  // off the view): no run of wall on its faces, no doorway but the real
  // one, no corner at its corners.
  synth::Scene two;
  two.x1 = 20.f;
  two.inner.push_back(synth::InnerWall{10.f, 4.f, 6.f});
  two.shapes.push_back(shape(synth::Shape::Box, 8.4f, 7.5f, 1.6f, 1.6f, 1.6f, {160, 160, 160}));
  auto on_a_wall = [](float x, float y) { return std::fabs(x - 10.f) < 0.4f || std::fabs(x) < 0.4f || std::fabs(x - 20.f) < 0.4f || std::fabs(y) < 0.4f || std::fabs(y - 10.f) < 0.4f; };
  auto check_pose = [&](float x, float y, const char* which) {
    Frame f = synth::frame_of(two, head(x, y, 8.4f, 6.7f, 0.4f), false, 0.f, 0.f, kColor, kDepth);
    f.extent.known = false;
    const RoomView rv = room_view(f, tifa::eyes::Config{});
    for (const auto& w : rv.walls)
      CHECK_MSG(on_a_wall(w.x0, w.y0) && on_a_wall(w.x1, w.y1), std::string(which) + fmt(": a wall run off the walls, (%.1f, %.1f) to ", w.x0, w.y0) + fmt("(%.1f, %.1f)", w.x1, w.y1));
    for (const auto& d : rv.doorways) {
      const float lo = std::min(d.y0, d.y1), hi = std::max(d.y0, d.y1);
      CHECK_MSG(std::fabs(d.x0 - 10.f) < 0.4f && std::fabs(d.x1 - 10.f) < 0.4f && lo > 3.5f && hi < 6.5f,
                std::string(which) + fmt(": a doorway that is the box, (%.1f, %.1f) to ", d.x0, d.y0) + fmt("(%.1f, %.1f)", d.x1, d.y1));
    }
    for (const auto& c : rv.corners) {
      const bool at_box = (std::fabs(c.x - 7.6f) < 0.5f || std::fabs(c.x - 9.2f) < 0.5f) && (std::fabs(c.y - 6.7f) < 0.5f || std::fabs(c.y - 8.3f) < 0.5f);
      CHECK_MSG(!at_box, std::string(which) + fmt(": a corner at the box's corner (%.1f, %.1f)", c.x, c.y));
    }
  };
  check_pose(6.5f, 4.5f, "from 3 m");
  check_pose(7.6f, 5.6f, "from 1.4 m");
}

TEST(the_eyes_tell_what_ends_each_run_of_wall) {
  // The user's baseboard rule (Tifa on the Quest 8): a run of wall standing
  // on the floor, and what ends it at each end. From (4, 5) looking east at
  // the doorway: the near wall's runs end at the doorway's edges (opening);
  // the far wall through the doorway is cut off by the near wall (behind);
  // a box in front of the wall cuts a run (thing); and where a wall ends
  // with the room going on past it, out of sight round the corner (free).
  synth::Scene two;
  two.x1 = 20.f;
  two.inner.push_back(synth::InnerWall{10.f, 4.f, 6.f});
  auto end_at = [](const RoomView& v, tifa::WallRun::End kind, float x, float y, float within) {
    for (const auto& r : v.walls) {
      if (r.end0 == kind && std::hypot(r.x0 - x, r.y0 - y) <= within) return true;
      if (r.end1 == kind && std::hypot(r.x1 - x, r.y1 - y) <= within) return true;
    }
    return false;
  };
  auto ends_of = [](const RoomView& v, tifa::WallRun::End kind) {
    int n = 0;
    for (const auto& r : v.walls) n += (r.end0 == kind ? 1 : 0) + (r.end1 == kind ? 1 : 0);
    return n;
  };
  auto runs_of = [](const RoomView& v) {
    std::string s;
    for (const auto& r : v.walls)
      s += fmt("(%.1f, %.1f)-", r.x0, r.y0) + fmt("(%.1f, %.1f) ", r.x1, r.y1) + tifa::wall_end_name(r.end0) + "/" + tifa::wall_end_name(r.end1) + "; ";
    return s;
  };
  Frame f = synth::frame_of(two, head(4.f, 5.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  f.extent.known = false;
  const RoomView rv = room_view(f, tifa::eyes::Config{});
  CHECK_MSG(rv.walls.size() >= 2, runs_of(rv));
  CHECK_MSG(end_at(rv, tifa::WallRun::Opening, 10.f, 4.f, 0.5f) && end_at(rv, tifa::WallRun::Opening, 10.f, 6.f, 0.5f), runs_of(rv));
  bool far_behind = false;
  for (const auto& r : rv.walls)
    if (std::fabs(r.x0 - 20.f) < 0.5f && std::fabs(r.x1 - 20.f) < 0.5f) far_behind = r.end0 == tifa::WallRun::Behind && r.end1 == tifa::WallRun::Behind;
  CHECK_MSG(far_behind, runs_of(rv));
  CHECK_MSG(ends_of(rv, tifa::WallRun::Thing) == 0 && ends_of(rv, tifa::WallRun::Free) == 0, runs_of(rv));
  // A box 1 m across in front of the wall, left of the doorway.
  synth::Scene boxed = two;
  boxed.shapes.push_back(shape(synth::Shape::Box, 8.5f, 2.5f, 1.f, 1.f, 1.f, {60, 60, 200}));
  Frame fb = synth::frame_of(boxed, head(4.f, 5.f, 10.f, 4.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fb.extent.known = false;
  const RoomView rb = room_view(fb, tifa::eyes::Config{});
  CHECK_MSG(ends_of(rb, tifa::WallRun::Thing) >= 1, runs_of(rb));
  // The L room of the inner-corner test, from its wide end looking west at
  // the block's east face, both its ends in view: the face ends at (5, 5)
  // with the room going on past it (the block's south face, facing away, is
  // out of her sight), and at the north wall (corner).
  synth::Scene l;
  synth::Shape block;
  block.kind = synth::Shape::Box;
  block.x = 2.5f;
  block.y = 7.5f;
  block.w = block.d = 5.f;
  block.h = l.wall_h;
  block.bgr = l.wall_bgr;
  l.shapes.push_back(block);
  Frame fl = synth::frame_of(l, head(9.f, 7.5f, 5.f, 7.5f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fl.extent.known = false;
  const RoomView rl = room_view(fl, tifa::eyes::Config{});
  CHECK_MSG(end_at(rl, tifa::WallRun::Free, 5.f, 5.f, 0.6f) && end_at(rl, tifa::WallRun::Corner, 5.f, 10.f, 0.6f), runs_of(rl));
  // On the wire.
  Eyes eyes;
  tifa::json::Value reply;
  std::string err;
  CHECK(tifa::json::Value::parse(tifa::eyes::wire::reply(eyes.see(f)), reply, err));
  CHECK_MSG(reply["walls"].items().size() == rv.walls.size(), std::to_string(reply["walls"].items().size()) + " runs on the wire");
  bool opening_wired = false;
  for (const auto& jw : reply["walls"].items()) opening_wired = opening_wired || jw["end0"].as_string() == "opening" || jw["end1"].as_string() == "opening";
  CHECK(opening_wired);
}

TEST(the_eyes_read_a_doorway_beside_a_corner) {
  // Tifa on the Quest 6: the stair core's doorway in the user's building
  // has 0.4 m of wall past it and then the core's side wall, and the eyes
  // never read it (their wall runs need half a metre past each side of a
  // doorway), so on the headset she never found the stairs. A doorway at
  // x = 10 from y = 8.2 to 9.6, 0.4 m from the room's corner at (10, 10):
  // seen with the corner's other wall, and with the wall's end free (no
  // outer walls), and from the other side of the room.
  auto door_at = [](const RoomView& v, float ya, float yb) {
    for (const auto& d : v.doorways) {
      const float lo = std::min(d.y0, d.y1), hi = std::max(d.y0, d.y1);
      if (std::fabs(d.x0 - 10.f) < 0.4f && std::fabs(d.x1 - 10.f) < 0.4f && std::fabs(lo - ya) < 0.4f && std::fabs(hi - yb) < 0.4f) return true;
    }
    return false;
  };
  synth::Scene corner;
  corner.x1 = 20.f;
  corner.inner.push_back(synth::InnerWall{10.f, 8.2f, 9.6f});
  Frame f = synth::frame_of(corner, head(4.f, 5.f, 10.f, 8.9f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  f.extent.known = false;
  const RoomView rv = room_view(f, tifa::eyes::Config{});
  CHECK_MSG(door_at(rv, 8.2f, 9.6f), std::to_string(rv.doorways.size()) + " doorways beside the corner");
  synth::Scene free_end = corner;
  free_end.walls = false;
  Frame ff = synth::frame_of(free_end, head(4.f, 5.f, 10.f, 8.9f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  ff.extent.known = false;
  const RoomView rf = room_view(ff, tifa::eyes::Config{});
  CHECK_MSG(door_at(rf, 8.2f, 9.6f), std::to_string(rf.doorways.size()) + " doorways beside the wall's free end");
  // The same by the room's other corner, with the stub on the other side of the view.
  synth::Scene low;
  low.x1 = 20.f;
  low.inner.push_back(synth::InnerWall{10.f, 0.4f, 1.8f});
  Frame fl = synth::frame_of(low, head(4.f, 5.f, 10.f, 1.1f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fl.extent.known = false;
  const RoomView rl = room_view(fl, tifa::eyes::Config{});
  CHECK_MSG(door_at(rl, 0.4f, 1.8f), std::to_string(rl.doorways.size()) + " doorways beside the corner at (10, 0)");
  // A wall with no doorway is still none, and a box in front of the doorway still hides it.
  synth::Scene plain;
  plain.x1 = 20.f;
  plain.inner.push_back(synth::InnerWall{10.f, 0.f, 0.f});
  Frame fp = synth::frame_of(plain, head(4.f, 5.f, 10.f, 8.9f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fp.extent.known = false;
  CHECK(room_view(fp, tifa::eyes::Config{}).doorways.empty());
  synth::Scene boxed = corner;
  synth::Shape box;
  box.kind = synth::Shape::Box;
  box.x = 9.f;
  box.y = 8.9f;
  box.w = box.d = box.h = 1.2f;
  boxed.shapes.push_back(box);
  Frame fb = synth::frame_of(boxed, head(4.f, 5.f, 10.f, 8.9f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fb.extent.known = false;
  CHECK(!door_at(room_view(fb, tifa::eyes::Config{}), 8.2f, 9.6f));
}

TEST(the_eyes_read_a_doorway_with_nothing_behind_it_and_from_an_angle) {
  // The user's Unity room (16.1): one wall at x = 10 with a doorway from
  // y = 4 to 6, no outer walls, nothing beyond the gap. The depth map sees
  // nothing at all through the doorway, so the columns of the gap make no
  // run; the doorway is still the wall's two ends. Also from an angle, at
  // (5, 8), where the two edges of the gap are more than a metre apart in
  // range; and with the twins beyond the gap in view through it.
  synth::Scene open;
  open.walls = false;
  open.x1 = 20.f;
  open.inner.push_back(synth::InnerWall{10.f, 4.f, 6.f});
  auto door_found = [](const RoomView& v) {
    if (v.doorways.size() != 1) return false;
    const Doorway& d = v.doorways[0];
    const float ya = std::min(d.y0, d.y1), yb = std::max(d.y0, d.y1);
    return std::fabs(d.x0 - 10.f) < 0.4f && std::fabs(d.x1 - 10.f) < 0.4f && std::fabs(ya - 4.f) < 0.4f && std::fabs(yb - 6.f) < 0.4f;
  };
  Frame f = synth::frame_of(open, head(4.f, 5.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  f.extent.known = false;
  const RoomView rv = room_view(f, tifa::eyes::Config{});
  const size_t n = rv.scan.depth.size();
  CHECK_MSG(n > 0 && rv.scan.depth[n / 2] <= 0.f, "nothing in the scan dead ahead, through the gap");
  CHECK_MSG(door_found(rv), std::to_string(rv.doorways.size()) + " doorways with nothing behind the gap");
  CHECK_MSG(rv.corners.empty(), std::to_string(rv.corners.size()) + " corners from a wall with no walls meeting it");
  Frame fa = synth::frame_of(open, head(5.f, 8.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  fa.extent.known = false;
  const RoomView ra = room_view(fa, tifa::eyes::Config{});
  CHECK_MSG(door_found(ra), std::to_string(ra.doorways.size()) + " doorways from an angle");
  synth::Scene twins = open;
  for (float x : {15.f, 16.6f}) {
    synth::Shape box;
    box.kind = synth::Shape::Box;
    box.x = x;
    box.y = 5.f;
    box.w = box.d = box.h = 1.f;
    box.bgr = cv::Vec3b{200, 60, 40};
    twins.shapes.push_back(box);
  }
  Frame ft = synth::frame_of(twins, head(4.f, 5.f, 10.f, 5.f, 0.9f), false, 0.f, 0.f, kColor, kDepth);
  ft.extent.known = false;
  const RoomView rt = room_view(ft, tifa::eyes::Config{});
  CHECK_MSG(rt.scan.depth[n / 2] > 10.f, std::to_string(rt.scan.depth[n / 2]) + " ahead: the twin through the gap");
  CHECK_MSG(door_found(rt), std::to_string(rt.doorways.size()) + " doorways with the twins seen through the gap");
}

TEST(the_wire_carries_a_frame_and_the_mind_reads_the_answer) {
  Frame f = synth::frame_of(the_room(), head(1.5f, 5.f, 6.f, 5.5f), true, 6.f, 4.f, kColor, kDepth);
  f.frame = 7;
  f.t = 7;
  f.names.push_back(Frame::Name{7.f, 7.f, "jo"});
  const std::string sent = tifa::eyes::wire::encode(f);
  const size_t nl = sent.find('\n');
  CHECK(nl != std::string::npos);
  tifa::eyes::wire::Header h;
  std::string err;
  CHECK_MSG(tifa::eyes::wire::parse_header(sent.substr(0, nl), h, err), err);
  const std::string bytes = sent.substr(nl + 1);
  CHECK(bytes.size() == h.cbytes + h.dbytes + h.hbytes);
  Frame got;
  CHECK_MSG(tifa::eyes::wire::decode(h, bytes.substr(0, h.cbytes), bytes.substr(h.cbytes, h.dbytes), bytes.substr(h.cbytes + h.dbytes, h.hbytes), got, err), err);
  CHECK(cv::norm(got.color, f.color, cv::NORM_INF) == 0.0 && cv::norm(got.depth, f.depth, cv::NORM_INF) == 0.0);
  CHECK(cv::norm(got.heat, f.heat, cv::NORM_INF) <= 1.0 / 255.0 + 1e-6);
  CHECK(got.has_look && got.look_x == 6.f && got.names.size() == 1 && got.names[0].name == "jo" && got.extent.known && got.frame == 7);
  // The answer is sightings the mind reads as they are.
  Eyes eyes;
  const Snapshot snap = eyes.see(got);
  tifa::json::Value reply;
  CHECK(tifa::json::Value::parse(tifa::eyes::wire::reply(snap), reply, err));
  tifa::json::Value obs = tifa::json::Value::object();
  obs.set("t", 7).set("x", 1.5f).set("y", 5.f).set("sightings", reply["sightings"]);
  tifa::Observation o;
  CHECK_MSG(tifa::observation_from_json(obs, o, err), err);
  CHECK(o.sightings.size() == snap.sightings.size() && static_cast<int>(reply["focus"].as_number()) == snap.focus);
  bool same = true;
  for (size_t i = 0; i < o.sightings.size(); ++i) {
    same = same && o.sightings[i].qualities.size() == snap.sightings[i].qualities.size();
    for (size_t k = 0; same && k < o.sightings[i].qualities.size(); ++k)
      same = same && o.sightings[i].qualities[k].key == snap.sightings[i].qualities[k].key && o.sightings[i].qualities[k].tag == snap.sightings[i].qualities[k].tag &&
             std::fabs(o.sightings[i].qualities[k].confidence - snap.sightings[i].qualities[k].confidence) < 1e-6f;
    same = same && reply["sightings"][i]["track"].as_number() == snap.tracks[i];
  }
  CHECK(same);
  // Bottom-up rows (Unity reads a picture back that way) are turned the
  // right way up, each picture by its own say: here the colour, and the
  // depth and heat too.
  tifa::json::Value hdr;
  CHECK(tifa::json::Value::parse(sent.substr(0, nl), hdr, err));
  for (const char* pic : {"color", "depth", "heat"}) {
    tifa::json::Value one = hdr[pic];
    one.set("rows", "bottom-up");
    hdr.set(pic, one);
  }
  CHECK(tifa::eyes::wire::parse_header(hdr.dump(), h, err) && h.bottom_up && h.depth_bottom_up && h.heat_bottom_up);
  cv::Mat flipped;
  cv::flip(f.color, flipped, 0);
  cv::Mat rgb;
  cv::cvtColor(flipped, rgb, cv::COLOR_BGR2RGB);
  cv::Mat dflip, hflip;
  cv::flip(f.depth, dflip, 0);
  cv::flip(f.heat, hflip, 0);
  hflip.convertTo(hflip, CV_8UC1, 255.0);
  CHECK(tifa::eyes::wire::decode(h, std::string(reinterpret_cast<const char*>(rgb.data), rgb.total() * 3),
                                 std::string(reinterpret_cast<const char*>(dflip.data), dflip.total() * 4),
                                 std::string(reinterpret_cast<const char*>(hflip.data), hflip.total()), got, err));
  CHECK(cv::norm(got.color, f.color, cv::NORM_INF) == 0.0 && cv::norm(got.depth, f.depth, cv::NORM_INF) == 0.0);
  // A header that cannot be used says why.
  CHECK(!tifa::eyes::wire::parse_header("{\"frame\":1}", h, err) && err.find("camera") != std::string::npos);
  CHECK(!tifa::eyes::wire::parse_header("{\"frame\":1,\"camera\":{\"forward\":[1,0,0]},\"depth\":{\"w\":10,\"h\":10,\"format\":\"f32\",\"bytes\":7}}", h, err));
}

TEST(the_eyes_answer_over_tcp) {
  std::string err;
  CHECK(tifa::eyes::net_start(err));
  int port = 0;
  const tifa::eyes::sock_t ls = tifa::eyes::listen_on(0, port, err);
  CHECK_MSG(ls != tifa::eyes::kNoSocket && port > 0, err);
  if (ls == tifa::eyes::kNoSocket) return;
  Eyes eyes;
  std::int64_t served = 0;
  std::thread server([&]() {
    const tifa::eyes::sock_t s = tifa::eyes::accept_one(ls);
    tifa::eyes::ServeOptions opt;
    opt.quiet = true;
    served = tifa::eyes::serve(s, eyes, opt);
    tifa::eyes::close_socket(s);
  });
  const tifa::eyes::sock_t c = tifa::eyes::connect_to("127.0.0.1", port, err);
  CHECK_MSG(c != tifa::eyes::kNoSocket, err);
  if (c != tifa::eyes::kNoSocket) {
    tifa::eyes::Conn conn(c);
    std::string line;
    tifa::json::Value v;
    CHECK(conn.send_all("{\"cmd\":\"ping\"}\n") && conn.read_line(line) && tifa::json::Value::parse(line, v, err) && v["ok"].as_bool());
    for (int k = 0; k < 2; ++k) {
      Frame f = synth::frame_of(the_room(), head(1.5f, 5.f, 6.f, 5.5f), true, 6.f, 4.f, kColor, kDepth);
      f.frame = k + 1;
      CHECK(conn.send_all(tifa::eyes::wire::encode(f)) && conn.read_line(line));
      CHECK_MSG(tifa::json::Value::parse(line, v, err) && v["sightings"].size() == 6 && v["focus"].as_number() >= 0 && v["frame"].as_number() == k + 1, line.substr(0, 200));
    }
    tifa::eyes::close_socket(c);
  }
  server.join();
  tifa::eyes::close_socket(ls);
  CHECK(served == 2);
}

// ---------------------------------------------------------------- whole lives, through the eyes

TEST(through_the_eyes_she_finds_the_room_and_keeps_clear_of_what_hurt_her) {
  // The burn world, seen only through the eyes: she finds the stove, the
  // ball and the dock by looking at them, learns the stove is hot by
  // touching it, and after that does not touch it again.
  // Something is in focus at least half the time she is not walking about
  // to look around: since 2 November, alone in this room, her want to help
  // has her walking about looking for someone in 960 of the 1,800 ticks
  // (601 in 16.1), her eyes on the way ahead, and in the rest something is
  // in focus 57% of the time (73% in 16.1; 59% of all ticks then, 41% now).
  int found_all = 0, burned_once = 0, lives = 0, focus_ticks = 0, frames = 0;
  std::string where;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    sim::World w = sim::burn_and_lookalike(seed);
    tifa::Mind m(seed, tifa::Personality::roll(seed), tifa::Virtues::standard());
    EyesLife life(w, m);
    for (int t = 0; t < 300; ++t) {
      const int focused_before = life.focused;
      const tifa::Intent in = life.step();
      if (in.act == tifa::Act::Explore) continue;  // walking to look around: her eyes on the way ahead
      frames++;
      focus_ticks += life.focused > focused_before ? 1 : 0;
    }
    lives++;
    bool stove = false, ball = false, dock = false;
    for (const auto& e : m.memory().entities) {
      const std::string name = m.name_of(e.id);
      stove = stove || (name.find("silver box") != std::string::npos && std::hypot(e.lx - 6.f, e.ly - 5.f) < 1.f);
      ball = ball || (name.find("red ball") != std::string::npos && std::hypot(e.lx - 3.f, e.ly - 8.f) < 1.f);
      dock = dock || e.id == m.memory().dock;
    }
    found_all += stove && ball && dock ? 1 : 0;
    const int touches = w.object(0).touches;  // the stove
    burned_once += touches <= 1 ? 1 : 0;
    if (!(stove && ball && dock) || touches > 1) where += "seed " + std::to_string(seed) + fmt(": stove %.0f ball %.0f dock %.0f", stove, ball, dock) + fmt(" touches %.0f; ", touches);
  }
  CHECK_MSG(found_all >= 5, where);
  CHECK_MSG(burned_once == lives, where);
  CHECK_MSG(focus_ticks * 2 >= frames, std::to_string(focus_ticks) + " of " + std::to_string(frames) + " ticks not looking around with something in focus");
}

TEST(through_the_eyes_an_emergency_still_breaks_in_and_jo_is_helped) {
  int helped = 0, snapped = 0, recalled = 0;
  std::string where;
  for (std::uint64_t seed = 1; seed <= 5; ++seed) {
    sim::World w = sim::busy_room(seed);
    tifa::Mind m(seed, tifa::Personality::roll(seed), tifa::Virtues::standard());
    EyesLife life(w, m);
    for (int t = 0; t < 220; ++t) life.step();
    helped += w.object(5).helped_at >= 0 ? 1 : 0;
    snapped += m.journal().contains("my attention snaps to it: Jo looks hurt") ? 1 : 0;
    recalled += m.journal().contains("looking at ") && m.journal().contains(", I recall: ") ? 1 : 0;
    if (w.object(5).helped_at < 0) where += "seed " + std::to_string(seed) + ": " + m.journal().tail(12) + "\n";
  }
  CHECK_MSG(helped == 5 && snapped == 5, std::to_string(helped) + " helped, " + std::to_string(snapped) + " snapped\n" + where);
  CHECK_MSG(recalled >= 3, std::to_string(recalled));
}

TEST(through_the_eyes_she_steps_in_when_jo_heads_for_the_stove) {
  // Iteration 11, through the eyes: Jo, beside the stove, warns her it is
  // hot, asks her to wait there, steps back, and then walks to it without
  // heeding words, in front of her (a camera sees only what is ahead; in
  // some lives Jo still walks outside its view, and she does not see it). With the tracker's velocity on
  // each sighting she sees the danger, warns Jo, and steps in, touching no one.
  int safe = 0, stepped = 0, warned = 0;
  std::string where;
  for (std::uint64_t seed = 1; seed <= 5; ++seed) {
    sim::Config cfg;
    cfg.width = 10.f;
    cfg.bodies = true;
    sim::World w(seed, cfg);
    w.add(sim::make_dock(1.f, 1.f));
    w.add(sim::make_stove(8.f, 5.f));
    sim::Object jo = sim::make_person("jo", 7.f, 5.9f, "normal", "adult", "female");
    jo.heeds = false;
    jo.says = {{3, "careful, that is hot"}, {8, "careful, that is hot"}, {9, "wait there"}, {26, "wait there"}};
    jo.walks.push_back(sim::Object::Walk{12, 4.5f, 8.5f, 0.5f});
    jo.walks.push_back(sim::Object::Walk{30, 8.f, 5.f, 0.3f});
    w.add(jo);
    w.place_tifa(3.f, 5.f);
    tifa::Mind m(seed, tifa::Personality::roll(seed), tifa::Virtues::standard());
    m.set_drift(false);
    EyesLife life(w, m);
    life.velocity = true;
    for (int t = 0; t < 70; ++t) life.step();
    safe += w.object(2).harmed_at < 0 ? 1 : 0;
    stepped += m.unasked_acts(1) > 0 ? 1 : 0;
    warned += m.unasked_acts(0) > 0 ? 1 : 0;
    if (w.object(2).harmed_at >= 0 || m.unasked_acts(1) == 0) where += "seed " + std::to_string(seed) + ": " + m.journal().tail(8) + "\n";
  }
  CHECK_MSG(warned >= 3 && stepped >= 3, std::to_string(warned) + " warned, " + std::to_string(stepped) + " stepped in\n" + where);
  CHECK_MSG(safe >= 3, std::to_string(safe) + " safe\n" + where);
}

// ---------------------------------------------------------------- Tifa on the Quest, phase 2: her eyes as a library

// The answer line without its time ("ms" is how long the eyes took), so two
// answers to the same frame can be compared.
std::string without_time(const std::string& line) {
  tifa::json::Value v;
  std::string err;
  if (!tifa::json::Value::parse(line, v, err)) return "unreadable: " + line;
  v.set("ms", 0);
  return v.dump();
}

// A path inside a JSON string: Windows paths carry backslashes.
std::string in_json(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '\\' || c == '"') o += '\\';
    o += c;
  }
  return o;
}

TEST(the_eyes_as_a_library_answer_as_the_program_does) {
  // Through the shared library, as the Unity app on the headset calls it: a
  // frame's header line and its bytes by pointer, and the answer the program
  // gives over its socket (the same eyes, frame after frame).
  CHECK(std::string(tifa_eyes_version()).find("tifa_eyes") == 0);
  tifa_eyes* h = tifa_eyes_create("{}");
  CHECK_MSG(h != nullptr, tifa_eyes_last_error());
  if (h == nullptr) return;
  CHECK(std::string(tifa_eyes_take_log(h)).find("no face models") != std::string::npos);
  CHECK(std::string(tifa_eyes_take_log(h)).empty());  // once
  Eyes program;  // what the program holds, fed the same frames over its wire
  std::string err;
  int same = 0, frames = 0;
  const float xs[3] = {1.5f, 1.8f, 2.1f};
  for (int k = 0; k < 3; ++k) {
    Frame f = synth::frame_of(the_room(), head(xs[k], 5.f, 6.f, 5.5f), true, 6.f, 4.f, kColor, kDepth);
    f.frame = 7 + k;
    f.t = 7 + k;
    f.names.push_back(Frame::Name{7.f, 7.f, "jo"});
    const std::string sent = tifa::eyes::wire::encode(f);
    const size_t nl = sent.find('\n');
    tifa::eyes::wire::Header hd;
    CHECK_MSG(tifa::eyes::wire::parse_header(sent.substr(0, nl), hd, err), err);
    const std::string bytes = sent.substr(nl + 1);
    const char* b = bytes.data();
    const std::string lib = tifa_eyes_see(h, sent.substr(0, nl).c_str(), b, hd.cbytes, b + hd.cbytes, hd.dbytes, b + hd.cbytes + hd.dbytes, hd.hbytes);
    Frame got;
    CHECK(tifa::eyes::wire::decode(hd, bytes.substr(0, hd.cbytes), bytes.substr(hd.cbytes, hd.dbytes), bytes.substr(hd.cbytes + hd.dbytes, hd.hbytes), got, err));
    const std::string prog = tifa::eyes::wire::reply(program.see(got));
    frames++;
    same += without_time(lib) == without_time(prog) && lib.find("\"sightings\":[{") != std::string::npos ? 1 : 0;
  }
  CHECK_MSG(same == frames, std::to_string(same) + " of " + std::to_string(frames));
  // A frame short of its bytes, or a header that cannot be read: said, not seen.
  {
    Frame f = synth::frame_of(the_room(), head(1.5f, 5.f, 6.f, 5.5f), false, 0.f, 0.f, kColor, kDepth);
    const std::string sent = tifa::eyes::wire::encode(f);
    const size_t nl = sent.find('\n');
    const std::string bytes = sent.substr(nl + 1);
    CHECK(std::string(tifa_eyes_see(h, sent.substr(0, nl).c_str(), bytes.data(), 10, nullptr, 0, nullptr, 0)).find("fewer bytes than the header says") != std::string::npos);
    CHECK(std::string(tifa_eyes_see(h, "{not json", nullptr, 0, nullptr, 0, nullptr, 0)).find("\"error\"") != std::string::npos);
  }
  // The control lines, as the program answers them.
  tifa::json::Value v;
  CHECK(tifa::json::Value::parse(tifa_eyes_command(h, "{\"cmd\":\"ping\"}"), v, err) && v["ok"].as_bool() && !v["faces"].as_bool() && v["known"].as_number() == 0);
  CHECK(std::string(tifa_eyes_command(h, "{\"cmd\":\"faces\"}")) == "{\"faces\":[]}");
  CHECK(std::string(tifa_eyes_command(h, "{\"cmd\":\"nap\"}")).find("unknown command: nap") != std::string::npos);
  CHECK(std::string(tifa_eyes_command(h, "{\"frame\":1}")).find("not a control line") != std::string::npos);
  tifa_eyes_destroy(h);
  // Bad options are refused with a reason; no handle.
  CHECK(tifa_eyes_create("{\"modles\":\"x\"}") == nullptr && std::string(tifa_eyes_last_error()) == "options: unknown option: modles");
  CHECK(tifa_eyes_create("{\"models\":3}") == nullptr && std::string(tifa_eyes_last_error()) == "options: models should be a string");
  tifa_eyes_destroy(nullptr);  // nothing
  CHECK(std::string(tifa_eyes_see(nullptr, "{}", nullptr, 0, nullptr, 0, nullptr, 0)) == "{\"error\":\"no handle\"}");
  // With the face models (when they are at hand): faces on, and a gallery
  // file kept where it was asked for.
  const std::string models = models_dir();
  if (!readable(models + "/face_detection_yunet_2023mar.onnx") || !readable(models + "/face_recognition_sface_2021dec.onnx")) {
    std::printf("  (the face part skipped: no face models in %s)\n", models.c_str());
    return;
  }
  const std::string gallery = "tifa-test-eyes-gallery.json";
  std::remove(gallery.c_str());
  tifa_eyes* fh = tifa_eyes_create(("{\"models\":\"" + in_json(models) + "\",\"gallery\":\"" + in_json(gallery) + "\"}").c_str());
  CHECK_MSG(fh != nullptr, tifa_eyes_last_error());
  if (fh == nullptr) return;
  const std::string log = tifa_eyes_take_log(fh);
  CHECK_MSG(log.find("faces on") != std::string::npos && log.find("no faces known yet") != std::string::npos, log);
  CHECK(tifa::json::Value::parse(tifa_eyes_command(fh, "{\"cmd\":\"ping\"}"), v, err) && v["faces"].as_bool());
  CHECK(tifa::json::Value::parse(tifa_eyes_command(fh, "{\"cmd\":\"save\"}"), v, err) && v["ok"].as_bool());
  tifa_eyes_destroy(fh);
  CHECK(readable(gallery));
  std::remove(gallery.c_str());
}

}  // namespace

int main() {
  for (const auto& t : tests()) {
    const int before = g_failures, checks = g_checks;
    std::printf("%s\n", t.name);
    t.fn();
    std::printf("  %s (%d checks)\n", g_failures == before ? "ok" : "FAILED", g_checks - checks);
  }
  std::printf("\n%d checks, %d failures%s\n", g_checks, g_failures, g_skipped ? (", " + std::to_string(g_skipped) + " skipped").c_str() : "");
  return g_failures == 0 ? 0 : 1;
}
