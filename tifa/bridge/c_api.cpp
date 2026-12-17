// Tifa as a library (Tifa on the Quest, phase 1): see include/tifa/c_api.h.
#define TIFA_NATIVE_BUILD 1
#include "tifa/words.h"
#include "tifa/json_min.h"
#include "tifa/c_api.h"

#include <string>

#include "bridge_core.h"

struct tifa_bridge {
  tifa::bridge::BridgeCore core;
  std::string out;  // the last string handed back: valid until the next call
};

namespace {
std::string g_last_error;
const char* kVersion = "tifa 29 (T.I.F.A. q45h, 17 December 2026: her advisor, her eyes' matcher, Wikipedia in her sleep; following until released, calls gone to all the way; needs answered, near shown, far led; her hand that holds, doors and light switches; her advisor's slow lane, her waits for an answer from when her voice ends; her reflection lane, a door filed by her eyes; stairs that get her nowhere let be, and called the stairs; her weighted choice by dice of her own; one person, one record, an end to a need nobody can be found for; who and where she cannot get to, let be; her copies of the stairs made one, a face kept through gaps, strangers who fade, a no remembered, longer waits for things, a door kept to while she leads; two people at one spot, a voice by where it came from, a no to the right ask, a steady lead, still things still, a read name doubted; a way home, a watch on every walk, a battery budget, attention until they say what they want, understanding a sentence, her trouble memory; the meaning after the word, her trouble memory kept through a restart; what is for washing hands taken up again; a no counts against a name first, a name a person gave first, handle is not hand; an ask from out of sight gone to as a call; a person's no settled by a person; no place from nowhere)";
}  // namespace

extern "C" {

const char* tifa_bridge_version(void) { return kVersion; }

const char* tifa_bridge_last_error(void) { return g_last_error.c_str(); }

// Quest 29: the needs she knows, by their words, as a JSON array (for the understanding server's lists).
const char* tifa_need_words_json(void) {
  static std::string out;
  if (out.empty()) {
    tifa::json::Value a = tifa::json::Value::array();
    for (const auto& w : tifa::need_words_all()) a.push(w);
    out = a.dump();
  }
  return out.c_str();
}

// q45c: the needs she knows with a few of the ways each is said, as a JSON array of {"need", "says"} (the
// understanding server's card lists them so).
const char* tifa_need_cues_json(void) {
  static std::string out;
  if (out.empty()) {
    tifa::json::Value a = tifa::json::Value::array();
    for (const auto& c : tifa::need_cues_all()) {
      tifa::json::Value ways = tifa::json::Value::array();
      for (const auto& w : c.says) ways.push(w);
      tifa::json::Value o = tifa::json::Value::object();
      o.set("need", c.words).set("says", ways);
      a.push(o);
    }
    out = a.dump();
  }
  return out.c_str();
}

// Quest 29: the phrases she knows (her ears' grammar and her phrase table), as a JSON array (the understanding
// server's other list).
const char* tifa_phrases_json(void) {
  static std::string out;
  if (out.empty()) {
    tifa::json::Value a = tifa::json::Value::array();
    for (const auto& w : tifa::all_phrases()) a.push(w);
    out = a.dump();
  }
  return out.c_str();
}

tifa_bridge* tifa_bridge_create(const char* options_json) {
  tifa::bridge::BridgeOptions opts;
  std::string err;
  if (options_json != nullptr && options_json[0] != '\0' && !tifa::bridge::options_from_json(options_json, opts, err)) {
    g_last_error = "options: " + err;
    return nullptr;
  }
  tifa_bridge* h = new tifa_bridge();
  if (!h->core.start(opts, err)) {
    g_last_error = err + "\n" + h->core.take_log();
    delete h;
    return nullptr;
  }
  h->core.world_connected();
  g_last_error.clear();
  return h;
}

const char* tifa_bridge_exchange(tifa_bridge* h, const char* line) {
  if (h == nullptr) return "{\"error\":\"no handle\"}";
  h->out = h->core.exchange(line != nullptr ? std::string(line) : std::string());
  return h->out.c_str();
}

const char* tifa_bridge_console(tifa_bridge* h, const char* words) {
  if (h == nullptr) return "";
  h->out = h->core.console(words != nullptr ? std::string(words) : std::string("help"));
  return h->out.c_str();
}

const char* tifa_bridge_take_log(tifa_bridge* h) {
  if (h == nullptr) return "";
  h->out = h->core.take_log();
  return h->out.c_str();
}

void tifa_bridge_save(tifa_bridge* h, const char* why) {
  if (h == nullptr) return;
  h->core.save(why != nullptr ? why : "asked");
}

void tifa_bridge_destroy(tifa_bridge* h) {
  if (h == nullptr) return;
  h->core.world_disconnected();
  delete h;
}

}  // extern "C"
