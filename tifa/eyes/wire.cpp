// tifa_eyes (iteration 10): reading frames off the wire and writing snapshots.
#include "wire.h"

#include <cstring>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace tifa {
namespace eyes {
namespace wire {

namespace {

constexpr int kMaxSide = 4096;
constexpr size_t kMaxBytes = static_cast<size_t>(64) * 1024 * 1024;

bool vec3_of(const json::Value& a, Vec3& out) {
  if (!a.is_array() || a.size() != 3) return false;
  out = {static_cast<float>(a[0].as_number()), static_cast<float>(a[1].as_number()), static_cast<float>(a[2].as_number())};
  return true;
}

json::Value vec3_json(Vec3 v) {
  json::Value a = json::Value::array();
  a.push(v.x);
  a.push(v.y);
  a.push(v.z);
  return a;
}

// The size of one picture, and how many bytes it should take.
bool picture(const json::Value& p, const char* what, bool needed, int& w, int& h, std::string& format, size_t& bytes, std::string& err) {
  if (!p.is_object()) {
    if (needed) err = std::string("a frame needs its ") + what;
    return !needed;
  }
  w = static_cast<int>(p["w"].as_number());
  h = static_cast<int>(p["h"].as_number());
  if (p.has("format")) format = p["format"].as_string();
  if (w <= 0 || h <= 0 || w > kMaxSide || h > kMaxSide) {
    err = std::string("the ") + what + " is " + std::to_string(w) + " by " + std::to_string(h) + ": no picture is that size";
    return false;
  }
  const size_t px = static_cast<size_t>(w) * static_cast<size_t>(h);
  size_t expected = 0;
  if (format == "rgb8" || format == "bgr8") expected = px * 3;
  else if (format == "f32") expected = px * 4;
  else if (format == "u16mm") expected = px * 2;
  else if (format == "u8") expected = px;
  else if (format != "jpg" && format != "png") {
    err = std::string("the ") + what + " format \"" + format + "\" is not one the eyes read";
    return false;
  }
  bytes = p.has("bytes") ? static_cast<size_t>(p["bytes"].as_number()) : expected;
  if ((expected > 0 && bytes != expected) || bytes == 0 || bytes > kMaxBytes) {
    err = std::string("the ") + what + " should be " + std::to_string(expected) + " bytes, not " + std::to_string(bytes);
    return false;
  }
  return true;
}

void put_quality(json::Value& qs, const Quality& q) {
  json::Value jq = json::Value::object();
  jq.set("key", q.key);
  if (q.numeric) jq.set("num", q.num);
  else jq.set("tag", q.tag);
  jq.set("conf", q.confidence);
  qs.push(jq);
}

}  // namespace

bool parse_header(const std::string& line, Header& h, std::string& err) {
  json::Value v;
  if (!json::Value::parse(line, v, err)) return false;
  if (!v.is_object()) {
    err = "a frame header is one JSON object";
    return false;
  }
  h = Header{};
  h.raw = v;
  if (v.has("cmd")) {
    h.cmd = v["cmd"].as_string();
    return true;
  }
  Frame& f = h.frame;
  f.frame = static_cast<std::int64_t>(v["frame"].as_number());
  f.t = static_cast<Tick>(v["t"].as_number());
  f.dt = v["dt"].as_number(0.2);
  const json::Value& c = v["camera"];
  if (!c.is_object() || !vec3_of(c["forward"], f.cam.forward)) {
    err = "a frame needs its camera: position, and forward as [x, y, z]";
    return false;
  }
  f.cam.pos = {static_cast<float>(c["x"].as_number()), static_cast<float>(c["y"].as_number()), static_cast<float>(c["z"].as_number(0.6))};
  if (!vec3_of(c["up"], f.cam.up)) f.cam.up = {0.f, 0.f, 1.f};
  f.cam.hfov = static_cast<float>(c["hfov"].as_number(90.0));
  if (!(f.cam.hfov > 1.f && f.cam.hfov < 179.f)) {
    err = "the camera's hfov must be between 1 and 179 degrees";
    return false;
  }
  if (v["look"].is_object()) {
    f.has_look = true;
    f.look_x = static_cast<float>(v["look"]["x"].as_number());
    f.look_y = static_cast<float>(v["look"]["y"].as_number());
  }
  if (v["extent"].is_object()) {
    f.extent.known = true;
    f.extent.xmin = static_cast<float>(v["extent"]["xmin"].as_number());
    f.extent.xmax = static_cast<float>(v["extent"]["xmax"].as_number());
    f.extent.ymin = static_cast<float>(v["extent"]["ymin"].as_number());
    f.extent.ymax = static_cast<float>(v["extent"]["ymax"].as_number());
  }
  for (const auto& n : v["names"].items()) {
    Frame::Name nm;
    nm.x = static_cast<float>(n["x"].as_number());
    nm.y = static_cast<float>(n["y"].as_number());
    nm.name = n["name"].as_string();
    if (!nm.name.empty()) f.names.push_back(nm);
  }
  const bool all_up = v["rows"].as_string() == "bottom-up";
  h.bottom_up = all_up || v["color"]["rows"].as_string() == "bottom-up";
  h.depth_bottom_up = all_up || v["depth"]["rows"].as_string() == "bottom-up";
  h.heat_bottom_up = all_up || v["heat"]["rows"].as_string() == "bottom-up";
  h.cformat = "rgb8";
  h.dformat = "f32";
  h.hformat = "u8";
  if (!picture(v["depth"], "depth", true, h.dw, h.dh, h.dformat, h.dbytes, err)) return false;
  if (h.dformat != "f32" && h.dformat != "u16mm") {
    err = "depth is f32 (metres) or u16mm (millimetres)";
    return false;
  }
  if (!picture(v["color"], "colour", false, h.cw, h.ch, h.cformat, h.cbytes, err)) return false;
  if (!picture(v["heat"], "heat", false, h.hw, h.hh, h.hformat, h.hbytes, err)) return false;
  if (h.hbytes > 0 && (h.hw != h.dw || h.hh != h.dh)) {
    err = "the heat view must be the size of the depth";
    return false;
  }
  f.depth_is_range = v["depth"]["kind"].as_string() != "z";
  return true;
}

bool decode(Header& h, const std::string& color, const std::string& depth, const std::string& heat, Frame& out, std::string& err) {
  out = h.frame;
  if (h.cbytes > 0) {
    if (color.size() != h.cbytes) {
      err = "the colour bytes are short";
      return false;
    }
    if (h.cformat == "jpg" || h.cformat == "png") {
      const std::vector<uchar> buf(color.begin(), color.end());
      out.color = cv::imdecode(buf, cv::IMREAD_COLOR);
      if (out.color.empty()) {
        err = "the colour picture would not decode";
        return false;
      }
    } else {
      cv::Mat m(h.ch, h.cw, CV_8UC3);
      std::memcpy(m.data, color.data(), h.cbytes);
      if (h.cformat == "rgb8") cv::cvtColor(m, m, cv::COLOR_RGB2BGR);
      out.color = m;
    }
  }
  if (depth.size() != h.dbytes) {
    err = "the depth bytes are short";
    return false;
  }
  out.depth = cv::Mat(h.dh, h.dw, CV_32FC1);
  if (h.dformat == "f32") {
    std::memcpy(out.depth.data, depth.data(), h.dbytes);
  } else {
    cv::Mat mm(h.dh, h.dw, CV_16UC1);
    std::memcpy(mm.data, depth.data(), h.dbytes);
    mm.convertTo(out.depth, CV_32FC1, 0.001);
  }
  if (h.hbytes > 0) {
    if (heat.size() != h.hbytes) {
      err = "the heat bytes are short";
      return false;
    }
    if (h.hformat == "u8") {
      cv::Mat m(h.hh, h.hw, CV_8UC1);
      std::memcpy(m.data, heat.data(), h.hbytes);
      m.convertTo(out.heat, CV_32FC1, 1.0 / 255.0);
    } else if (h.hformat == "f32") {
      out.heat = cv::Mat(h.hh, h.hw, CV_32FC1);
      std::memcpy(out.heat.data, heat.data(), h.hbytes);
    } else {
      err = "heat is u8 (0 to 255) or f32 (0 to 1)";
      return false;
    }
  }
  // Rows that come bottom first (as Unity reads a picture back) are turned
  // the right way up, each picture by its own say.
  if (h.bottom_up && !out.color.empty()) cv::flip(out.color, out.color, 0);
  if (h.depth_bottom_up) cv::flip(out.depth, out.depth, 0);
  if (h.heat_bottom_up && !out.heat.empty()) cv::flip(out.heat, out.heat, 0);
  return true;
}

std::string encode(const Frame& f) {
  json::Value v = json::Value::object();
  v.set("frame", static_cast<double>(f.frame));
  v.set("t", static_cast<double>(f.t));
  v.set("dt", f.dt);
  json::Value cam = json::Value::object();
  cam.set("x", f.cam.pos.x).set("y", f.cam.pos.y).set("z", f.cam.pos.z);
  cam.set("forward", vec3_json(f.cam.forward)).set("up", vec3_json(f.cam.up)).set("hfov", f.cam.hfov);
  v.set("camera", cam);
  if (f.has_look) {
    json::Value look = json::Value::object();
    look.set("x", f.look_x).set("y", f.look_y);
    v.set("look", look);
  }
  if (f.extent.known) {
    json::Value ex = json::Value::object();
    ex.set("xmin", f.extent.xmin).set("xmax", f.extent.xmax).set("ymin", f.extent.ymin).set("ymax", f.extent.ymax);
    v.set("extent", ex);
  }
  if (!f.names.empty()) {
    json::Value names = json::Value::array();
    for (const auto& n : f.names) {
      json::Value jn = json::Value::object();
      jn.set("x", n.x).set("y", n.y).set("name", n.name);
      names.push(jn);
    }
    v.set("names", names);
  }
  std::string bytes;
  if (!f.color.empty()) {
    cv::Mat rgb;
    cv::cvtColor(f.color, rgb, cv::COLOR_BGR2RGB);
    json::Value c = json::Value::object();
    c.set("w", rgb.cols).set("h", rgb.rows).set("format", "rgb8").set("rows", "top-down").set("bytes", static_cast<double>(rgb.total() * 3));
    v.set("color", c);
    bytes.append(reinterpret_cast<const char*>(rgb.data), rgb.total() * 3);
  }
  {
    const cv::Mat d = f.depth.isContinuous() ? f.depth : f.depth.clone();
    json::Value c = json::Value::object();
    c.set("w", d.cols).set("h", d.rows).set("format", "f32").set("kind", f.depth_is_range ? "range" : "z").set("bytes", static_cast<double>(d.total() * 4));
    v.set("depth", c);
    bytes.append(reinterpret_cast<const char*>(d.data), d.total() * 4);
  }
  if (!f.heat.empty()) {
    cv::Mat u8;
    f.heat.convertTo(u8, CV_8UC1, 255.0);
    json::Value c = json::Value::object();
    c.set("w", u8.cols).set("h", u8.rows).set("format", "u8").set("bytes", static_cast<double>(u8.total()));
    v.set("heat", c);
    bytes.append(reinterpret_cast<const char*>(u8.data), u8.total());
  }
  return v.dump() + "\n" + bytes;
}

json::Value sightings_json(const Snapshot& s) {
  json::Value list = json::Value::array();
  for (size_t i = 0; i < s.sightings.size(); ++i) {
    const Sighting& si = s.sightings[i];
    json::Value js = json::Value::object();
    js.set("x", si.x);
    js.set("y", si.y);
    json::Value qs = json::Value::array();
    for (const auto& q : si.qualities) put_quality(qs, q);
    js.set("qualities", qs);
    if (i < s.tracks.size()) js.set("track", s.tracks[i]);
    if (si.cut) js.set("cut", true);  // only part of it in view (iteration 15)
    if (si.nearest >= 0.f) js.set("nearest", si.nearest);  // how far its nearest part is from her (Quest 13)
    if (i < s.vx.size()) js.set("vx", s.vx[i]).set("vy", s.vy[i]);
    if (static_cast<int>(i) == s.focus) js.set("focus", true);
    list.push(js);
  }
  return list;
}

std::string reply(const Snapshot& s) {
  json::Value v = json::Value::object();
  v.set("frame", static_cast<double>(s.frame));
  v.set("focus", s.focus);
  v.set("ms", static_cast<double>(static_cast<int>(s.ms * 10.0)) / 10.0);
  v.set("sightings", sightings_json(s));
  if (s.scan.known()) {  // the room (iteration 16)
    json::Value sc = json::Value::object();
    sc.set("x", s.scan.dx).set("y", s.scan.dy).set("fov", s.scan.fov);
    json::Value depth = json::Value::array();
    for (float d : s.scan.depth) depth.push(static_cast<double>(static_cast<int>(d * 100.f)) / 100.0);
    sc.set("depth", depth);
    v.set("scan", sc);
  }
  if (!s.corners.empty()) {
    json::Value cs = json::Value::array();
    for (const auto& c : s.corners) {
      json::Value jc = json::Value::object();
      jc.set("x", c.x).set("y", c.y).set("confidence", c.confidence);
      if (c.convex) jc.set("convex", true);  // Quest 4: pointing at her
      cs.push(jc);
    }
    v.set("corners", cs);
  }
  if (!s.doorways.empty()) {  // as objects: Unity's JsonUtility reads no nested arrays
    json::Value ds = json::Value::array();
    for (const auto& d : s.doorways) {
      json::Value jd = json::Value::object();
      jd.set("x0", d.x0).set("y0", d.y0).set("x1", d.x1).set("y1", d.y1);
      ds.push(jd);
    }
    v.set("doorways", ds);
  }
  if (!s.walls.empty()) {  // the wall runs with what ends each (Quest 8)
    json::Value ws = json::Value::array();
    for (const auto& w : s.walls) {
      json::Value jw = json::Value::object();
      jw.set("x0", w.x0).set("y0", w.y0).set("x1", w.x1).set("y1", w.y1);
      jw.set("end0", wall_end_name(w.end0)).set("end1", wall_end_name(w.end1));
      ws.push(jw);
    }
    v.set("walls", ws);
  }
  return v.dump();
}

}  // namespace wire
}  // namespace eyes
}  // namespace tifa
