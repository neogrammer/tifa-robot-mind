// Her eyes as a library (Tifa on the Quest, phase 2): see include/tifa/eyes_c_api.h.
// The same steps as the program's server loop (server.cpp), with the
// frame's bytes handed over by pointer instead of read from a socket.
#define TIFA_EYES_NATIVE_BUILD 1
#include "tifa/eyes_c_api.h"

#include <string>

#include "tifa/json_min.h"
#include "vision.h"
#include "wire.h"

struct tifa_eyes {
  tifa::eyes::Eyes eyes;
  std::string gallery;
  std::string log;
  std::string out;  // the last string handed back: valid until the next call
  explicit tifa_eyes(const tifa::eyes::Config& cfg) : eyes(cfg) {}
};

namespace {
std::string g_last_error;
const char* kVersion = "tifa_eyes 16.1 (Tifa on the Quest, phase 2: her eyes on the headset)";

std::string error_line(const std::string& why) {
  tifa::json::Value e = tifa::json::Value::object();
  e.set("error", why);
  return e.dump();
}

// What the program's server says to a control line (server.cpp).
std::string command_reply(tifa_eyes* h, const std::string& cmd) {
  using tifa::json::Value;
  Value v = Value::object();
  if (cmd == "ping") {
    v.set("ok", true).set("faces", h->eyes.faces().ready()).set("known", static_cast<int>(h->eyes.faces().gallery().size()));
  } else if (cmd == "save") {
    std::string err;
    const bool ok = h->gallery.empty() || h->eyes.faces().save(h->gallery, err);
    v.set("ok", ok);
    if (!ok) v.set("error", "could not save the faces: " + err);
  } else if (cmd == "faces") {
    Value names = Value::array();
    for (const auto& e : h->eyes.faces().gallery()) names.push(e.name);
    v.set("faces", names);
  } else {
    v.set("error", "unknown command: " + cmd);
  }
  return v.dump();
}
}  // namespace

extern "C" {

const char* tifa_eyes_version(void) { return kVersion; }

const char* tifa_eyes_last_error(void) { return g_last_error.c_str(); }

tifa_eyes* tifa_eyes_create(const char* options_json) {
  std::string models, yunet, sface, gallery;
  if (options_json != nullptr && options_json[0] != '\0') {
    tifa::json::Value v;
    std::string err;
    if (!tifa::json::Value::parse(options_json, v, err)) {
      g_last_error = "options: " + err;
      return nullptr;
    }
    if (!v.is_object()) {
      g_last_error = "options: the options are not a JSON object";
      return nullptr;
    }
    for (const auto& kv : v.fields()) {
      std::string* into = kv.first == "models" ? &models : kv.first == "yunet" ? &yunet : kv.first == "sface" ? &sface
                         : kv.first == "gallery" ? &gallery : nullptr;
      if (into == nullptr) {
        g_last_error = "options: unknown option: " + kv.first;
        return nullptr;
      }
      if (!kv.second.is_string()) {
        g_last_error = "options: " + kv.first + " should be a string";
        return nullptr;
      }
      *into = kv.second.as_string();
    }
  }
  if (!models.empty()) {
    if (yunet.empty()) yunet = models + "/face_detection_yunet_2023mar.onnx";
    if (sface.empty()) sface = models + "/face_recognition_sface_2021dec.onnx";
  }
  tifa::eyes::Config cfg;
  cfg.yunet_model = yunet;
  cfg.sface_model = sface;
  tifa_eyes* h = new tifa_eyes(cfg);
  h->gallery = gallery;
  std::string err;
  // The same notes the program prints at start.
  if (yunet.empty() && sface.empty()) {
    h->log += "tifa_eyes: no face models (models): she will see no faces\n";
  } else if (!h->eyes.load_faces(err)) {
    h->log += "tifa_eyes: " + err + ": she will see no faces\n";
  } else {
    h->log += "tifa_eyes: faces on (YuNet finds them, SFace tells them apart)\n";
  }
  if (!gallery.empty()) {
    if (h->eyes.faces().load(gallery, err))
      h->log += "tifa_eyes: knows " + std::to_string(h->eyes.faces().gallery().size()) + " faces from " + gallery + "\n";
    else
      h->log += "tifa_eyes: no faces known yet (" + err + "); they will be kept in " + gallery + "\n";
  }
  g_last_error.clear();
  return h;
}

const char* tifa_eyes_take_log(tifa_eyes* h) {
  if (h == nullptr) return "";
  h->out.swap(h->log);
  h->log.clear();
  return h->out.c_str();
}

const char* tifa_eyes_see(tifa_eyes* h, const char* header_line, const void* color, size_t color_bytes, const void* depth,
                          size_t depth_bytes, const void* heat, size_t heat_bytes) {
  if (h == nullptr) return "{\"error\":\"no handle\"}";
  tifa::eyes::wire::Header hd;
  std::string err;
  if (!tifa::eyes::wire::parse_header(header_line != nullptr ? std::string(header_line) : std::string(), hd, err)) {
    h->out = error_line(err);
    return h->out.c_str();
  }
  if (!hd.cmd.empty()) {
    h->out = command_reply(h, hd.cmd);
    return h->out.c_str();
  }
  // Exactly the bytes the header says, as the program reads them off the socket.
  if (color_bytes < hd.cbytes || depth_bytes < hd.dbytes || heat_bytes < hd.hbytes ||
      (hd.cbytes > 0 && color == nullptr) || (hd.dbytes > 0 && depth == nullptr) || (hd.hbytes > 0 && heat == nullptr)) {
    h->out = error_line("fewer bytes than the header says");
    return h->out.c_str();
  }
  const std::string c(static_cast<const char*>(color), hd.cbytes);
  const std::string d(static_cast<const char*>(depth), hd.dbytes);
  const std::string t(static_cast<const char*>(heat), hd.hbytes);
  tifa::eyes::Frame f;
  if (!tifa::eyes::wire::decode(hd, c, d, t, f, err)) {
    h->out = error_line(err);
    return h->out.c_str();
  }
  h->out = tifa::eyes::wire::reply(h->eyes.see(f));
  return h->out.c_str();
}

const char* tifa_eyes_command(tifa_eyes* h, const char* line) {
  if (h == nullptr) return "{\"error\":\"no handle\"}";
  // Only a control line is read here: {"cmd": "..."}. Anything else (a frame
  // header, say) is not one, whatever else may be wrong with it.
  tifa::json::Value v;
  std::string err;
  if (!tifa::json::Value::parse(line != nullptr ? std::string(line) : std::string(), v, err)) {
    h->out = error_line(err);
  } else if (!v.is_object() || !v.has("cmd") || !v["cmd"].is_string()) {
    h->out = error_line("not a control line (frames go to tifa_eyes_see)");
  } else {
    h->out = command_reply(h, v["cmd"].as_string());
  }
  return h->out.c_str();
}

void tifa_eyes_destroy(tifa_eyes* h) {
  if (h == nullptr) return;
  if (!h->gallery.empty()) {
    std::string err;
    h->eyes.faces().save(h->gallery, err);
  }
  delete h;
}

}  // extern "C"
