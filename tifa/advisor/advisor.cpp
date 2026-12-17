// The advisor (the world model, phase 1): advisor.h. One request per
// suggestion, over a connection of its own (Connection: close), the socket
// never blocking: every wait is in slices of a tenth of a second, looking
// between them whether the request is still wanted, so a superseded or
// stopped request is dropped at once and the server, seeing the connection
// close, stops working on it.
#include "advisor.h"

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

#include "net.h"
#include "tifa/json_min.h"

#ifndef _WIN32
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#endif

namespace tifa {
namespace advisor {

namespace {

using json::Value;
using net::kNoSocket;
using net::sock_t;

#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;  // a server gone away fails the send; it does not end the app
#else
constexpr int kSendFlags = 0;  // Windows has no SIGPIPE; Apple's sockets get SO_NOSIGPIPE below
#endif

constexpr int kSlice = 100;                         // ms: how often a wait looks whether it is still wanted
constexpr size_t kMostAnswer = 4u * 1024u * 1024u;  // an answer is a few kilobytes
constexpr size_t kMostLog = 64u * 1024u;            // a log nobody takes keeps its newest part

// Text.

std::string trim(const std::string& s) {
  const char* ws = " \t\r\n";
  const size_t a = s.find_first_not_of(ws);
  if (a == std::string::npos) return std::string();
  const size_t b = s.find_last_not_of(ws);
  return s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
  for (char& ch : s)
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  return s;
}

// An action as compared for repeats: lower case, one space between words,
// no quotes or stop at either end.
std::string plain(const std::string& s) {
  std::string out;
  bool space = false;
  for (char ch : lower(s)) {
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    out += ch;
  }
  const char* ends = ".!?,;:\"' ";
  const size_t a = out.find_first_not_of(ends);
  if (a == std::string::npos) return std::string();
  const size_t b = out.find_last_not_of(ends);
  return out.substr(a, b - a + 1);
}

std::string shorten(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n) + "..."; }

std::string seconds_text(int ms) {
  char buf[32];
  if (ms % 1000 == 0) std::snprintf(buf, sizeof buf, "%d s", ms / 1000);
  else std::snprintf(buf, sizeof buf, "%.1f s", ms / 1000.0);
  return buf;
}

// The choices not yet suggested, in their order.
std::vector<std::string> remaining(const std::vector<std::string>& choices, const std::vector<std::string>& already) {
  std::vector<std::string> left;
  for (const auto& c : choices) {
    bool given = false;
    for (const auto& a : already) given = given || a == c;
    if (!given) left.push_back(c);
  }
  return left;
}

// The choices trimmed, without empty ones or repeats (the grammar's list,
// and the count of suggestions there can be).
Context tidied(const Context& c) {
  Context t = c;
  t.choices.clear();
  for (const auto& raw : c.choices) {
    const std::string x = trim(raw);
    bool seen = x.empty();
    for (const auto& y : t.choices) seen = seen || y == x;
    if (!seen) t.choices.push_back(x);
  }
  return t;
}

int wanted_for(const Context& c, const Options& o) {
  if (!c.schema.empty()) return 1;  // a card: her question, answered once
  const int n = o.suggestions > 0 ? o.suggestions : 1;
  if (c.choices.empty()) return n;
  const int k = static_cast<int>(c.choices.size());
  return k < n ? k : n;
}

// Reading answers.

std::string text_of(const Value& v) {
  if (v.is_string()) return v.as_string();
  if (v.is_number()) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v.as_number());
    return buf;
  }
  return std::string();
}

// A whole percent from 0 to 100, from a number or a string ("85", "85%"); a
// fraction (0.85) given for a percent is taken as one.
int percent_of(const Value& v) {
  double p = 0;
  if (v.is_number()) p = v.as_number();
  else if (v.is_string()) p = std::strtod(v.as_string().c_str(), nullptr);
  if (p > 0 && p < 1) p *= 100;
  if (!(p >= 0)) p = 0;  // below 0, or not a number at all
  if (p > 100) p = 100;
  return static_cast<int>(std::lround(p));
}

// The words of an error answer: {"error":{"message":...}}, or a string.
std::string error_text(const Value& v) {
  const Value& e = v["error"];
  if (e.is_string()) return e.as_string();
  const std::string m = e["message"].as_string();
  return m.empty() ? e.dump() : m;
}

