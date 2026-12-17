#include "tifa/worldview.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

namespace tifa {

namespace {

const char* const kValueNames[kValueCount] = {"self-direction", "stimulation", "achievement",  "benevolence", "universalism",
                                              "security",       "conformity",  "tradition",    "hedonism"};
const char* const kValueWords[kValueCount] = {
    "making my own choices", "new and exciting things", "getting good at things",  "the people close to me",
    "everyone, strangers too", "keeping safe",         "doing what people ask",   "the old ways",
    "enjoying things"};

const char* const kDriveNames[kDriveCount] = {"charity", "curiosity", "attachment", "mastery", "autonomy"};

// What no belief, value or lifestyle may touch: named, so the file says why.
const std::set<std::string> kOutOfBounds = {"tired", "tiredness", "charge", "battery", "sleep", "stop", "stopped", "stopping",
                                            "hard rules", "rules", "virtue", "virtues", "power", "obey", "force"};
// Comments are welcome anywhere.
const std::set<std::string> kComments = {"about", "notes", "note", "comment"};

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

bool out_of_bounds(const std::string& key, const std::string& where, std::string& err) {
  if (!kOutOfBounds.count(lower(key))) return false;
  if (lower(key) == "power")
    err = where + ": \"power\" is not one of her values: status and control over people are never her goals (friend, not master)";
  else
    err = where + ": \"" + key + "\" is out of bounds: nothing in her worldview can touch her tiredness, her charge, being stopped, the hard rules or the virtues";
  return true;
}

bool check_keys(const json::Value& v, const std::set<std::string>& allowed, const std::string& where, std::string& err) {
  for (const auto& kv : v.fields()) {
    if (allowed.count(kv.first) || kComments.count(kv.first) || (!kv.first.empty() && kv.first[0] == '_')) continue;
    if (out_of_bounds(kv.first, where, err)) return false;
    err = where + ": unknown setting \"" + kv.first + "\"";
    return false;
  }
  return true;
}

bool read_number(const json::Value& v, float lo, float hi, const std::string& where, float& out, std::string& err) {
  if (!v.is_number()) {
    err = where + ": expected a number";
    return false;
  }
  const double x = v.as_number();
  if (!(x >= lo && x <= hi)) {
    char buf[96];
    std::snprintf(buf, sizeof buf, ": %g is out of range (%g to %g)", x, static_cast<double>(lo), static_cast<double>(hi));
    err = where + buf;
    return false;
  }
  out = static_cast<float>(x);
  return true;
}

bool read_text(const json::Value& v, const std::string& where, std::string& out, std::string& err) {
  if (!v.is_string() || trim(v.as_string()).empty()) {
    err = where + ": expected some words";
    return false;
  }
  out = trim(v.as_string());
  return true;
}

bool read_value_name(const std::string& name, const std::string& where, int& out, std::string& err) {
  if (out_of_bounds(name, where, err)) return false;
  out = value_index(name);
  if (out < 0) {
    err = where + ": \"" + name + "\" is not one of her values (";
    for (int k = 0; k < kValueCount; ++k) err += std::string(k ? ", " : "") + kValueNames[k];
    err += ")";
    return false;
  }
  return true;
}

const std::set<std::string> kLetters = {"E", "I", "S", "N", "T", "F", "J", "P", "calm", "wary"};

// How far a temperament leans toward a letter: -1 (the far end) to 1 (its own pure end).
float lean_toward(const Personality& p, const std::string& letter) {
  if (letter == "E") return (0.5f - p.ei) * 2.f;
  if (letter == "I") return (p.ei - 0.5f) * 2.f;
  if (letter == "S") return (0.5f - p.sn) * 2.f;
  if (letter == "N") return (p.sn - 0.5f) * 2.f;
  if (letter == "T") return (0.5f - p.tf) * 2.f;
  if (letter == "F") return (p.tf - 0.5f) * 2.f;
  if (letter == "J") return (0.5f - p.jp) * 2.f;
  if (letter == "P") return (p.jp - 0.5f) * 2.f;
  if (letter == "calm") return (0.5f - p.threat) * 2.f;
  if (letter == "wary") return (p.threat - 0.5f) * 2.f;
  return 0.f;
}

bool read_focus(const json::Value& jf, const std::string& where0, Focus& f, std::string& err) {
  if (!jf.is_object()) {
    err = where0 + ": expected a focus, {\"name\": ..., \"cues\": [...], \"lifts\": {...}}";
    return false;
  }
  if (!check_keys(jf, {"name", "cues", "lifts", "share"}, where0, err)) return false;
  if (!read_text(jf["name"], where0 + " name", f.name, err)) return false;
  const std::string where = where0 + " \"" + f.name + "\"";
  if (!jf["cues"].is_array() || jf["cues"].size() == 0) {
    err = where + ": needs at least one cue (a word such as \"buttons\", \"state: left out\", \"person\" or \"anything\")";
    return false;
  }
  for (const auto& c : jf["cues"].items()) {
    std::string cue;
    if (!read_text(c, where + " cue", cue, err)) return false;
    f.cues.push_back(lower(cue));
  }
  if (jf.has("lifts")) {
    if (!jf["lifts"].is_object()) {
      err = where + ": lifts are {\"drive\": times}, such as {\"curiosity\": 3}";
      return false;
    }
    for (const auto& kv : jf["lifts"].fields()) {
      if (out_of_bounds(kv.first, where, err)) return false;
      int d = -1;
      for (int k = 0; k < kDriveCount; ++k)
        if (lower(kv.first) == kDriveNames[k]) d = k;
      if (d < 0) {
        err = where + ": a focus lifts her drives only (charity, curiosity, attachment, mastery, autonomy), not \"" + kv.first + "\"";
        return false;
      }
      if (!read_number(kv.second, 1.f, 3.f, where + " lift on " + kv.first, f.lift[d], err)) return false;
    }
  }
  if (jf.has("share")) {
    if (jf["share"].type() != json::Value::Bool) {
      err = where + ": \"share\" is true or false";
      return false;
    }
    f.share = jf["share"].as_bool();
  }
  return true;
}

}  // namespace

const char* value_name(int v) { return (v >= 0 && v < kValueCount) ? kValueNames[v] : "?"; }
const char* value_words(int v) { return (v >= 0 && v < kValueCount) ? kValueWords[v] : "?"; }

int value_index(const std::string& name) {
  const std::string n = lower(trim(name));
  for (int k = 0; k < kValueCount; ++k)
    if (n == kValueNames[k]) return k;
  if (n == "self direction" || n == "selfdirection") return kSelfDirection;
  return -1;
}

bool Lifestyle::allowed(const Values& v, std::string* why_not) const {
  for (int k : values)
    if (v.v[k] < kValueAllows) {
      if (why_not) *why_not = std::string(value_name(k)) + " matters too little to me";
      return false;
    }
  return true;
}

float Lifestyle::fit(const Personality& p) const {
  float sum = 0.f, weight = 0.f;
  for (const auto& kv : fits) {
    sum += kv.second * lean_toward(p, kv.first);
    weight += std::fabs(kv.second);
  }
  return weight > 0.f ? sum / weight : 0.f;
}

const Belief* Worldview::find_belief(const std::string& name) const {
  for (const auto& b : beliefs)
    if (lower(b.name) == lower(trim(name))) return &b;
  return nullptr;
}

int Worldview::find_lifestyle(const std::string& name) const {
  for (size_t i = 0; i < lifestyles.size(); ++i)
    if (lower(lifestyles[i].name) == lower(trim(name))) return static_cast<int>(i);
  return -1;
}

bool worldview_from_json(const json::Value& v, Worldview& out, std::string& err) {
  Worldview wv;
  if (!v.is_object()) {
    err = "worldview: expected an object with \"beliefs\" and \"lifestyles\"";
    return false;
  }
  if (!check_keys(v, {"belief", "lifestyle_can_change", "beliefs", "lifestyles"}, "worldview", err)) return false;
  // Beliefs: each sets only how much her values matter. Nothing else.
  if (!v["beliefs"].is_array() || v["beliefs"].size() == 0) {
    err = "worldview: \"beliefs\" must list at least one belief";
    return false;
  }
  for (size_t i = 0; i < v["beliefs"].size(); ++i) {
    const auto& jb = v["beliefs"][i];
    const std::string where0 = "belief " + std::to_string(i + 1);
    if (!jb.is_object()) {
      err = where0 + ": expected {\"name\": ..., \"says\": ..., \"values\": {...}}";
      return false;
    }
    if (!check_keys(jb, {"name", "says", "values"}, where0, err)) return false;
    Belief b;
    if (!read_text(jb["name"], where0 + " name", b.name, err)) return false;
    const std::string where = "belief \"" + b.name + "\"";
    if (wv.find_belief(b.name)) {
      err = where + ": named twice";
      return false;
    }
    if (!read_text(jb["says"], where + " says", b.says, err)) return false;
    if (jb.has("values")) {
      if (!jb["values"].is_object()) {
        err = where + ": values are {\"value\": 0 to 1}, such as {\"stimulation\": 0.7}";
        return false;
      }
      for (const auto& kv : jb["values"].fields()) {
        int k = -1;
        if (!read_value_name(kv.first, where, k, err)) return false;
        if (!read_number(kv.second, 0.f, 1.f, where + " " + kv.first, b.values.v[k], err)) return false;
      }
    }
    wv.beliefs.push_back(b);
  }
  if (v.has("belief")) {
    if (!read_text(v["belief"], "worldview belief", wv.belief, err)) return false;
    if (lower(wv.belief) == "roll" || lower(wv.belief) == "rolled") {
      wv.belief = "roll";
    } else if (!wv.find_belief(wv.belief)) {
      err = "worldview: \"belief\" is \"" + wv.belief + "\", which is none of the beliefs listed (or \"roll\" to roll one at birth)";
      return false;
    } else {
      wv.belief = wv.find_belief(wv.belief)->name;
    }
  }
  if (v.has("lifestyle_can_change")) {
    if (v["lifestyle_can_change"].type() != json::Value::Bool) {
      err = "worldview: \"lifestyle_can_change\" is true or false";
      return false;
    }
    wv.lifestyle_can_change = v["lifestyle_can_change"].as_bool();
  }
  // Lifestyles: the lives she may choose from.
  if (v.has("lifestyles") && !v["lifestyles"].is_array()) {
    err = "worldview: \"lifestyles\" must be a list";
    return false;
  }
  for (size_t i = 0; i < v["lifestyles"].size(); ++i) {
    const auto& jl = v["lifestyles"][i];
    const std::string where0 = "lifestyle " + std::to_string(i + 1);
    if (!jl.is_object()) {
      err = where0 + ": expected {\"name\": ..., \"says\": ..., \"values\": [...], \"fits\": {...}, \"focuses\": [...]}";
      return false;
    }
    if (!check_keys(jl, {"name", "says", "values", "fits", "focuses", "frustration", "settle", "replay", "approval"}, where0, err)) return false;
    Lifestyle l;
    if (!read_text(jl["name"], where0 + " name", l.name, err)) return false;
    const std::string where = "lifestyle \"" + l.name + "\"";
    if (wv.find_lifestyle(l.name) >= 0) {
      err = where + ": named twice";
      return false;
    }
    if (!read_text(jl["says"], where + " says", l.says, err)) return false;
    if (jl.has("values")) {
      if (!jl["values"].is_array()) {
        err = where + ": values are the values it rests on, such as [\"stimulation\", \"self-direction\"]";
        return false;
      }
      for (const auto& jv : jl["values"].items()) {
        int k = -1;
        if (!jv.is_string() || !read_value_name(jv.as_string(), where, k, err)) {
          if (err.empty()) err = where + ": values are names, such as \"stimulation\"";
          return false;
        }
        l.values.push_back(k);
      }
    }
    if (jl.has("fits")) {
      if (!jl["fits"].is_object()) {
        err = where + ": fits are {\"letter\": weight}, such as {\"N\": 1, \"P\": 1}";
        return false;
      }
      for (const auto& kv : jl["fits"].fields()) {
        // One letter is written in capitals ("N"), the threat ends in words ("calm").
        std::string letter = trim(kv.first);
        if (letter.size() == 1) letter[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(letter[0])));
        else letter = lower(letter);
        if (!kLetters.count(letter)) {
          err = where + ": \"" + kv.first + "\" is not a letter it can fit (E, I, S, N, T, F, J, P, calm, wary)";
          return false;
        }
        float w = 0.f;
        if (!read_number(kv.second, -3.f, 3.f, where + " fit " + kv.first, w, err)) return false;
        l.fits[letter] = w;
      }
    }
    if (jl.has("focuses")) {
      if (!jl["focuses"].is_array()) {
        err = where + ": focuses must be a list";
        return false;
      }
      for (size_t j = 0; j < jl["focuses"].size(); ++j) {
        Focus f;
        if (!read_focus(jl["focuses"][j], where + " focus " + std::to_string(j + 1), f, err)) return false;
        l.focuses.push_back(f);
      }
    }
    if (jl.has("frustration") && !read_number(jl["frustration"], 0.5f, 1.5f, where + " frustration", l.frustration, err)) return false;
    if (jl.has("settle") && !read_number(jl["settle"], 0.5f, 2.f, where + " settle", l.settle, err)) return false;
    if (jl.has("replay") && !read_number(jl["replay"], 0.5f, 3.f, where + " replay", l.replay, err)) return false;
    if (jl.has("approval") && !read_number(jl["approval"], 0.5f, 1.5f, where + " approval", l.approval, err)) return false;
    wv.lifestyles.push_back(l);
  }
  out = wv;
  return true;
}

