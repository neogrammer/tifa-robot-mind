// tifa_bridge (iteration 12): what the bridge does with her ears and her
// voice, two programs of their own it links to with --ears and --voice.
// Header only, so the tests can check it without a socket.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "tifa/core.h"
#include "tifa/json_min.h"

namespace tifa {
namespace bridge {

// The ears' answer to {"cmd":"heard"}: each word goes into the observation
// as heard, with its confidence, placed where the speaker is: the person
// nearest Tifa among the sightings, or Tifa's own place when nobody is in
// view (then the mind says it heard it from nobody it can see). With a
// stereo pair (iteration 15) the ears say which side a voice came from
// ("bearing", off straight ahead, front and back alike): the words go to
// the person nearest that line among the sightings, within kVoiceCone of it
// on either side, before or behind her (the nearest person at all when
// nobody is near it), and with nobody in view at all, along that line,
// kVoiceGuess ahead, for the mind to go and look (place_voice). A body that
// knows who spoke (Unity, a microphone array) places the words itself and
// does not need this. Each noise (iteration 13) goes in as a sound from
// nowhere she can tell, or (iteration 14, a stereo pair) from the angle off
// straight ahead the ears give it, front and back alike. Returns how many
// words and noises were added; false with err for an answer that is not
// the ears'.
constexpr float kVoiceCone = 35.f;   // degrees either side of the voice's line a person counts as on it
constexpr float kVoiceGuess = 2.5f;  // how far along the line a voice is placed with nobody in view
inline void place_voice(const Observation& obs, bool has_bearing, float bearing, float& sx, float& sy) {
  sx = obs.x;
  sy = obs.y;
  float best = 1e9f;
  bool on_line = false;
  const float head = obs.view.known ? std::atan2(obs.view.dy, obs.view.dx) * 57.29578f : 0.f;
  for (const auto& s : obs.sightings) {
    bool person = false;
    for (const auto& q : s.qualities) person = person || (q.key == "kind" && q.tag == "person" && q.confidence >= kGlimpsed);
    if (!person) continue;
    const float d = dist(obs.x, obs.y, s.x, s.y);
    bool near_line = false;
    if (has_bearing && obs.view.known && d > 1e-3f) {
      // The angle from straight ahead to them, and its mirror behind her: either within the cone.
      float to = std::atan2(s.y - obs.y, s.x - obs.x) * 57.29578f - head;
      while (to > 180.f) to -= 360.f;
      while (to < -180.f) to += 360.f;
      const float off_front = std::fabs(to - bearing), off_back = std::fabs(to - (180.f - bearing));
      near_line = (std::min)((std::min)(off_front, std::fabs(off_front - 360.f)), (std::min)(off_back, std::fabs(off_back - 360.f))) <= kVoiceCone;
    }
    if (near_line && !on_line) {  // the first one on the line beats every one off it
      on_line = true;
      best = d;
      sx = s.x;
      sy = s.y;
    } else if (near_line == on_line && d < best) {
      best = d;
      sx = s.x;
      sy = s.y;
    }
  }
  if (best >= 1e9f && has_bearing && obs.view.known) {
    // Nobody in view: along the voice's line, ahead of her (the mind looks
    // behind too when it finds nobody there).
    const float a = (head + bearing) / 57.29578f;
    sx = obs.x + kVoiceGuess * std::cos(a);
    sy = obs.y + kVoiceGuess * std::sin(a);
    if (obs.extent.known) {
      sx = (std::max)(obs.extent.xmin + 0.3f, (std::min)(obs.extent.xmax - 0.3f, sx));
      sy = (std::max)(obs.extent.ymin + 0.3f, (std::min)(obs.extent.ymax - 0.3f, sy));
    }
  }
}
// notes, when given, gets one line per word for the console (iteration 15):
// what was heard, how sure, its side when the ears gave one, and where the
// words were placed.
inline bool add_heard(const std::string& ears_reply, Observation& obs, int& added, std::string& err, std::vector<std::string>* notes = nullptr) {
  added = 0;
  json::Value v;
  if (!json::Value::parse(ears_reply, v, err) || !v.is_object() || !v["heard"].is_array()) {
    if (err.empty()) err = "not an answer from the ears: " + ears_reply.substr(0, 80);
    return false;
  }
  for (const auto& jw : v["heard"].items()) {
    Heard h;
    h.word = jw["word"].as_string();
    if (h.word.empty()) continue;
    h.conf = clamp01(static_cast<float>(jw["conf"].as_number(1.0)));
    const bool has_bearing = jw.has("bearing") && jw["bearing"].is_number();
    const float bearing = has_bearing ? static_cast<float>(jw["bearing"].as_number()) : 0.f;
    place_voice(obs, has_bearing, bearing, h.x, h.y);
    obs.heard.push_back(h);
    added++;
    if (notes) {
      char line[256];
      if (has_bearing)
        std::snprintf(line, sizeof line, "heard \"%s\" (%.0f%% sure), from %.0f degrees to her %s (or behind): placed at (%.0f, %.0f)", h.word.c_str(),
                      h.conf * 100.f, std::fabs(bearing), bearing >= 0.f ? "left" : "right", h.x, h.y);
      else
        std::snprintf(line, sizeof line, "heard \"%s\" (%.0f%% sure): placed at (%.0f, %.0f)", h.word.c_str(), h.conf * 100.f, h.x, h.y);
      notes->push_back(line);
    }
  }
  // Noises (iteration 13): sounds from nowhere she can tell, with how loud.
  // A microphone has no direction; a body that knows where a sound came
  // from (Unity's TifaNoise) places its own sounds and does not need this.
  for (const auto& js : v["sounds"].items()) {
    Sound sd;
    sd.placed = false;
    sd.x = obs.x;
    sd.y = obs.y;
    sd.kind = js["kind"].as_string().empty() ? std::string("noise") : js["kind"].as_string();
    sd.level = clamp01(static_cast<float>(js["level"].as_number(0.5)));
    if (js.has("bearing") && js["bearing"].is_number()) {
      sd.has_bearing = true;
      sd.bearing = static_cast<float>(js["bearing"].as_number());
      sd.relative = !js.has("relative") || js["relative"].as_bool();
      sd.front_back = !js.has("front_back") || js["front_back"].as_bool();
    }
    obs.sounds.push_back(sd);
    added++;
  }
  return true;
}

// Whether an intent is something she says aloud, and the line for the
// voice: {"say": "...", "loud": true}. What she types into a look-up is not
// said. Stepping in or moving a thing aside carries its words on every tick
// of the act: the same words within kSameWordsTicks are said once.
constexpr Tick kSameWordsTicks = 25;
class VoiceGate {
 public:
  bool line_to_say(const Intent& it, Tick t, std::string& line) {
    if (it.text.empty()) return false;
    if (it.act != Act::Say && it.act != Act::Offer && it.act != Act::StepIn && it.act != Act::MoveAside) return false;
    if (it.text == last_ && t - last_t_ <= kSameWordsTicks && t >= last_t_) {
      last_t_ = t;  // still saying it: the gate stays shut while it goes on
      return false;
    }
    last_ = it.text;
    last_t_ = t;
    json::Value v = json::Value::object();
    v.set("say", it.text);
    if (it.loud) v.set("loud", true);
    line = v.dump();
    return true;
  }

 private:
  std::string last_;
  Tick last_t_ = -1000000;
};
inline bool line_to_say(const Intent& it, std::string& line) {
  VoiceGate fresh;
  return fresh.line_to_say(it, 0, line);
}

}  // namespace bridge
}  // namespace tifa