// A model that thinks aloud puts its thinking in <think> ... </think>.
std::string without_thinking(const std::string& s) {
  const size_t open = s.find("<think>");
  if (open == std::string::npos) return s;
  const size_t close = s.find("</think>", open);
  if (close == std::string::npos) return s.substr(0, open);  // cut off while still thinking
  return s.substr(0, open) + s.substr(close + 8);
}

// A server without the grammar may fence the JSON: ```json ... ```.
std::string without_fences(const std::string& s) {
  if (s.compare(0, 3, "```") != 0) return s;
  const size_t start = s.find('\n');
  if (start == std::string::npos) return s;
  std::string inner = s.substr(start + 1);
  const size_t end = inner.rfind("```");
  if (end != std::string::npos) inner = inner.substr(0, end);
  return trim(inner);
}

// Asking.

std::string system_text(const Context& c, const Options& o) {
  std::string s = !trim(c.instructions).empty() ? trim(c.instructions) : o.instructions.empty() ? default_instructions(o.reason_chars > 0) : trim(o.instructions);
  auto layer = [&s](const char* title, const std::string& text) {
    const std::string t = trim(text);
    if (t.empty()) return;
    s += "\n\n";
    s += title;
    s += '\n';
    s += t;
  };
  layer("Who she is:", c.persona);
  if (!c.schema.empty()) {  // a card: the layers are her own words (Tifa on the Quest 19)
    layer("Where she is, in her words:", c.area);
    layer("What she is doing and what her body can do, in her words:", c.working);
    layer("The thing in front of her, in her words:", c.focus);
    return s;
  }
  layer("This area, as she remembers it:", c.area);
  layer("Around her now:", c.working);
  layer("In her focus:", c.focus);
  return s;
}

std::string user_text(const Context& c, const std::vector<std::string>& already) {
  std::string q = trim(c.question);
  if (q.empty()) q = "What could she do next?";
  if (!already.empty()) {
    q += "\n\nAlready suggested:";
    for (const auto& a : already) q += "\n- " + a;
  }
  if (!c.choices.empty()) {
    q += already.empty() ? "\n\nChoose one of:" : "\n\nChoose one of the rest:";
    for (const auto& x : remaining(c.choices, already)) q += "\n- " + x;
  } else if (!already.empty()) {
    q += "\n\nSuggest something different.";
  }
  return q;
}

// The answer's shape, which llama-server turns into a grammar: nothing else
// can be written. Its properties are written in the order their names sort
// in (json_min's objects), which is the order wanted: the action first, then
// how sure, then why.
Value answer_schema(const Context& c, const std::vector<std::string>& already, const Options& o) {
  Value action = Value::object();
  action.set("type", "string");
  if (!c.choices.empty()) {
    Value list = Value::array();
    for (const auto& x : remaining(c.choices, already)) list.push(x);
    action.set("enum", list);
  } else {
    action.set("minLength", 1).set("maxLength", o.action_chars);
  }
  Value confidence = Value::object();
  confidence.set("type", "integer").set("minimum", 0).set("maximum", 100);
  Value properties = Value::object();
  properties.set("action", action).set("confidence", confidence);
  Value required = Value::array();
  required.push("action").push("confidence");
  if (o.reason_chars > 0) {
    Value reason = Value::object();
    reason.set("type", "string").set("minLength", 1).set("maxLength", o.reason_chars);
    properties.set("reason", reason);
    required.push("reason");
  }
  Value schema = Value::object();
  schema.set("type", "object").set("properties", properties).set("required", required).set("additionalProperties", false);
  return schema;
}

std::string http_request(const Options& o, const std::string& body) {
  std::string r = "POST /v1/chat/completions HTTP/1.1\r\n";
  r += "Host: " + o.host + ":" + std::to_string(o.port) + "\r\n";
  if (!o.key.empty() && o.key.find_first_of("\r\n") == std::string::npos) r += "Authorization: Bearer " + o.key + "\r\n";
  r += "Content-Type: application/json\r\n";
  r += "Accept: application/json\r\n";
  r += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  r += "Connection: close\r\n\r\n";
  r += body;
  return r;
}

// Sockets.

int socket_error() {
#ifdef _WIN32
  return WSAGetLastError();
#else
  return errno;
#endif
}

