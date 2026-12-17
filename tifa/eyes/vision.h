// tifa_eyes (iteration 10): Tifa's eyes as a narrow vision AI, the way a
// drone's tracker works. Each frame (colour, depth and a heat view, with
// where the camera is and where she wants to look) goes through four steps:
//
//   1. Detect everything in the frame: regions standing up off the floor,
//      split where the depth jumps. No training: it works on Unity's simple
//      shapes and on a real depth camera alike.
//   2. Track like a drone: a constant-velocity Kalman filter per track, in
//      floor coordinates (so a turn of the head does not lose anything),
//      matched frame to frame by the Hungarian method. Each thing gets a
//      stable track id, a position and a velocity.
//   3. Everything is classified loosely: kind, rough shape, colour and size,
//      at glimpse confidence (0.4 and 0.5), as the text world's corner of her
//      eye gives them.
//   4. The thing in focus (nearest the look point) is read thoroughly: its
//      shape from its surfaces, its colour, its size in her terms, how warm
//      it is (less surely the further it is), and for a person, the face:
//      found by YuNet, told apart by SFace. Good readings get 0.6 or more.
//
// The result is a snapshot of sightings in the mind's own format
// (tifa/core.h), which does not change: the mind decides what things are.
// Coordinates are hers: x and y on the floor (Unity's X and Z), z up
// (Unity's Y), in metres (one of her units).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "tifa/core.h"