json::Value worldview_to_json(const Worldview& wv) {
  json::Value v = json::Value::object();
  v.set("belief", wv.belief).set("lifestyle_can_change", wv.lifestyle_can_change);
  json::Value bs = json::Value::array();
  for (const auto& b : wv.beliefs) {
    json::Value jb = json::Value::object();
    jb.set("name", b.name).set("says", b.says);
    json::Value vals = json::Value::object();
    for (int k = 0; k < kValueCount; ++k)
      if (b.values.v[k] != 0.5f) vals.set(kValueNames[k], b.values.v[k]);
    jb.set("values", vals);
    bs.push(jb);
  }
  v.set("beliefs", bs);
  json::Value ls = json::Value::array();
  for (const auto& l : wv.lifestyles) {
    json::Value jl = json::Value::object();
    jl.set("name", l.name).set("says", l.says);
    json::Value vals = json::Value::array();
    for (int k : l.values) vals.push(kValueNames[k]);
    jl.set("values", vals);
    json::Value fits = json::Value::object();
    for (const auto& kv : l.fits) fits.set(kv.first, kv.second);
    jl.set("fits", fits);
    json::Value fs = json::Value::array();
    for (const auto& f : l.focuses) {
      json::Value jf = json::Value::object();
      jf.set("name", f.name);
      json::Value cues = json::Value::array();
      for (const auto& c : f.cues) cues.push(c);
      jf.set("cues", cues);
      json::Value lifts = json::Value::object();
      for (int d = 0; d < kDriveCount; ++d)
        if (f.lift[d] != 1.f) lifts.set(kDriveNames[d], f.lift[d]);
      jf.set("lifts", lifts);
      if (f.share) jf.set("share", true);
      fs.push(jf);
    }
    jl.set("focuses", fs);
    if (l.frustration != 1.f) jl.set("frustration", l.frustration);
    if (l.settle != 1.f) jl.set("settle", l.settle);
    if (l.replay != 1.f) jl.set("replay", l.replay);
    if (l.approval != 1.f) jl.set("approval", l.approval);
    ls.push(jl);
  }
  v.set("lifestyles", ls);
  return v;
}

