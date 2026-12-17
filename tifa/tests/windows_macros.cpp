// The Windows macro rule, checked on every platform (iteration 10). windows.h
// defines min and max as macros, and a crowd of plain words besides: near,
// far, small, interface, IN, OUT, ERROR, DELETE and more (the list is in
// windows_macros_list.h). A bare std::min in a header, or a field named
// near, compiles everywhere except in the files that include windows.h: the
// bridge and the eyes' server. Iteration 10 shipped with a View field called
// near, and the bridge would not build on Windows.
//
// So every header of the mind, the world and the eyes is included here with
// the macros in force. On Windows the real headers come first, the way the
// bridge includes them but without NOMINMAX; on every platform the hand-made
// list then fills in the rest, so the rule is checked on Linux too. If this
// compiles, no header uses a Windows macro's name for anything of its own.
#ifdef _WIN32
#undef NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#endif

// The standard headers the headers below use, included before the macros so
// that only Tifa's own code meets them.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "windows_macros_list.h"

#include "tifa/affect.h"
#include "tifa/core.h"
#include "tifa/feelings.h"
#include "tifa/json_min.h"
#include "tifa/memory.h"
#include "tifa/mind.h"
#include "tifa/personality.h"
#include "tifa/protocol.h"
#include "tifa/reflex.h"
#include "tifa/store.h"
#include "tifa/virtues.h"
#include "tifa/web.h"
#include "tifa/words.h"
#include "tifa/worldview.h"
#include "scenarios.h"
#include "world.h"
// The ears, the voice and the sockets (iteration 12), on every platform.
#include "audio.h"
#include "calibration.h"  // iteration 15
#include "hearing.h"
#include "links.h"  // the bridge's links (iteration 12; in this test since 15)
#include "bridge_core.h"  // the bridge without its socket (Tifa on the Quest, phase 1)
#include "tifa/c_api.h"
#include "tifa/eyes_c_api.h"  // her eyes as a library (Tifa on the Quest, phase 2): plain C, no OpenCV
#include "tifa/ears_c_api.h"  // her ears as a library (Tifa on the Quest 5): plain C, no Vosk
#include "advisor.h"  // her advisor (the world model, phase 1): the language model on the Pi 5
#include "tifa/advisor_c_api.h"
#include "look.h"  // her eyes' matcher in her own head (25 November)
#include "ort_min.h"
#include "tifa/look_c_api.h"
#include "net.h"
#include "speaker.h"
#include "voice.h"
#ifdef TIFA_WITH_EYES
#include "vision.h"  // brings OpenCV's core, which undefines small, min and max in self-defence
#include "windows_macros_list.h"
#include "hints.h"
#include "server.h"
#include "synth.h"
#include "wire.h"
#endif

int main() {
  tifa::Personality p;
  p.ei = p.sn = p.tf = p.jp = 0.5f;
  tifa::Mind m(1, p, tifa::Virtues::standard());
  m.set_working_memory(4, 25);  // an inline (std::max) in mind.h, under the macros
  // The eyes' view, whose closest floor was once a field called near.
  tifa::Observation obs;
  obs.view.known = true;
  obs.view.fov = 90.f;
  obs.view.closest = 1.f;
  const bool under = !tifa::in_view(obs, obs.x + 0.8f, obs.y);  // nearer than the closest floor: under her view
  std::printf("the headers compile with the Windows macros defined\n");
  return m.working_memory_size() == 4 && under ? 0 : 1;
}
