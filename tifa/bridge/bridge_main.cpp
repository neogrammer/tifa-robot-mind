// tifa_bridge: Tifa's mind as a server. A world (Unity, another simulator, or
// a robot body) connects over TCP and exchanges one JSON line per tick:
//
//   world -> Tifa:  {"t":12,"place":0,"x":2.0,"y":5.0,"sightings":[...],"heard":[...],"body":{...}}
//   Tifa  -> world: {"act":"approach","target":3,"tx":6.0,"ty":5.0,"stop_at":0.5,"text":"",
//                    "journal":["t=  12  chose approach #3 (score +0.11): go and see what it is"]}
//
// "journal" carries the lines Tifa wrote to its journal since the last reply:
// what it noticed, chose and learned, and why. The bridge prints them too.
//
// Control lines (world -> Tifa) start with a "cmd" field:
//   {"cmd":"sleep"}        consolidate memory (call while docked)
//   {"cmd":"say"}          returns {"say": "..."}  Tifa's honest readout
//   {"cmd":"journal","n":20}  returns the last n journal lines
//   {"cmd":"worldview"}    returns {"worldview": "..."}  her belief, values and lifestyle, in her words
//
// The same things can be typed into the bridge's own window, as plain words:
//   say        how Tifa feels, in its own words
//   journal    the last 20 journal lines
//   memory     what it remembers: things, experiences, fears, and in which world
//   sources    where her knowledge comes from: the sites she has read, and
//              whose word she takes (iteration 8)
//   state      the numbers behind the feelings (drives, fears, tired, pain),
//              the eight feelings, the mood, the causes of the last choice,
//              her gaze (where she looks, what she has in mind: iteration 10),
//              her temperament now and as she was born, and her values
//   worldview  what she believes, what matters to her, how she lives, and
//              the cues she has learned for her focuses (iteration 9)
//   save       write the memory file now
//   sleep      consolidate memory now (and fit the slow learner)
//   help       this list
//
//   tifa_bridge [--port 7777] [--seed 1] [--type INTP | --type I70 N60 T80 P55] [--threat 0.5]
//               [--mood-ticks 4500] [--memory tifa-memory.json] [--web pages.json] [--no-drift]
//               [--worldview FILE] [--belief NAME] [--lifestyle NAME] [--no-worldview]
//               [--ears 127.0.0.1:7779] [--voice 127.0.0.1:7780] [--name-only]
//
// --name-only (iteration 14): a request or an order is for her only with her
// name said ("Tifa, come here"), or from someone who said it to her a moment
// ago; a stop and a call for help always count. The body tells her which
// room she is in with "place"; a body that cannot sends "place": -1 and she
// works it out from the stay-put things she sees.
//
// Her ears and her voice (iteration 12) are programs of their own,
// tifa_ears and tifa_voice. --ears links the bridge to the ears: every tick
// it asks them what they heard and puts the words into the observation with
// how sure the ears are, placed at the nearest person in view (a body that
// knows who spoke, as Unity does, places them itself: then leave --ears
// off). --voice links it to the voice: whatever she says is sent there to
// be said aloud, louder when called out. Either program not running costs
// nothing: the bridge tries again every few seconds.
//
// --type sets her MBTI letters by hand, taken as given; threat stays as rolled
// unless --threat is given. Both shape a newborn Tifa; a Tifa woken from
// --memory keeps the temperament she has grown into. --mood-ticks is how long
// a mood holds, in ticks (4,500 is 15 minutes at Unity's 5 ticks a second),
// for either. --no-drift holds her temperament still for the session.
//
// --web FILE is the pretend internet (iteration 8): the bridge tells her the
// web is there, and when she looks something up it hands her the pages in
// FILE about a thing like the one she looked at, on the next tick. Some may
// be wrong; finding out is her business. bridge/web-sample.json is one.
//
// Her worldview (iteration 9): belief, values, lifestyle and focuses, from
// --worldview FILE, else worldview.json in the folder the bridge runs in,
// else the built-in copy. A newborn's belief is given (--belief, or the
// file) or rolled; she chooses her lifestyle (--lifestyle sets one by hand).
// A Tifa woken from --memory keeps her belief and her lifestyle and takes up
// what the file now says they mean. --no-worldview: none, as in iteration 8.
//
// With --memory, Tifa wakes from that file if it exists and saves to it when
// it sleeps, hibernates, is stopped, every 300 ticks, and when the world
// disconnects. One Tifa, one life, across sessions.
//
// Tifa on the Quest (phase 1): everything between a line read and a line
// answered is in bridge_core.cpp, shared with the native library the Unity
// app loads on the headset (c_api.cpp). This file is the socket, the window
// and the typed commands.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#ifdef _WIN32
// Before any Windows header: no min and max macros (they break std::min and
// std::max), and none of the rarely used parts of windows.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define INVALID_SOCKET (-1)
#define CLOSESOCK close
#endif

