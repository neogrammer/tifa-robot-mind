// Tifa as a library (Tifa on the Quest, phase 1): see include/tifa/c_api.h.
#define TIFA_NATIVE_BUILD 1
#include "tifa/c_api.h"

#include <string>

#include "bridge_core.h"

struct tifa_bridge {
  tifa::bridge::BridgeCore core;
  std::string out;  // the last string handed back: valid until the next call
};

namespace {
std::string g_last_error;
const char* kVersion = "tifa 28 (T.I.F.A. q44, 27 November 2026: her advisor, her eyes' matcher, Wikipedia in her sleep; following until released, calls gone to all the way; needs answered, near shown, far led; her hand that holds, doors and light switches; her advisor's slow lane, her waits for an answer from when her voice ends; her reflection lane, a door filed by her eyes; stairs that get her nowhere let be, and called the stairs; her weighted choice by dice of her own; one person, one record, an end to a need nobody can be found for; who and where she cannot get to, let be; her copies of the stairs made one, a face kept through gaps, strangers who fade, a no remembered, longer waits for things, a door kept to while she leads; two people at one spot, a voice by where it came from, a no to the right ask, a steady lead, still things still, a read name doubted)";
}  // namespace

extern "C" {

const char* tifa_bridge_version(void) { return kVersion; }

const char* tifa_bridge_last_error(void) { return g_last_error.c_str(); }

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
