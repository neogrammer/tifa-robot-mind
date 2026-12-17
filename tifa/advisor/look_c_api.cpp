// Her eyes' matcher inside her own head, behind a C API (include/tifa/look_c_api.h), in the advisor's library.
#define TIFA_ADVISOR_NATIVE_BUILD 1
#include "tifa/look_c_api.h"

#include <cstdio>
#include <exception>
#include <mutex>
#include <string>

#include "look.h"
#include "tifa/json_min.h"

namespace {

using tifa::json::Value;

tifa::look::Matcher& matcher() {
  static tifa::look::Matcher m;
  return m;
}
std::mutex g_error_lock;
std::string g_error;
void set_error(const std::string& e) {
  std::lock_guard<std::mutex> hold(g_error_lock);
  g_error = e;
}
// A string handed out: good until this thread's next call.
const char* hand_out(const std::string& s) {
  static thread_local std::string kept;
  kept = s;
  return kept.c_str();
}
std::string quoted(const std::string& s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
      out += buf;
    } else {
      out += c;
    }
  }
  return out + "\"";
}
std::string number(double v, const char* form) {
  char buf[48];
  std::snprintf(buf, sizeof buf, form, v);
  return buf;
}

}  // namespace

extern "C" {

int tifa_advisor_look_open(const char* options_json) {
  try {
    Value v;
    std::string why;
    const std::string text = options_json != nullptr ? options_json : "";
    if (!Value::parse(text, v, why) || !v.is_object()) {
      set_error("the matcher's options are not a JSON object" + (why.empty() ? std::string() : " (" + why + ")"));
      return 0;
    }
    tifa::look::Matcher::Options o;
    for (const auto& kv : v.fields()) {
      const std::string& k = kv.first;
      if (k == "model") o.model = kv.second.as_string();
      else if (k == "names") o.names = kv.second.as_string();
      else if (k == "vectors") o.vectors = kv.second.as_string();
      else if (k == "runtime") o.runtime = kv.second.as_string();
      else if (k == "threads") o.threads = static_cast<int>(kv.second.as_number(2));
      else {
        set_error("unknown option for the matcher: " + k);
        return 0;
      }
    }
    if (o.model.empty() || o.names.empty() || o.vectors.empty()) {
      set_error("the matcher wants \"model\", \"names\" and \"vectors\"");
      return 0;
    }
    std::string err;
    if (!matcher().open(o, err)) {
      set_error(err);
      return 0;
    }
    set_error("");
    return 1;
  } catch (const std::exception& e) {
    set_error(std::string("the matcher could not be opened: ") + e.what());
    return 0;
  } catch (...) {
    set_error("the matcher could not be opened");
    return 0;
  }
}

const char* tifa_advisor_look_error(void) {
  std::lock_guard<std::mutex> hold(g_error_lock);
  return hand_out(g_error);
}

const char* tifa_advisor_look_match(const unsigned char* pixels, int width, int height, int channels, int bottom_up) {
  try {
    const tifa::look::Rgb picture = tifa::look::to_rgb(pixels, width, height, channels, bottom_up != 0);
    if (picture.empty()) {
      set_error("not a picture: " + std::to_string(width) + " by " + std::to_string(height) + ", " + std::to_string(channels) + " bytes a pixel");
      return hand_out("");
    }
    tifa::look::Answer a;
    std::string err;
    if (!matcher().match(picture, a, err)) {
      set_error(err);
      return hand_out("");
    }
    std::string out = "{\"name\":" + quoted(a.name) + ",\"sure\":" + number(a.sure, "%.3f") + ",\"top\":[";
    for (size_t i = 0; i < a.top.size(); ++i) out += std::string(i ? "," : "") + "[" + quoted(a.top[i].first) + "," + number(a.top[i].second, "%.3f") + "]";
    out += "],\"ms\":" + number(a.ms, "%.1f") + "}";
    return hand_out(out);
  } catch (const std::exception& e) {
    set_error(std::string("the look failed: ") + e.what());
    return hand_out("");
  } catch (...) {
    set_error("the look failed");
    return hand_out("");
  }
}

const char* tifa_advisor_look_status(void) {
  try {
    const auto& m = matcher();
    return hand_out(std::string("{\"ready\":") + (m.ready() ? "true" : "false") + ",\"names\":" + std::to_string(m.names()) + ",\"runtime\":" + quoted(m.runtime_version()) +
                    ",\"looks\":" + std::to_string(m.looks()) + "}");
  } catch (...) {
    return hand_out("{\"ready\":false,\"names\":0,\"runtime\":\"\",\"looks\":0}");
  }
}

void tifa_advisor_look_close(void) {
  try {
    matcher().close();
  } catch (...) {
  }
}

}  // extern "C"