bool would_block(int e) {
#ifdef _WIN32
  return e == WSAEWOULDBLOCK;
#elif defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
  return e == EAGAIN || e == EWOULDBLOCK;
#else
  return e == EAGAIN;
#endif
}

bool interrupted(int e) {
#ifdef _WIN32
  return e == WSAEINTR;
#else
  return e == EINTR;
#endif
}

bool connecting(int e) {
#ifdef _WIN32
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
#else
  return e == EINPROGRESS || e == EINTR;
#endif
}

std::string describe(int e) {
#ifdef _WIN32
  switch (e) {
    case WSAECONNREFUSED: return "nothing is listening there (is tifa-llm running?)";
    case WSAETIMEDOUT: return "no answer (is the Pi on, and on this network?)";
    case WSAENETUNREACH:
    case WSAENETDOWN: return "that network cannot be reached (is this device on it?)";
    case WSAEHOSTUNREACH:
    case WSAEHOSTDOWN: return "that machine cannot be reached (is the Pi on, and on this network?)";
    case WSAECONNRESET: return "the connection was reset";
    case WSAECONNABORTED: return "the connection was dropped";
    case WSAEADDRNOTAVAIL: return "that address cannot be used";
    default: break;
  }
#else
  switch (e) {
    case ECONNREFUSED: return "nothing is listening there (is tifa-llm running?)";
    case ETIMEDOUT: return "no answer (is the Pi on, and on this network?)";
    case ENETUNREACH:
    case ENETDOWN: return "that network cannot be reached (is this device on it?)";
    case EHOSTUNREACH:
#ifdef EHOSTDOWN
    case EHOSTDOWN:
#endif
      return "that machine cannot be reached (is the Pi on, and on this network?)";
    case ECONNRESET: return "the connection was reset";
    case ECONNABORTED: return "the connection was dropped";
    case EPIPE: return "the connection was closed";
    case EADDRNOTAVAIL: return "that address cannot be used";
    default: break;
  }
#endif
  return "socket error " + std::to_string(e);
}

