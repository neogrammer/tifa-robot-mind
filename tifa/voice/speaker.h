// tifa_voice (iteration 12): the queue of lines to say, said one after
// another on a thread of its own, and the TCP server that takes them (the
// lines are described at the top of voice_main.cpp).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "net.h"

namespace tifa {
namespace voice {

struct Line {
  std::string text;
  bool loud = false;
};

// Lines in, said in order by `say` (the voice, or anything else: the tests
// record them), each after the one before has been said in full.
class Speaker {
 public:
  explicit Speaker(std::function<void(const Line&)> say);
  ~Speaker();
  void add(const Line& l);
  int drop_waiting();  // what has not been said yet is dropped; how many
  int waiting() const;
  int said() const { return said_.load(); }
  std::string last() const;
  // Wait until everything queued so far has been said (for the tests).
  void drain();

 private:
  void run();
  std::function<void(const Line&)> say_;
  mutable std::mutex mutex_;
  std::condition_variable cv_, done_;
  std::deque<Line> queue_;
  std::atomic<int> said_{0};
  std::atomic<bool> running_{true};
  bool busy_ = false;
  std::string last_;
  std::thread thread_;
};

// The reply to one request line, as a JSON line without the newline; "" for
// a line to say (nothing comes back for those, so the sender never waits).
std::string answer(Speaker& speaker, const std::string& line, bool piper_present, const std::string& voice_model);

// Serve one connection until it hangs up. Returns how many lines came in.
std::int64_t serve(net::sock_t s, Speaker& speaker, bool piper_present, const std::string& voice_model);

}  // namespace voice
}  // namespace tifa