namespace tifa {
namespace eyes {

struct Vec3 {
  float x = 0.f, y = 0.f, z = 0.f;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 normalized(Vec3 v);

// Where the camera is and which way it looks: its position, the direction it
// faces and its up, in her frame (x, y on the floor, z up). A pinhole camera
// with square pixels; hfov is the horizontal field of view in degrees.
struct Camera {
  Vec3 pos{0.f, 0.f, 0.6f};
  Vec3 forward{1.f, 0.f, 0.f};
  Vec3 up{0.f, 0.f, 1.f};
  float hfov = 90.f;
  // A camera at (x, y), its lens at height z, turned to look at a point on
  // the floor plane at height look_z (her look point).
  static Camera looking_at(float x, float y, float z, float look_x, float look_y, float look_z, float hfov_deg = 90.f);
  // The three axes, made orthonormal: right = forward x up.
  void axes(Vec3& f, Vec3& r, Vec3& u) const;
  // The ray through image point (px, py) of a w x h image, in pixels from
  // the top-left corner (pixel i's centre is at i + 0.5). Not unit length:
  // its component along forward is 1.
  Vec3 ray(float px, float py, int w, int h) const;
  // The focal length in pixels for an image w wide.
  float focal(int w) const;
  // Where a point lands in a w x h image; false if it is behind the camera.
  bool project(Vec3 p, int w, int h, float& px, float& py) const;
};

// One frame from the body. Colour is BGR (8 bits a channel). Depth is metres,
// 0 or less where nothing was hit: distance along each pixel's ray ("range",
// as Unity's raycasts give it) or along the optical axis (a depth camera).
// Heat is how warm each pixel is, 0 to 1 (her temperature scale: 0.3 is the
// room, 0.95 a hot stove). Depth and heat share one size, which may be
// coarser than colour; all three cover the same view.
struct Frame {
  std::int64_t frame = 0;
  Tick t = 0;
  double dt = 0.2;  // seconds since the last frame (a tick is 0.2 s in Unity)
  Camera cam;
  cv::Mat color;  // CV_8UC3, BGR, top row first
  cv::Mat depth;  // CV_32FC1, metres
  bool depth_is_range = true;
  cv::Mat heat;   // CV_32FC1, 0..1, or empty
  bool has_look = false;
  float look_x = 0.f, look_y = 0.f;
  Extent extent;  // the walkable area, when known: anything outside it is the room
  // Introductions: who is who, by where they stand. A new face seen near one
  // of these is filed under that name (as a person says their name); it is
  // still the face itself that tells her who it is from then on.
  struct Name {
    float x = 0.f, y = 0.f;
    std::string name;
  };
  std::vector<Name> names;
};

struct Config {
  float floor_eps = 0.04f;    // this far above the floor is standing up off it
  float max_height = 2.3f;    // anything taller is the room (a wall), not a thing
  float max_width = 3.0f;     // so is anything wider
  int min_pixels = 6;         // at depth resolution: smaller is noise
  float focus_radius = 0.8f;  // the look point picks the thing within this (the text world's value)
  float close_look = 2.5f;    // a heat reading is surest within this
  // Tracking.
  float gate = 1.2f;          // a detection further than this from a track's prediction is something else
  int max_misses_in_view = 10;   // frames a track may go unseen where it should be in view
  int max_misses_out_of_view = 50;  // ... and out of view (the head turned away): 10 s
  // Faces (YuNet and SFace from opencv_zoo). Without them faces are never seen.
  std::string yunet_model, sface_model;
  float face_match = 0.363f;  // SFace's cosine threshold for the same person
};

// One thing found in a frame, measured.
struct Thing {
  std::vector<int> pixels;   // indices into the depth image
  cv::Rect box;              // in depth pixels
  cv::Rect color_box;        // in colour pixels
  float x = 0.f, y = 0.f;    // its centre on the floor
  float height = 0.f;        // its top above the floor
  float width = 0.f;         // across the line of sight (where its centre is)
  float footprint = 0.f;     // its longer side on the floor, however it is turned (how big it is)
  float distance = 0.f;      // from the camera, on the floor
  // How far its nearest part is from the camera, on the floor (Tifa on the
  // Quest 13): what a hand has to cover to touch it. Below 0: not measured
  // (it runs off the bottom of the frame: its nearest part is not in view).
  float nearest = -1.f;
  bool cut = false;          // runs off the edge of the frame: partly out of view
  bool cut_place = false;    // runs off a side or the bottom (iteration 15): where its middle is, is in doubt (a tall thing cut at the top is not)
  // Loose readings, from the outline (every thing).
  bool upright = false, flat = false, person_like = false;
  std::string color;
  float color_share = 0.f;   // how much of it is that colour
  bool color_steady = true;  // the word holds with the grey line moved a little (color_of)
  // Thorough readings (the focus only).
  std::string shape;         // box | round | flat | upright
  float shape_conf = 0.f;
  float planar = -1.f;       // the share of its surface lying in a few flat faces
  float temperature = -1.f, temperature_conf = 0.f;
  std::string face;          // whose face, if a face was seen
  float face_conf = 0.f;
  bool face_new = false;
  // From tracking.
  int track = -1;
  float vx = 0.f, vy = 0.f;  // metres a second
  bool focus = false;
};

// What the eyes hand the mind: sightings in her format, one per thing, and
// beside each the track id and velocity (for the body, and for later).
struct Snapshot {
  std::int64_t frame = 0;
  std::vector<Sighting> sightings;
  std::vector<int> tracks;
  std::vector<float> vx, vy;
  int focus = -1;  // which sighting is in focus, -1 for none
  double ms = 0.0; // how long the frame took
  // The room (iteration 16): how far the eyes see in each direction (the
  // nearest surface at a thing's height, left to right across the view),
  // the corners where two walls meet, and the openings in the walls.
  Scan scan;
  std::vector<Corner> corners;
  std::vector<Doorway> doorways;
  std::vector<WallRun> walls;  // the wall runs with what ends each (Quest 8)
};

// The room from one frame (iteration 16): the nearest surface per column
// at a thing's height (the scan), the walls as straight runs of it that are
// tall, the corners where two wall runs meet at an angle, and the doorways
// where a wall ends, the view goes on through a gap, and the same wall
// carries on beyond it. Quest 8: the wall runs themselves, each with what
// ends it at each end (the user's baseboard rule).
struct RoomView {
  Scan scan;
  std::vector<Corner> corners;
  std::vector<Doorway> doorways;
  std::vector<WallRun> walls;
};
RoomView room_view(const Frame& f, const Config& cfg);

// Colour words from a pixel (BGR): red, orange, yellow, green, blue, purple,
// pink, brown, black, white, grey, silver.
std::string color_word(const cv::Vec3b& bgr);

// The colour word for a thing's pixels (vision.cpp says how), with how much
// of it shows that word, and whether the word is steady: the same with the
// line between grey and a colour a little lower or higher (Tifa on the
// Quest, phase 2: on the headset a greyish pink box read pink from one side
// and grey from the other, up close, and each visit made two new things of
// it, about forty in seventeen minutes). A pixel is grey below kGreyLine in
// saturation; steady means the word holds at kGreyLine - kGreyBand and at
// kGreyLine + kGreyBand.
constexpr float kGreyLine = 0.18f;
constexpr float kGreyBand = 0.06f;
std::string color_of(const std::vector<cv::Vec3b>& px, float& share, bool& steady);

// The drone-style tracker: SORT in floor coordinates.
class Tracker {
 public:
  struct Track {
    int id = 0;
    float x = 0.f, y = 0.f, vx = 0.f, vy = 0.f;
    float P[4][4] = {};
    int hits = 0, misses = 0;
    std::string color;
    float size = 0.f;
    // The evidence for its motion (iteration 15): where it was last measured
    // whole (not cut by the edge of the view), how long ago, the latest
    // displacement since (metres a second), how many in a row agreed, and
    // their sum. A still track's velocity is believed only once kSteady
    // displacements in a row agree, each above the noise of a reading.
    float mx = 0.f, my = 0.f;
    double since = 0.0;
    bool measured = false;
    float dx = 0.f, dy = 0.f;
    int steady = 0;
    float sx = 0.f, sy = 0.f;
    bool moving = false;
  };
  static constexpr int kSteady = 3;
  explicit Tracker(const Config& cfg) : cfg_(cfg) {}
  // Match this frame's things to the tracks (Hungarian, on predicted position
  // and looks), update the matched, start new tracks for the rest, and age
  // the unseen. Sets each thing's track and velocity.
  void update(std::vector<Thing>& things, double dt, const Camera& cam, int w, int h);
  const std::vector<Track>& tracks() const { return tracks_; }