bool set_nonblocking(sock_t s) {
#ifdef _WIN32
  u_long on = 1;
  return ioctlsocket(s, FIONBIO, &on) == 0;
#else
  const int flags = fcntl(s, F_GETFL, 0);
  return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

enum class Wait { Ready, Late, Dropped };

// Until the socket can be read (or, with `write`, written), the clock passes
// `until`, or the request is no longer wanted. Ready includes a failure,
// which the call that follows meets.
Wait wait_on(sock_t s, bool write, std::int64_t until, const std::function<bool()>& dropped) {
  for (;;) {
    if (dropped()) return Wait::Dropped;
    const std::int64_t left = until - net::now_ms();
    if (left <= 0) return Wait::Late;
    const int ms = static_cast<int>(left < kSlice ? left : kSlice);
#ifdef _WIN32
    fd_set rd, wr, ex;
    FD_ZERO(&rd);
    FD_ZERO(&wr);
    FD_ZERO(&ex);
    if (write) FD_SET(s, &wr);
    else FD_SET(s, &rd);
    FD_SET(s, &ex);  // a connection that failed shows here, on Windows
    timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    const int n = select(0, &rd, &wr, &ex, &tv);
#else
    // poll, not select: a descriptor numbered past FD_SETSIZE (an app with
    // many files open) is fine here.
    pollfd p{};
    p.fd = s;
    p.events = static_cast<short>(write ? POLLOUT : POLLIN);
    const int n = poll(&p, 1, ms);
    if (n < 0 && errno == EINTR) continue;
#endif
    if (n != 0) return Wait::Ready;
  }
}

// A connection to the server within Options::connect_ms, not blocking.
sock_t connect_within(const Options& o, const std::function<bool()>& dropped, bool& was_dropped, std::string& err) {
  was_dropped = false;
  addrinfo hints;
  std::memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  addrinfo* found = nullptr;
  const std::string port = std::to_string(o.port);
  if (getaddrinfo(o.host.c_str(), port.c_str(), &hints, &found) != 0 || !found) {
    err = "cannot find " + o.host + " on the network (an address such as 192.168.0.7 needs no looking up)";
    return kNoSocket;
  }
  const std::int64_t until = net::now_ms() + o.connect_ms;
  sock_t s = kNoSocket;
  std::string why = "no address";
  for (addrinfo* a = found; a && s == kNoSocket && !was_dropped; a = a->ai_next) {
    sock_t t = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (t == kNoSocket) {
      why = describe(socket_error());
      continue;
    }
#if defined(SO_NOSIGPIPE)
    int one = 1;
    setsockopt(t, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    if (!set_nonblocking(t)) {
      why = describe(socket_error());
      net::close_socket(t);
      continue;
    }
    if (connect(t, a->ai_addr, static_cast<socklen_t>(a->ai_addrlen)) != 0) {
      const int e = socket_error();
      if (!connecting(e)) {
        why = describe(e);
        net::close_socket(t);
        continue;
      }
      const Wait w = wait_on(t, true, until, dropped);
      if (w == Wait::Dropped) {
        was_dropped = true;
        net::close_socket(t);
        break;
      }
      if (w == Wait::Late) {
        why = "no answer within " + seconds_text(o.connect_ms) + " (is the Pi on, and on this network?)";
        net::close_socket(t);
        continue;
      }
      int so = 0;
      socklen_t len = sizeof so;
      if (getsockopt(t, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so), &len) != 0) so = socket_error();
      if (so != 0) {
        why = describe(so);
        net::close_socket(t);
        continue;
      }
    }
    s = t;
  }
  freeaddrinfo(found);
  if (s == kNoSocket && !was_dropped) err = "cannot connect to " + o.host + ":" + port + ": " + why;
  return s;
}

// The head of an HTTP answer.
struct Head {
  int status = 0;
  long long length = -1;  // Content-Length; -1: not given
  bool chunked = false;
  size_t body_at = 0;
};

// The status line and headers in in[0, end); false when it is not HTTP.
bool read_head(const std::string& in, size_t end, Head& h) {
  size_t eol = in.find("\r\n");
  if (eol == std::string::npos || eol > end) eol = end;
  const std::string first = in.substr(0, eol);  // "HTTP/1.1 200 OK"
  const size_t sp = first.find(' ');
  if (first.compare(0, 5, "HTTP/") != 0 || sp == std::string::npos) return false;
  h.status = std::atoi(first.c_str() + sp + 1);
  if (h.status < 100 || h.status > 999) return false;
  size_t at = eol + 2;
  while (at < end) {
    size_t e = in.find("\r\n", at);
    if (e == std::string::npos || e > end) e = end;
    const std::string line = in.substr(at, e - at);
    const size_t colon = line.find(':');
    if (colon != std::string::npos) {
      const std::string name = lower(trim(line.substr(0, colon)));
      const std::string value = trim(line.substr(colon + 1));
      if (name == "content-length") h.length = std::strtoll(value.c_str(), nullptr, 10);
      if (name == "transfer-encoding" && lower(value).find("chunked") != std::string::npos) h.chunked = true;
    }
    at = e + 2;
  }
  h.body_at = end + 4;
  return true;
}

// A chunked body from `at`: 1 when whole (in out), 0 when more is to come,
// -1 when it is garbled.
int dechunk(const std::string& in, size_t at, std::string& out) {
  out.clear();
  for (;;) {
    const size_t eol = in.find("\r\n", at);
    if (eol == std::string::npos) return 0;
    const std::string size_line = in.substr(at, eol - at);  // the size in hex, maybe ";extensions"
    char* stop = nullptr;
    const unsigned long long n = std::strtoull(size_line.c_str(), &stop, 16);
    if (stop == size_line.c_str()) return -1;
    at = eol + 2;
    if (n == 0) {
      for (;;) {  // trailers, if any, then an empty line
        const size_t e = in.find("\r\n", at);
        if (e == std::string::npos) return 0;
        if (e == at) return 1;
        at = e + 2;
      }
    }
    if (n > kMostAnswer) return -1;
    if (in.size() < at + n + 2) return 0;
    out.append(in, at, static_cast<size_t>(n));
    at += static_cast<size_t>(n);
    if (in.compare(at, 2, "\r\n") != 0) return -1;
    at += 2;
  }
}

enum class Outcome { Answered, Failed, Dropped };

struct Reply {
  bool connected = false;  // the server took the connection
  int status = 0;          // its HTTP status
  std::string body;
  std::string error;       // when Failed
};

// One request and its whole answer (any status), within the options' times.
Outcome exchange(const Options& o, const std::string& request, const std::function<bool()>& dropped, Reply& r) {
  bool was_dropped = false;
  const sock_t s = connect_within(o, dropped, was_dropped, r.error);
  if (was_dropped) return Outcome::Dropped;
  if (s == kNoSocket) return Outcome::Failed;
  r.connected = true;
  struct Closer {
    sock_t s;
    ~Closer() { net::close_socket(s); }
  } closer{s};
  const std::int64_t until = net::now_ms() + o.answer_ms;

  size_t sent = 0;
  while (sent < request.size()) {
    const int n = static_cast<int>(send(s, request.data() + sent, static_cast<int>(request.size() - sent), kSendFlags));
    if (n > 0) {
      sent += static_cast<size_t>(n);
      continue;
    }
    const int e = socket_error();
    if (n < 0 && interrupted(e)) continue;
    if (n < 0 && would_block(e)) {
      const Wait w = wait_on(s, true, until, dropped);
      if (w == Wait::Dropped) return Outcome::Dropped;
      if (w == Wait::Late) {
        r.error = "the server took no request within " + seconds_text(o.answer_ms);
        return Outcome::Failed;
      }
      continue;
    }
    r.error = "the server hung up while being asked (" + describe(e) + ")";
    return Outcome::Failed;
  }

  std::string in;
  Head head;
  bool have_head = false;
  char chunk[16384];
  for (;;) {
    if (!have_head) {
      const size_t end = in.find("\r\n\r\n");
      if (end != std::string::npos) {
        if (!read_head(in, end, head)) {
          r.error = "the answer is not HTTP (is " + o.host + ":" + std::to_string(o.port) + " llama-server?)";
          return Outcome::Failed;
        }
        if (head.status < 200) {  // 100 Continue and the like: the answer follows
          in.erase(0, end + 4);
          head = Head();
          continue;
        }
        have_head = true;
        r.status = head.status;
      }
    }
    if (have_head) {
      if (head.chunked) {
        std::string body;
        const int whole = dechunk(in, head.body_at, body);
        if (whole < 0) {
          r.error = "the server's answer is garbled";
          return Outcome::Failed;
        }
        if (whole > 0) {
          r.body = body;
          return Outcome::Answered;
        }
      } else if (head.length >= 0 && in.size() - head.body_at >= static_cast<size_t>(head.length)) {
        r.body = in.substr(head.body_at, static_cast<size_t>(head.length));
        return Outcome::Answered;
      }
    }
    if (in.size() > kMostAnswer) {
      r.error = "the server's answer is too long";
      return Outcome::Failed;
    }
    const Wait w = wait_on(s, false, until, dropped);
    if (w == Wait::Dropped) return Outcome::Dropped;
    if (w == Wait::Late) {
      r.error = "no answer within " + seconds_text(o.answer_ms) + (in.empty() ? " (a long prompt, or the server busy?)" : "");
      return Outcome::Failed;
    }
    const int n = static_cast<int>(recv(s, chunk, static_cast<int>(sizeof chunk), 0));
    if (n > 0) {
      in.append(chunk, static_cast<size_t>(n));
      continue;
    }
    if (n < 0) {
      const int e = socket_error();
      if (would_block(e) || interrupted(e)) continue;
      r.error = "the connection failed while waiting for the answer (" + describe(e) + ")";
      return Outcome::Failed;
    }
    if (have_head && !head.chunked && head.length < 0) {  // an answer that runs to the close
      r.body = in.substr(head.body_at);
      return Outcome::Answered;
    }
    r.error = in.empty() ? "the server hung up without answering" : "the server hung up in the middle of its answer";
    return Outcome::Failed;
  }
}

// Statuses worth trying again after a while: a server starting (503, while
// it loads the model) or a gateway between.
bool passing(int status) { return status == 429 || status == 502 || status == 503 || status == 504; }

std::string answer_said(const std::string& body) {
  Value v;
  std::string err;
  if (Value::parse(body, v, err) && v.is_object() && v.has("error")) return ": " + error_text(v);
  const std::string t = trim(body);
  return t.empty() ? std::string() : ": " + shorten(t, 160);
}

}  // namespace

