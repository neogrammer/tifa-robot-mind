// Quest 29 probe: someone in her sight says "tifa" at tick T, then "come here" GAP ticks later. Counts, over lives:
// walks of her own begun in between, her own questions to anyone in between, and lives where she came to them
// (within 2 m) within 80 ticks of "come here".
#include "scenarios.h"
#include "tifa/mind.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
int main(int argc, char** argv) {
  const int s0 = std::atoi(argv[1]), s1 = std::atoi(argv[2]), T = std::atoi(argv[3]), gap = std::atoi(argv[4]);
  int own_walks = 0, own_qs = 0, came = 0, lives = 0;
  for (int seed = s0; seed <= s1; ++seed) {
    sim::Config cfg; cfg.sight = true; cfg.fov = 90.f; cfg.places_from_sight = true;
    sim::World w = sim::building_floor(seed, cfg);
    tifa::Personality p; p.ei = 0.3f; p.sn = 0.5f; p.tf = 0.5f; p.jp = 0.5f; p.threat = 0.5f;
    tifa::Mind m(seed, p, tifa::Virtues::standard());
    std::string who;
    tifa::Intent prev;
    bool arrived = false, started = false;
    for (int t = 0; t < T + gap + 100; ++t) {
      if (t == T) {  // the nearest person on her floor comes up to her and speaks
        float best = 1e9f; int bi = -1;
        for (int i = 0; i < w.count(); ++i) {
          const auto& o = w.object(i);
          if (!o.person || o.floor != w.floor() || o.state != "normal") continue;
          const float d = std::hypot(o.x - w.x(), o.y - w.y());
          if (d < best) { best = d; bi = i; }
        }
        if (bi < 0) break;
        who = w.object(bi).name;
        w.object(bi).x = w.x() + 2.5f; w.object(bi).y = w.y();
        w.object(bi).walking = false;
        w.say(who, "tifa");
        started = true;
      }
      if (t == T + gap) w.say(who, "come here");
      if (t > T && !who.empty()) {  // they stand where they are
        for (int i = 0; i < w.count(); ++i) if (w.object(i).name == who) { w.object(i).walking = false; }
      }
      const size_t b = m.journal().lines.size();
      const tifa::Intent it = m.tick(w.observe());
      if (t > T + 1 && t < T + gap) {
        for (size_t k = b; k < m.journal().lines.size(); ++k) {
          const std::string& l = m.journal().lines[k];
          if (l.find("chose: go") != std::string::npos || l.find("chose: touch") != std::string::npos) { own_walks++; if (getenv("SHOW")) std::printf("  %s\n", l.c_str()); }
          if (l.find("is the") != std::string::npos && l.find("safe to touch") != std::string::npos) own_qs++;
        }
      }
      w.apply(it);
      if (t > T + gap && t <= T + gap + 80 && !who.empty())
        for (int i = 0; i < w.count(); ++i)
          if (w.object(i).name == who && std::hypot(w.object(i).x - w.x(), w.object(i).y - w.y()) < 2.f) arrived = true;
      prev = it;
    }
    if (started) { lives++; came += arrived; }
  }
  std::printf("lives %d: walks of her own begun before they said what they wanted %d, her own questions %d, came when called %d\n", lives, own_walks, own_qs, came);
}
