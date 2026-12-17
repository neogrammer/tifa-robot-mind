// tifa_voice (iteration 12): the queue of lines, and the requests.
#include "speaker.h"

#include "tifa/json_min.h"

namespace tifa {
namespace voice {

Speaker::Speaker(std::function<void(const Line&)> say) : say_(std::move(say)), thread_([this]() { run(); }) {}

Speaker::~Speaker() {
  {
    // Under the lock, so the thread cannot check running_ and then miss the
    // wake-up between the two.
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
  }
  cv_.notify_all();
  thread_.join();
}

void Speaker::add(const Line& l) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(l);
  }
  cv_.notify_one();
}

int Speaker::drop_waiting() {
  std::lock_guard<std::mutex> lock(mutex_);
  const int n = static_cast<int>(queue_.size());
  queue_.clear();
  return n;
}

int Speaker::waiting() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return static_cast<int>(queue_.size());
}

std::string Speaker::last() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return last_;
}

void Speaker::drain() {
  std::unique_lock<std::mutex> lock(mutex_);
  done_.wait(lock, [&]() { return queue_.empty() && !busy_; });
}

void Speaker::run() {
  for (;;) {
    Line l;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [&]() { return !queue_.empty() || !running_; });
      if (!running_) return;
      l = queue_.front();
      queue_.pop_front();
      busy_ = true;
    }
    say_(l);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      last_ = l.text;
      busy_ = false;
      said_++;
    }
    done_.notify_all();
  }
}

std::string answer(Speaker& speaker, const std::string& line, bool piper_present, const std::string& voice_model) {
  json::Value v;
  std::string perr;
  if (!json::Value::parse(line, v, perr) || !v.is_object()) return "{\"error\":\"bad json: " + perr + "\"}";
  if (v.has("say")) {
    const std::string text = v["say"].as_string();
    if (!text.empty()) speaker.add(Line{text, v["loud"].as_bool()});
    return "";
  }
  const std::string cmd = v["cmd"].as_string();
  json::Value reply = json::Value::object();
  if (cmd == "status") {
    reply.set("ok", true).set("waiting", speaker.waiting()).set("said", speaker.said()).set("last", speaker.last()).set("piper", piper_present).set("voice", voice_model);
  } else if (cmd == "stop") {
    reply.set("ok", true).set("dropped", speaker.drop_waiting());
  } else if (cmd == "ping") {
    reply.set("ok", true);
  } else {
    reply.set("error", "unknown command: " + cmd);
  }
  return reply.dump();
}

std::int64_t serve(net::sock_t s, Speaker& speaker, bool piper_present, const std::string& voice_model) {
  net::Conn conn(s);
  std::string line;
  std::int64_t lines = 0;
  while (conn.read_line(line)) {
    if (line.empty()) continue;
    lines++;
    const std::string reply = answer(speaker, line, piper_present, voice_model);
    if (!reply.empty() && !conn.send_all(reply + "\n")) break;
  }
  return lines;
}

}  // namespace voice
}  // namespace tifa