std::string default_instructions(bool with_reason) {
  std::string s =
      "You advise Tifa, who has a mind of her own: you suggest, and she decides. From what she knows and what is "
      "around her, suggest one thing she could do next, something she can do here and now. When choices are given, "
      "choose one of them. Answer in JSON: the action, as a short instruction to her (\"step back from the stove\")";
  s += with_reason ? "; your confidence that it is a good idea, as a whole number percent from 0 to 100; and the reason, "
                     "in one short sentence."
                   : ", and your confidence that it is a good idea, as a whole number percent from 0 to 100.";
  return s;
}

std::string request_body(const Context& c, const std::vector<std::string>& already, const Options& o) {
  Value system = Value::object();
  system.set("role", "system").set("content", system_text(c, o));
  Value user = Value::object();
  if (c.picture.empty()) {
    user.set("role", "user").set("content", user_text(c, already));
  } else {
    // Her picture first, then her words (the OpenAI form llama-server takes
    // with a vision model: an image as a data URL).
    Value url = Value::object();
    url.set("url", "data:image/png;base64," + c.picture);
    Value image = Value::object();
    image.set("type", "image_url").set("image_url", url);
    Value words = Value::object();
    words.set("type", "text").set("text", user_text(c, already));
    Value parts = Value::array();
    parts.push(image).push(words);
    user.set("role", "user").set("content", parts);
  }
  Value messages = Value::array();
  messages.push(system).push(user);
  // A card: her own form for the answer (a schema that is not JSON asks for
  // any JSON object: work() gives such a situation up before it gets here).
  Value card;
  std::string bad;
  const bool is_card = !c.schema.empty();
  if (is_card && (!Value::parse(c.schema, card, bad) || !card.is_object())) card = Value::object().set("type", "object");
  Value wrapper = Value::object();
  wrapper.set("name", is_card ? "card" : "suggestion").set("strict", true).set("schema", is_card ? card : answer_schema(c, already, o));
  Value format = Value::object();
  format.set("type", "json_schema").set("json_schema", wrapper);
  Value template_args = Value::object();
  template_args.set("enable_thinking", false);  // Qwen3: answer at once (the server's --reasoning off does the same)
  Value b = Value::object();
  b.set("messages", messages)
      .set("temperature", 0)
      .set("max_tokens", is_card ? o.card_tokens : o.max_tokens)
      .set("cache_prompt", true)
      .set("stream", false)
      .set("response_format", format)
      .set("chat_template_kwargs", template_args);
  if (!o.model.empty()) b.set("model", o.model);
  return b.dump();
}

