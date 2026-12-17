// tifa_eyes (iteration 10): the server loop (the sockets are net/ since iteration 12).
#include "server.h"

#include <cstdio>
#include <cstring>

#include "wire.h"

namespace tifa {
namespace eyes {

std::int64_t serve(sock_t s, Eyes& eyes, const ServeOptions& opt) {
  Conn conn(s);
  std::int64_t frames = 0;
  std::string line;
  auto save_faces = [&]() {
    if (opt.gallery.empty()) return std::string();
    std::string err;
    if (!eyes.faces().save(opt.gallery, err)) return "could not save the faces: " + err;
    return std::string();
  };
  while (conn.read_line(line)) {
    if (line.empty()) continue;
    wire::Header h;
    std::string err;
    if (!wire::parse_header(line, h, err)) {
      // Nothing after a bad header can be trusted to line up: say why and hang up.
      json::Value e = json::Value::object();
      e.set("error", err);
      conn.send_all(e.dump() + "\n");
      if (!opt.quiet) std::fprintf(stderr, "tifa_eyes: %s\n", err.c_str());
      break;
    }
    if (!h.cmd.empty()) {
      json::Value v = json::Value::object();
      if (h.cmd == "ping") {
        v.set("ok", true).set("faces", eyes.faces().ready()).set("known", static_cast<int>(eyes.faces().gallery().size()));
      } else if (h.cmd == "save") {
        const std::string e = save_faces();
        v.set("ok", e.empty());
        if (!e.empty()) v.set("error", e);
      } else if (h.cmd == "faces") {
        json::Value names = json::Value::array();
        for (const auto& e : eyes.faces().gallery()) names.push(e.name);
        v.set("faces", names);
      } else {
        v.set("error", "unknown command: " + h.cmd);
      }
      if (!conn.send_all(v.dump() + "\n")) break;
      continue;
    }
    std::string color, depth, heat;
    if (!conn.read_exact(h.cbytes, color) || !conn.read_exact(h.dbytes, depth) || !conn.read_exact(h.hbytes, heat)) break;
    Frame f;
    if (!wire::decode(h, color, depth, heat, f, err)) {
      json::Value e = json::Value::object();
      e.set("error", err);
      conn.send_all(e.dump() + "\n");
      break;
    }
    const Snapshot snap = eyes.see(f);
    frames++;
    if (!conn.send_all(wire::reply(snap) + "\n")) break;
    if (!opt.quiet && (frames == 1 || frames % 50 == 0))
      std::printf("tifa_eyes: frame %lld: %zu things, %s, %.1f ms\n", static_cast<long long>(f.frame), snap.sightings.size(),
                  snap.focus >= 0 ? "one in focus" : "none in focus", snap.ms);
  }
  const std::string e = save_faces();
  if (!e.empty() && !opt.quiet) std::fprintf(stderr, "tifa_eyes: %s\n", e.c_str());
  return frames;
}

}  // namespace eyes
}  // namespace tifa