bool load_worldview(const std::string& path, Worldview& out, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot read " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  json::Value v;
  if (!json::Value::parse(ss.str(), v, err)) {
    err = path + ": " + err;
    return false;
  }
  if (!worldview_from_json(v, out, err)) {
    err = path + ": " + err;
    return false;
  }
  return true;
}

bool cue_matches(const std::string& cue, const std::vector<Quality>& qualities, bool is_person) {
  if (cue == "anything") return !is_person;
  if (cue == "person" || cue == "people" || cue == "someone") return is_person;
  const size_t colon = cue.find(':');
  if (colon != std::string::npos) {
    const std::string key = trim(cue.substr(0, colon)), tag = trim(cue.substr(colon + 1));
    for (const auto& q : qualities)
      if (!q.numeric && lower(q.key) == key && lower(q.tag) == tag) return true;
    return false;
  }
  for (const auto& q : qualities)
    if (!q.numeric && lower(q.tag) == cue) return true;
  return false;
}

// ---------------------------------------------------------------- the built-in copy

namespace {
#include "worldview_default.inc"
}  // namespace

const char* default_worldview_text() { return kDefaultWorldviewText; }

bool find_worldview(const std::string& path, Worldview& out, std::string& where, std::string& err) {
  if (!path.empty()) {
    where = path;
    return load_worldview(path, out, err);
  }
  std::ifstream probe("worldview.json", std::ios::binary);
  if (probe) {
    probe.close();
    where = "worldview.json";
    return load_worldview("worldview.json", out, err);
  }
  where = "the built-in worldview";
  out = default_worldview();
  return true;
}

const Worldview& default_worldview() {
  static const Worldview wv = [] {
    Worldview w;
    json::Value v;
    std::string err;
    if (json::Value::parse(kDefaultWorldviewText, v, err)) worldview_from_json(v, w, err);
    return w;
  }();
  return wv;
}

}  // namespace tifa