namespace {
bool parse_reply(const std::string& body, Suggestion& s, std::string& err, bool card);
}
bool parse_answer(const std::string& body, Suggestion& s, std::string& err) { return parse_reply(body, s, err, false); }
bool parse_card(const std::string& body, Suggestion& s, std::string& err) { return parse_reply(body, s, err, true); }

namespace {
bool parse_reply(const std::string& body, Suggestion& s, std::string& err, bool card) {
  Value v;
  std::string why;
  if (!Value::parse(body, v, why) || !v.is_object()) {
    err = "the server's answer is not JSON (" + (why.empty() ? std::string("not an object") : why) + "): " + shorten(trim(body), 120);
    return false;
  }
  if (v.has("error")) {
    err = "the server said: " + error_text(v);
    return false;
  }
  const Value& choices = v["choices"];
  if (!choices.is_array() || choices.size() == 0) {
    err = "the server's answer has no choices in it";
    return false;
  }
  const Value& choice = choices.items().front();
  const Value& message = choice["message"];
  const std::string finish = choice["finish_reason"].as_string();
  const std::string content = without_fences(trim(without_thinking(message["content"].as_string())));
  if (content.empty()) {
    err = !trim(message["reasoning_content"].as_string()).empty()
              ? "the model only thought and never answered: run llama-server with --reasoning off"
              : "the model's answer is empty";
    return false;
  }
  Value a;
  if (!Value::parse(content, a, why) || !a.is_object()) {
    err = finish == "length" ? "the answer was cut off at max_tokens: raise max_tokens"
                             : "the model's answer is not the JSON asked for: " + shorten(content, 120);
    return false;
  }
  if (card) {
    s.answer = a.dump();  // her own form: what it holds is hers to read
  } else {
    s.action = trim(text_of(a["action"]));
    if (s.action.empty()) {
      err = "the model's answer has no action: " + shorten(content, 120);
      return false;
    }
    s.confidence = percent_of(a["confidence"]);
    s.reason = trim(text_of(a["reason"]));
  }
  const Value& t = v["timings"];
  const Value& u = v["usage"];
  if (t.has("prompt_n")) {
    s.read = static_cast<int>(t["prompt_n"].as_number());
    s.cached = static_cast<int>(t["cache_n"].as_number());
    s.tokens = static_cast<int>(t["predicted_n"].as_number());
  } else {
    s.cached = static_cast<int>(u["prompt_tokens_details"]["cached_tokens"].as_number());
    s.read = static_cast<int>(u["prompt_tokens"].as_number()) - s.cached;
    s.tokens = static_cast<int>(u["completion_tokens"].as_number());
  }
  return true;
}
}  // namespace

