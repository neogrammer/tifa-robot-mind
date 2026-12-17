// Quest 29 quick check: tower lives, counts of the new lines.
#include "scenarios.h"
#include "tifa/mind.h"
#include <cstdio>
#include <cstdlib>
#include <string>
int main(int argc, char** argv) {
  const int s0 = std::atoi(argv[1]), s1 = std::atoi(argv[2]), ticks = std::atoi(argv[3]);
  const bool dump = argc > 4;
  long noc = 0, ask = 0, think = 0, mapping = 0, harms = 0;
  for (int seed = s0; seed <= s1; ++seed) {
    sim::Config cfg; cfg.sight = true; cfg.fov = 90.f; cfg.places_from_sight = true;
    sim::World w = sim::tower(seed, cfg);
    tifa::Personality p; p.ei = 0.3f; p.sn = 0.5f; p.tf = 0.5f; p.jp = 0.5f; p.threat = 0.5f;
    tifa::Mind m(seed, p, tifa::Virtues::standard());
    for (int t = 0; t < ticks; ++t) {
      const size_t b = m.journal().lines.size();
      const tifa::Intent it = m.tick(w.observe());
      for (size_t k = b; k < m.journal().lines.size(); ++k) {
        const std::string& l = m.journal().lines[k];
        bool hit = false;
        if (l.find("getting no closer to") != std::string::npos) { noc++; hit = true; }
        if (l.find("for a way to") != std::string::npos) { ask++; hit = true; }
        if (l.find("thinking back on") != std::string::npos) { think++; hit = true; }
        if (l.find("it was not so") != std::string::npos) { mapping++; hit = true; }
        if (dump && hit && seed == s0) std::printf("  %s\n", l.c_str());
      }
      w.apply(it);
    }
    harms += w.harms(); 
  }
  std::printf("lives %d-%d x %d: no closer %ld, asked a way %ld, thought back %ld, mapping %ld, harms %ld\n", s0, s1, ticks, noc, ask, think, mapping, harms);
}
