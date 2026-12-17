// A very small JSON value: enough for the bridge protocol, no dependencies.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace tifa {
namespace json {

class Value {
 public:
  enum Type { Null, Bool, Number, String, Array, Object };

  Value() = default;
  Value(bool b) : type_(Bool), b_(b) {}
  Value(double d) : type_(Number), n_(d) {}
  Value(int i) : type_(Number), n_(i) {}
  Value(float f) : type_(Number), n_(f) {}
  Value(const char* s) : type_(String), s_(s) {}
  Value(const std::string& s) : type_(String), s_(s) {}
  static Value array() { Value v; v.type_ = Array; return v; }
  static Value object() { Value v; v.type_ = Object; return v; }

  Type type() const { return type_; }
  bool is_null() const { return type_ == Null; }
  bool is_number() const { return type_ == Number; }
  bool is_string() const { return type_ == String; }
  bool is_array() const { return type_ == Array; }
  bool is_object() const { return type_ == Object; }
  bool as_bool(bool dflt = false) const { return type_ == Bool ? b_ : (type_ == Number ? n_ != 0 : dflt); }
  double as_number(double dflt = 0) const { return type_ == Number ? n_ : dflt; }
  const std::string& as_string() const { return s_; }
  size_t size() const { return type_ == Array ? a_.size() : (type_ == Object ? o_.size() : 0); }
  bool has(const std::string& k) const { return type_ == Object && o_.count(k) > 0; }
  const Value& operator[](const std::string& k) const {
    static const Value none;
    auto it = o_.find(k);
    return it == o_.end() ? none : it->second;
  }
  const Value& operator[](size_t i) const {
    static const Value none;
    return i < a_.size() ? a_[i] : none;
  }
  const std::vector<Value>& items() const { return a_; }
  const std::map<std::string, Value>& fields() const { return o_; }

  Value& set(const std::string& k, Value v) {
    type_ = Object;
    o_[k] = std::move(v);
    return *this;
  }
  Value& push(Value v) {
    type_ = Array;
    a_.push_back(std::move(v));
    return *this;
  }

  std::string dump() const {
    std::string out;
    dump_to(out);
    return out;
  }

  // Returns false and fills err on malformed input.
  static bool parse(const std::string& text, Value& out, std::string& err) {
    size_t pos = 0;
    if (!parse_value(text, pos, out, err)) return false;
    skip_ws(text, pos);
    if (pos != text.size()) {
      err = "trailing characters";
      return false;
    }
    return true;
  }