Advisor::Advisor(const Options& o) : opt_(o) {
#ifdef _WIN32
  WSADATA wsa;
  winsock_ = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#endif
  thread_ = std::thread([this] { run(); });
}

Advisor::~Advisor() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    quit_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
#ifdef _WIN32
  if (winsock_) WSACleanup();
#endif
}

std::uint64_t Advisor::ask(const Context& asked) {
  const Context c = tidied(asked);
  std::uint64_t id = 0;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (newest_ != 0 && !stopped_ && c.same_as(context_)) return newest_;
    id = next_++;
    newest_ = id;
    context_ = c;
    fresh_ = true;
    stopped_ = false;
    queue_.clear();  // what is queued answers a situation that has passed
    status_.context = id;
    status_.busy = true;
    status_.given = 0;
    status_.wanted = wanted_for(c, opt_);
    status_.error.clear();
  }
  wake_.notify_all();
  return id;
}

void Advisor::stop() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    stopped_ = true;
    fresh_ = false;
    status_.busy = false;
  }
  wake_.notify_all();
}

std::vector<Suggestion> Advisor::take() {
  std::lock_guard<std::mutex> lk(mu_);
  std::vector<Suggestion> out(queue_.begin(), queue_.end());
  queue_.clear();
  return out;
}

Status Advisor::status() const {
  std::lock_guard<std::mutex> lk(mu_);
  return status_;
}

std::string Advisor::take_log() {
  std::lock_guard<std::mutex> lk(mu_);
  std::string out;
  out.swap(log_);
  return out;
}

bool Advisor::dropped(std::uint64_t id) const {
  std::lock_guard<std::mutex> lk(mu_);
  return quit_ || stopped_ || newest_ != id;
}

bool Advisor::wait_to_retry(std::uint64_t id) {
  std::unique_lock<std::mutex> lk(mu_);
  auto gone = [&] { return quit_ || stopped_ || newest_ != id; };
  wake_.wait_for(lk, std::chrono::milliseconds(opt_.retry_ms), gone);
  return !gone();
}

void Advisor::note(const std::string& line) {
  std::lock_guard<std::mutex> lk(mu_);
  if (log_.size() > kMostLog) {
    const size_t cut = log_.find('\n', log_.size() - kMostLog / 2);
    log_.erase(0, cut == std::string::npos ? log_.size() : cut + 1);
  }
  log_ += "tifa_advisor: " + line + "\n";
}

void Advisor::failed(const std::string& why) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    status_.failed++;
    status_.error = why;
  }
  note(why);
}

void Advisor::run() {
  std::unique_lock<std::mutex> lk(mu_);
  for (;;) {
    wake_.wait(lk, [this] { return quit_ || fresh_; });
    if (quit_) return;
    fresh_ = false;
    const std::uint64_t id = newest_;
    const Context c = context_;
    lk.unlock();
    work(id, c);
    lk.lock();
  }
}