 private:
  Config cfg_;
  std::vector<Track> tracks_;
  int next_id_ = 1;
};

// Faces: YuNet finds them, SFace tells them apart, matched against a gallery
// of the faces she has seen (a few views each).
class FaceBook {
 public:
  bool load_models(const std::string& yunet, const std::string& sface, std::string& err);
  bool ready() const { return ready_; }
  struct Seen {
    cv::Rect box;
    float score = 0.f;    // YuNet's detection score
    float frontal = 0.f;  // 1 face-on, 0 side-on (from where the nose sits between the eyes)
    float conf = 0.f;     // how sure the reading is: face-on and clear, 0.6 or more
    std::string name;     // whose face, or "" when it could not be told
    bool is_new = false;  // filed as someone new just now
  };
  // The biggest face inside region of a BGR image, and whose it is. A new
  // face seen clearly is filed under the name given (an introduction), or
  // "person N". False when there is no face there.
  bool look(const cv::Mat& bgr, const cv::Rect& region, const std::string& introduced, Seen& out);
  // Every face in a whole image (for tests and tools): boxes and scores.
  std::vector<Seen> find(const cv::Mat& bgr);
  float match_threshold = 0.363f;
  struct Entry {
    std::string name;
    std::vector<cv::Mat> features;  // up to five views
  };
  const std::vector<Entry>& gallery() const { return gallery_; }
  bool save(const std::string& path, std::string& err) const;
  bool load(const std::string& path, std::string& err);

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  bool ready_ = false;
  std::vector<Entry> gallery_;
  int unnamed_ = 0;
};

class Eyes {
 public:
  explicit Eyes(Config cfg = Config{});
  // Load the face models named in the config. False (with a reason) if they
  // cannot be read: the eyes still work, and see no faces.
  bool load_faces(std::string& err);
  FaceBook& faces() { return faces_; }
  const Config& config() const { return cfg_; }
  // One frame in, one snapshot out.
  Snapshot see(const Frame& f);
  // The steps, for tests: things found and measured (loosely), and the
  // thorough reading of one of them.
  std::vector<Thing> detect(const Frame& f) const;
  void read_thoroughly(const Frame& f, Thing& t);
  const Tracker& tracker() const { return tracker_; }
  // The things of the last frame, measured.
  const std::vector<Thing>& last_things() const { return last_; }
  // Whether see() reads the room as well (iteration 16; on by default).
  bool room = true;

 private:
  Config cfg_;
  Tracker tracker_;
  FaceBook faces_;
  std::vector<Thing> last_;
};

// A thing's readings as qualities, the way the mind takes them: the focus
// clearly (0.6 and up where the reading is good), the rest roughly.
Sighting to_sighting(const Thing& t);

}  // namespace eyes
}  // namespace tifa
