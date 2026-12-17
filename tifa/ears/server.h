// tifa_ears (iteration 12): the ears as a TCP server, one body at a time,
// JSON lines in and out (the lines are described at the top of ears_main.cpp).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "hearing.h"
#include "net.h"

namespace tifa {
namespace ears {

// What the ears say of themselves in a "status" reply.
struct Status {
  std::string source;  // "the microphone", "the file x.wav", "none"
  std::string model;   // the Vosk model folder, or ""
  bool sound_over = false;
};

// The reply to {"cmd":"heard"}: these phrases and noises, and how many
// seconds of sound the ears have heard (Tifa on the Quest 5: the ears'
// library hands out what it keeps of take_heard() and take_noises() with it).
std::string heard_reply(const std::vector<Phrase>& phrases, const std::vector<Noise>& noises, double fed);

// The reply to one request line (a JSON object with "cmd"), as a JSON line
// without the newline. A bad line gets {"error": ...}.
std::string answer(Ears& ears, const std::string& line, const std::function<Status()>& status);

// Serve one body until it hangs up. Returns how many lines were answered.
std::int64_t serve(net::sock_t s, Ears& ears, const std::function<Status()>& status);

}  // namespace ears
}  // namespace tifa