void Advisor::work(std::uint64_t id, const Context& c) {
  const int wanted = wanted_for(c, opt_);
  const std::string where = opt_.host + ":" + std::to_string(opt_.port);
  const std::string which = "context " + std::to_string(id);
  const bool card = !c.schema.empty();
  if (card) {
    Value form;
    std::string bad;
    if (!Value::parse(c.schema, form, bad) || !form.is_object()) {
      failed(which + ": the card's schema is not a JSON object (" + (bad.empty() ? std::string("not an object") : bad) + "); given up");
      std::lock_guard<std::mutex> lk(mu_);
      if (newest_ == id) status_.busy = false;
      return;
    }
  }
  note(which + ": asking " + where + (card ? std::string(" for a card") : " for " + std::to_string(wanted) + " suggestion" + (wanted == 1 ? "" : "s")) +
       (c.picture.empty() ? std::string() : ", her picture with it (" + std::to_string(c.picture.size() * 3 / 4) + " bytes)"));
  const std::function<bool()> gone = [this, id] { return dropped(id); };
  std::vector<std::string> already;
  while (static_cast<int>(already.size()) < wanted) {
    if (gone()) break;
    const std::string request = http_request(opt_, request_body(c, already, opt_));
    Reply r;
    const std::int64_t t0 = net::now_ms();
    const Outcome out = exchange(opt_, request, gone, r);
    const double seconds = static_cast<double>(net::now_ms() - t0) / 1000.0;
    if (out == Outcome::Dropped) break;
    {
      std::lock_guard<std::mutex> lk(mu_);
      status_.requests++;
      status_.reachable = r.connected;
    }
    if (out == Outcome::Failed) {
      failed(which + ": " + r.error + "; trying again in " + seconds_text(opt_.retry_ms));
      if (!wait_to_retry(id)) break;
      continue;
    }
    if (r.status != 200) {
      const std::string said = "the server said " + std::to_string(r.status) + answer_said(r.body);
      if (passing(r.status)) {
        failed(which + ": " + said + "; trying again in " + seconds_text(opt_.retry_ms));
        if (!wait_to_retry(id)) break;
        continue;
      }
      failed(which + ": " + said + (r.status == 401 ? " (the key is wrong or missing)" : "") + "; given up");
      break;
    }
    Suggestion s;
    std::string err;
    if (!(card ? parse_card(r.body, s, err) : parse_answer(r.body, s, err))) {
      failed(which + ": " + err + "; given up");
      break;
    }
    if (card) {
      s.context = id;
      s.index = 1;
      s.seconds = seconds;
      {
        std::lock_guard<std::mutex> lk(mu_);
        if (quit_ || stopped_ || newest_ != id) break;  // the answer came as the situation passed
        queue_.push_back(s);
        status_.given = 1;
        status_.error.clear();
      }
      char took[160];
      std::snprintf(took, sizeof took, " (read %d tokens and %d from the cache, wrote %d, in %.1f s)", s.read, s.cached, s.tokens, s.seconds);
      note(which + ", her card: " + shorten(s.answer, 400) + took);
      break;
    }
    if (!c.choices.empty()) {
      bool listed = false;
      for (const auto& x : remaining(c.choices, already)) listed = listed || x == s.action;
      if (!listed) {
        failed(which + ": \"" + shorten(s.action, 80) + "\" is not one of the choices left (does the server take response_format?); given up");
        break;
      }
    }
    bool repeated = false;
    for (const auto& a : already) repeated = repeated || plain(a) == plain(s.action);
    if (repeated) {
      note(which + ": the model suggested \"" + shorten(s.action, 80) + "\" again: it has no more to give");
      break;
    }
    s.context = id;
    s.index = static_cast<int>(already.size()) + 1;
    s.seconds = seconds;
    {
      std::lock_guard<std::mutex> lk(mu_);
      if (quit_ || stopped_ || newest_ != id) break;  // the answer came as the situation passed
      queue_.push_back(s);
      status_.given = s.index;
      status_.error.clear();
    }
    char timing[160];
    std::snprintf(timing, sizeof timing, " (read %d tokens and %d from the cache, wrote %d, in %.1f s)", s.read, s.cached, s.tokens, s.seconds);
    note(which + ", " + std::to_string(s.index) + " of " + std::to_string(wanted) + ": \"" + s.action + "\" " +
         std::to_string(s.confidence) + "%" + (s.reason.empty() ? std::string() : ", " + s.reason) + timing);
    already.push_back(s.action);
  }
  std::lock_guard<std::mutex> lk(mu_);
  if (newest_ == id) status_.busy = false;
}

}  // namespace advisor
}  // namespace tifa
