// tifa_eyes (iteration 10): the eyes' wire. The body (Unity, or a robot's
// camera) connects over TCP and sends, per frame, one JSON header line and
// then the frame's bytes; the eyes answer with one JSON line of sightings,
// in the mind's own format. bridge/PROTOCOL.md has it in full.
//
//   body -> eyes:  {"frame":12,"t":12,"dt":0.2,
//                   "camera":{"x":2,"y":5,"z":0.6,"forward":[1,0,-0.1],"up":[0,0,1],"hfov":90},
//                   "look":{"x":6,"y":5},"extent":{"xmin":0,"xmax":10,"ymin":0,"ymax":10},
//                   "names":[{"x":8.5,"y":8.8,"name":"jo"}],
//                   "color":{"w":640,"h":480,"format":"rgb8","rows":"top-down","bytes":921600},
//                   "depth":{"w":160,"h":120,"format":"f32","kind":"range","bytes":76800},
//                   "heat":{"w":160,"h":120,"format":"u8","bytes":19200}}
//                  then the colour bytes, the depth bytes, the heat bytes (little-endian)
//   eyes -> body:  {"frame":12,"focus":0,"ms":4.1,"sightings":[{"x":6.0,"y":5.0,
//                   "qualities":[{"key":"kind","tag":"object","conf":0.9},...],
//                   "track":3,"vx":0,"vy":0,"focus":true},...]}
//
// Control lines start with "cmd": {"cmd":"ping"}, {"cmd":"save"}, {"cmd":"faces"}.
#pragma once

#include <string>

#include "tifa/json_min.h"
#include "vision.h"

namespace tifa {
namespace eyes {
namespace wire {

struct Header {
  std::string cmd;  // a control line, if it is one
  json::Value raw;
  Frame frame;      // everything but the pictures
  int cw = 0, ch = 0, dw = 0, dh = 0, hw = 0, hh = 0;
  std::string cformat = "rgb8", dformat = "f32", hformat = "u8";
  bool bottom_up = false, depth_bottom_up = false, heat_bottom_up = false;  // rows bottom first, per picture ("rows":"bottom-up")
  size_t cbytes = 0, dbytes = 0, hbytes = 0;
};

// Read a header line. False, with a reason, if it cannot be used.
bool parse_header(const std::string& line, Header& h, std::string& err);
// The frame's pictures, from the bytes that followed the header.
bool decode(Header& h, const std::string& color, const std::string& depth, const std::string& heat, Frame& out, std::string& err);
// A frame as a body sends it: the header line (with its newline) and then
// the bytes (raw RGB, float depth, 8-bit heat).
std::string encode(const Frame& f);
// The answer: one JSON line (no newline).
std::string reply(const Snapshot& s);
json::Value sightings_json(const Snapshot& s);

}  // namespace wire
}  // namespace eyes
}  // namespace tifa
