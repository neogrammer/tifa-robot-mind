// Her advisor as a library (the world model, phase 1):
// include/tifa/advisor_c_api.h. The advisor (advisor.h) behind a C API: the
// options and the situations come in as JSON, the suggestions and the
// status go out as JSON, the way the mind's, the eyes' and the ears'
// libraries talk to the app.
#define TIFA_ADVISOR_NATIVE_BUILD 1
#include "tifa/advisor_c_api.h"

#include <cmath>
#include <exception>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "advisor.h"
#include "tifa/json_min.h"

struct tifa_advisor {
  std::unique_ptr<tifa::advisor::Advisor> advisor;
  std::string taken, status, log;  // the strings last handed out
};

namespace {

using tifa::advisor::Context;
using tifa::advisor::Options;
using tifa::json::Value;

const char* kVersion = "tifa_advisor 1.1 (the world model, phase 1: suggestions from the language model on the Pi 5; her eyes' matcher in her own head)";
std::string g_last_error;

std::string trim(const std::string& s) {
  const char* ws = " \t\r\n";
  const size_t a = s.find_first_not_of(ws);
  if (a == std::string::npos) return std::string();
  const size_t b = s.find_last_not_of(ws);
  return s.substr(a, b - a + 1);
}

// The JSON object in text (NULL or empty: an empty one); `what` is the
// start of the complaint ("the options are").
bool object_in(const char* text, Value& v, const char* what, std::string& err) {
  const std::string t = text ? text : "";
  if (trim(t).empty()) {
    v = Value::object();
    return true;
  }
  std::string why;
  if (!Value::parse(t, v, why) || !v.is_object()) {
    err = std::string(what) + " not a JSON object" + (why.empty() ? std::string() : " (" + why + ")");
    return false;
  }
  return true;
}

bool only_known(const Value& v, const std::vector<std::string>& known, const char* what, std::string& err) {
  for (const auto& kv : v.fields()) {
    bool listed = false;
    for (const auto& k : known) listed = listed || k == kv.first;
    if (!listed) {
      err = std::string("unknown ") + what + " \"" + kv.first + "\"";
      return false;
    }
  }
  return true;
}

bool string_at(const Value& v, const char* key, std::string& out, std::string& err) {
  const Value& x = v[key];
  if (x.is_null()) return true;
  if (!x.is_string()) {
    err = std::string("\"") + key + "\" should be a string";
    return false;
  }
  out = x.as_string();
  return true;
}

bool int_at(const Value& v, const char* key, int lo, int hi, int& out, std::string& err) {
  const Value& x = v[key];
  if (x.is_null()) return true;
  const double d = x.as_number();
  if (!x.is_number() || d != std::floor(d) || d < lo || d > hi) {
    err = std::string("\"") + key + "\" should be a whole number from " + std::to_string(lo) + " to " + std::to_string(hi);
    return false;
  }
  out = static_cast<int>(d);
  return true;
}

bool read_key(const std::string& path, std::string& key, std::string& err) {
  std::ifstream f(path.c_str(), std::ios::binary);
  if (!f) {
    err = "cannot read the key file " + path;
    return false;
  }
  std::ostringstream text;
  text << f.rdbuf();
  key = trim(text.str());
  if (key.empty()) {
    err = "the key file " + path + " is empty";
    return false;
  }
  return true;
}

bool options_from(const char* json, Options& o, std::string& err) {
  Value v;
  if (!object_in(json, v, "the options are", err)) return false;
  if (!only_known(v,
                  {"host", "port", "key", "key_file", "model", "instructions", "suggestions", "max_tokens", "card_tokens", "action_chars",
                   "reason_chars", "connect_ms", "answer_ms", "retry_ms"},
                  "option", err))
    return false;
  std::string key_file;
  if (!string_at(v, "host", o.host, err) || !int_at(v, "port", 1, 65535, o.port, err) || !string_at(v, "key", o.key, err) ||
      !string_at(v, "key_file", key_file, err) || !string_at(v, "model", o.model, err) ||
      !string_at(v, "instructions", o.instructions, err) || !int_at(v, "suggestions", 1, 10, o.suggestions, err) ||
      !int_at(v, "max_tokens", 16, 4096, o.max_tokens, err) || !int_at(v, "card_tokens", 16, 4096, o.card_tokens, err) ||
      !int_at(v, "action_chars", 8, 1000, o.action_chars, err) ||
      !int_at(v, "reason_chars", 0, 2000, o.reason_chars, err) || !int_at(v, "connect_ms", 100, 60000, o.connect_ms, err) ||
      !int_at(v, "answer_ms", 1000, 3600000, o.answer_ms, err) || !int_at(v, "retry_ms", 100, 3600000, o.retry_ms, err))
    return false;
  o.host = trim(o.host);
  if (o.host.empty()) {
    err = "\"host\" is empty";
    return false;
  }
  o.key = trim(o.key);
  key_file = trim(key_file);
  if (o.key.empty() && !key_file.empty() && !read_key(key_file, o.key, err)) return false;
  for (const char ch : o.key) {
    const unsigned char u = static_cast<unsigned char>(ch);
    if (u <= 0x20 || u == 0x7f) {
      err = "the key has a space or a line break in it";
      return false;
    }
  }
  return true;
}

bool context_from(const char* json, Context& c, std::string& err) {
  if (!json) {
    err = "no situation given";
    return false;
  }
  Value v;
  if (!object_in(json, v, "the situation is", err)) return false;
  if (!only_known(v, {"persona", "area", "working", "focus", "question", "choices", "schema", "instructions", "picture"}, "part of a situation", err)) return false;
  if (!string_at(v, "persona", c.persona, err) || !string_at(v, "area", c.area, err) || !string_at(v, "working", c.working, err) ||
      !string_at(v, "focus", c.focus, err) || !string_at(v, "question", c.question, err) || !string_at(v, "instructions", c.instructions, err) ||
      !string_at(v, "picture", c.picture, err))
    return false;
  // Her picture (19 November): base64 text and nothing else, so that it can go into a data URL as it is.
  for (const char ch : c.picture)
    if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '+' || ch == '/' || ch == '=')) {
      err = "\"picture\" should be a PNG as base64 text";
      return false;
    }
  // A card's form (Quest 19): a JSON schema, as an object or as text.
  const Value& schema = v["schema"];
  if (schema.is_object()) {
    c.schema = schema.dump();
  } else if (schema.is_string()) {
    c.schema = schema.as_string();
  } else if (!schema.is_null()) {
    err = "\"schema\" should be a JSON schema, as an object or as text";
    return false;
  }
  const Value& choices = v["choices"];
  if (choices.is_null()) return true;
  if (!choices.is_array()) {
    err = "\"choices\" should be a list of strings";
    return false;
  }
  for (const auto& x : choices.items()) {
    if (!x.is_string()) {
      err = "\"choices\" should be a list of strings";
      return false;
    }
    c.choices.push_back(x.as_string());
  }
  return true;
}