 private:
  static void skip_ws(const std::string& t, size_t& p) {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t')) ++p;
  }
  static bool parse_string(const std::string& t, size_t& p, std::string& out, std::string& err) {
    if (p >= t.size() || t[p] != '"') { err = "expected string"; return false; }
    ++p;
    while (p < t.size() && t[p] != '"') {
      char c = t[p++];
      if (c == '\\') {
        if (p >= t.size()) { err = "bad escape"; return false; }
        char e = t[p++];
        switch (e) {
          case '"': out += '"'; break;
          case '\\': out += '\\'; break;
          case '/': out += '/'; break;
          case 'b': out += '\b'; break;
          case 'f': out += '\f'; break;
          case 'n': out += '\n'; break;
          case 'r': out += '\r'; break;
          case 't': out += '\t'; break;
          case 'u': {
            if (p + 4 > t.size()) { err = "bad unicode escape"; return false; }
            unsigned code = static_cast<unsigned>(std::strtoul(t.substr(p, 4).c_str(), nullptr, 16));
            p += 4;
            if (code < 0x80) out += static_cast<char>(code);
            else if (code < 0x800) { out += static_cast<char>(0xC0 | (code >> 6)); out += static_cast<char>(0x80 | (code & 0x3F)); }
            else { out += static_cast<char>(0xE0 | (code >> 12)); out += static_cast<char>(0x80 | ((code >> 6) & 0x3F)); out += static_cast<char>(0x80 | (code & 0x3F)); }
            break;
          }
          default: err = "bad escape"; return false;
        }
      } else {
        out += c;
      }
    }
    if (p >= t.size()) { err = "unterminated string"; return false; }
    ++p;
    return true;
  }
  static bool parse_value(const std::string& t, size_t& p, Value& out, std::string& err) {
    skip_ws(t, p);
    if (p >= t.size()) { err = "unexpected end"; return false; }
    const char c = t[p];
    if (c == '{') {
      ++p;
      out = object();
      skip_ws(t, p);
      if (p < t.size() && t[p] == '}') { ++p; return true; }
      while (true) {
        skip_ws(t, p);
        std::string key;
        if (!parse_string(t, p, key, err)) return false;
        skip_ws(t, p);
        if (p >= t.size() || t[p] != ':') { err = "expected ':'"; return false; }
        ++p;
        Value v;
        if (!parse_value(t, p, v, err)) return false;
        out.o_[key] = std::move(v);
        skip_ws(t, p);
        if (p < t.size() && t[p] == ',') { ++p; continue; }
        if (p < t.size() && t[p] == '}') { ++p; return true; }
        err = "expected ',' or '}'";
        return false;
      }
    }
    if (c == '[') {
      ++p;
      out = array();
      skip_ws(t, p);
      if (p < t.size() && t[p] == ']') { ++p; return true; }
      while (true) {
        Value v;
        if (!parse_value(t, p, v, err)) return false;
        out.a_.push_back(std::move(v));
        skip_ws(t, p);
        if (p < t.size() && t[p] == ',') { ++p; continue; }
        if (p < t.size() && t[p] == ']') { ++p; return true; }
        err = "expected ',' or ']'";
        return false;
      }
    }
    if (c == '"') {
      std::string s;
      if (!parse_string(t, p, s, err)) return false;
      out = Value(s);
      return true;
    }
    if (t.compare(p, 4, "true") == 0) { p += 4; out = Value(true); return true; }
    if (t.compare(p, 5, "false") == 0) { p += 5; out = Value(false); return true; }
    if (t.compare(p, 4, "null") == 0) { p += 4; out = Value(); return true; }
    char* end = nullptr;
    const double d = std::strtod(t.c_str() + p, &end);
    if (end == t.c_str() + p) { err = "unexpected character"; return false; }
    p = static_cast<size_t>(end - t.c_str());
    out = Value(d);
    return true;
  }
  static void dump_string(const std::string& s, std::string& out) {
    out += '"';
    for (char c : s) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (static_cast<unsigned char>(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
          } else {
            out += c;
          }
      }
    }
    out += '"';
  }
  void dump_to(std::string& out) const {
    switch (type_) {
      case Null: out += "null"; break;
      case Bool: out += b_ ? "true" : "false"; break;
      case Number: {
        char buf[32];
        if (n_ == static_cast<double>(static_cast<long long>(n_)) && n_ > -1e15 && n_ < 1e15)
          std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(n_));
        else {
          // Short where that loses nothing a float holds; otherwise enough
          // digits that a float read back is the very same float (a saved
          // temperament that has drifted must load exactly as it was).
          std::snprintf(buf, sizeof buf, "%.6g", n_);
          if (static_cast<float>(std::strtod(buf, nullptr)) != static_cast<float>(n_)) std::snprintf(buf, sizeof buf, "%.9g", n_);
        }
        out += buf;
        break;
      }
      case String: dump_string(s_, out); break;
      case Array: {
        out += '[';
        bool first = true;
        for (const auto& v : a_) {
          if (!first) out += ',';
          first = false;
          v.dump_to(out);
        }
        out += ']';
        break;
      }
      case Object: {
        out += '{';
        bool first = true;
        for (const auto& kv : o_) {
          if (!first) out += ',';
          first = false;
          dump_string(kv.first, out);
          out += ':';
          kv.second.dump_to(out);
        }
        out += '}';
        break;
      }
    }
  }

  Type type_ = Null;
  bool b_ = false;
  double n_ = 0;
  std::string s_;
  std::vector<Value> a_;
  std::map<std::string, Value> o_;
};

}  // namespace json
}  // namespace tifa