#include "bridge_core.h"
#include "net.h"

// Words typed into the bridge window, read on a helper thread and handled
// between ticks on the main thread (the mind is only ever touched there).
static std::mutex g_typed_mutex;
static std::queue<std::string> g_typed;

static void read_typed_lines() {
  std::string line;
  while (std::getline(std::cin, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty()) continue;
    std::lock_guard<std::mutex> lock(g_typed_mutex);
    g_typed.push(line);
  }
}

static bool send_line(sock_t s, const std::string& line) {
  std::string out = line + "\n";
  size_t sent = 0;
  while (sent < out.size()) {
    const int n = static_cast<int>(send(s, out.data() + sent, static_cast<int>(out.size() - sent), 0));
    if (n <= 0) return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

static void print_log(tifa::bridge::BridgeCore& core) {
  const std::string out = core.take_log();
  if (!out.empty()) std::fputs(out.c_str(), stdout);
  std::fflush(stdout);
}

int main(int argc, char** argv) {
  int port = 7777;
  tifa::bridge::BridgeOptions opts;
  std::string err;
  if (!tifa::bridge::parse_args(argc, argv, opts, port, err)) {
    std::fprintf(stderr, "%s\n", err.c_str());
    return 2;
  }
  {
    // Winsock on Windows; elsewhere SIGPIPE set aside, so a program she talks
    // to going away (the voice, the ears, Unity) fails a send and no more.
    std::string nerr;
    if (!tifa::net::net_start(nerr)) {
      std::fprintf(stderr, "%s\n", nerr.c_str());
      return 1;
    }
  }
  sock_t server = socket(AF_INET, SOCK_STREAM, 0);
  if (server == INVALID_SOCKET) {
    std::fprintf(stderr, "socket failed\n");
    return 1;
  }
  int one = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(static_cast<unsigned short>(port));
  if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(server, 1) != 0) {
    std::fprintf(stderr, "bind/listen failed on port %d\n", port);
    return 1;
  }

  tifa::bridge::BridgeCore core;
  core.set_echo_journal(true);  // narration prints here as she thinks
  if (!core.start(opts, err)) {
    print_log(core);
    std::fprintf(stderr, "%s\n", err.c_str());
    return 2;
  }
  print_log(core);
  std::printf("Tifa is listening on 127.0.0.1:%d  (%s)\n", port, core.mind().personality().describe().c_str());
  std::printf("Narration prints here as Tifa thinks. Type  say, journal, memory, sources, worldview, state, save, sleep  or  help  and press Enter.\n");
  std::fflush(stdout);
  std::thread(read_typed_lines).detach();

  auto handle_typed = [&]() {
    std::queue<std::string> q;
    {
      std::lock_guard<std::mutex> lock(g_typed_mutex);
      std::swap(q, g_typed);
    }
    while (!q.empty()) {
      const std::string cmd = q.front();
      q.pop();
      std::printf("\n> %s\n", cmd.c_str());  // label the answer with what was asked
      std::fputs(core.console(cmd).c_str(), stdout);
      print_log(core);  // a save's note
      std::printf("\n");
      std::fflush(stdout);
    }
  };

  while (true) {
    sock_t client = accept(server, nullptr, nullptr);
    if (client == INVALID_SOCKET) break;
    std::printf("world connected\n");
    std::fflush(stdout);
    core.world_connected();
    std::string buffer;
    char chunk[4096];
    bool open = true;
    while (open) {
      const int n = static_cast<int>(recv(client, chunk, sizeof chunk, 0));
      if (n <= 0) break;
      buffer.append(chunk, static_cast<size_t>(n));
      size_t nl;
      while ((nl = buffer.find('\n')) != std::string::npos) {
        std::string line = buffer.substr(0, nl);
        buffer.erase(0, nl + 1);
        if (line.empty() || line == "\r") continue;
        handle_typed();
        const std::string reply = core.exchange(line);
        print_log(core);
        open = send_line(client, reply);
      }
    }
    CLOSESOCK(client);
    std::printf("world disconnected\n");
    core.world_disconnected();
    print_log(core);
  }
  CLOSESOCK(server);
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
}