Value suggestion_json(const tifa::advisor::Suggestion& s) {
  Value v = Value::object();
  v.set("context", static_cast<double>(s.context))
      .set("index", s.index)
      .set("action", s.action)
      .set("confidence", s.confidence)
      .set("reason", s.reason)
      .set("answer", s.answer)
      .set("read", s.read)
      .set("cached", s.cached)
      .set("tokens", s.tokens)
      .set("seconds", std::round(s.seconds * 10.0) / 10.0);
  return v;
}

Value status_json(const tifa::advisor::Status& st) {
  Value v = Value::object();
  v.set("context", static_cast<double>(st.context))
      .set("busy", st.busy)
      .set("given", st.given)
      .set("wanted", st.wanted)
      .set("reachable", st.reachable)
      .set("requests", st.requests)
      .set("failed", st.failed)
      .set("error", st.error);
  return v;
}

}  // namespace

extern "C" {

const char* tifa_advisor_version(void) { return kVersion; }

tifa_advisor* tifa_advisor_create(const char* options_json) {
  Options o;
  std::string err;
  if (!options_from(options_json, o, err)) {
    g_last_error = err;
    return nullptr;
  }
  try {
    std::unique_ptr<tifa_advisor> h(new tifa_advisor);
    h->advisor.reset(new tifa::advisor::Advisor(o));
    g_last_error.clear();
    return h.release();
  } catch (const std::exception& e) {  // no thread to be had, or no memory
    g_last_error = std::string("cannot start the advisor: ") + e.what();
    return nullptr;
  }
}

const char* tifa_advisor_last_error(void) { return g_last_error.c_str(); }

unsigned long long tifa_advisor_ask(tifa_advisor* h, const char* context_json) {
  if (!h) {
    g_last_error = "no advisor";
    return 0;
  }
  Context c;
  std::string err;
  if (!context_from(context_json, c, err)) {
    g_last_error = err;
    return 0;
  }
  return static_cast<unsigned long long>(h->advisor->ask(c));
}

void tifa_advisor_stop(tifa_advisor* h) {
  if (h) h->advisor->stop();
}

const char* tifa_advisor_take(tifa_advisor* h) {
  if (!h) return "{\"suggestions\":[]}";
  Value list = Value::array();
  for (const auto& s : h->advisor->take()) list.push(suggestion_json(s));
  Value v = Value::object();
  v.set("suggestions", list);
  h->taken = v.dump();
  return h->taken.c_str();
}

const char* tifa_advisor_status(tifa_advisor* h) {
  if (!h) return "{\"error\":\"no advisor\"}";
  h->status = status_json(h->advisor->status()).dump();
  return h->status.c_str();
}

const char* tifa_advisor_take_log(tifa_advisor* h) {
  if (!h) return "";
  h->log = h->advisor->take_log();
  return h->log.c_str();
}

void tifa_advisor_destroy(tifa_advisor* h) { delete h; }

}  // extern "C"
