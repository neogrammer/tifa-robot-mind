// Quest 29 probe (14 December 2026): a body that walks her about but never closer. From tick FROM, any walk she makes
// to a thing whose name holds WORD (default "box") takes her to and fro along a line 3 m either side of where the walk
// began: she moves (not the old "getting nowhere" box of 2 m) and gets no closer. Everything else as always.
// One line a life: walks to such things begun, ticks spent on them, the first and the last such walk's length in ticks
// (does she give up sooner on the later ones: her trouble memory), and lines of no progress.
//   paceprobe <first seed> <last seed> [ticks] [from] [word] [--dump]
#include "scenarios.h"
#include "tifa/mind.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
int main(int argc, char** argv) {
  const int s0 = std::atoi(argv[1]), s1 = std::atoi(argv[2]);
  const int ticks = argc > 3 ? std::atoi(argv[3]) : 6000, from = argc > 4 ? std::atoi(argv[4]) : 300;
  const std::string word = argc > 5 ? argv[5] : "box";
  const bool dump = argc > 6 && !std::strcmp(argv[6], "--dump");
  long all_walks = 0, all_ticks = 0, all_noc = 0, firsts = 0, lasts = 0, lives_two = 0;
  for (int seed = s0; seed <= s1; ++seed) {
    sim::Config cfg; cfg.sight = true; cfg.fov = 90.f; cfg.places_from_sight = true;
    sim::World w = sim::tower(seed, cfg);
    tifa::Personality p; p.ei = 0.3f; p.sn = 0.5f; p.tf = 0.5f; p.jp = 0.5f; p.threat = 0.5f;
    tifa::Mind m(seed, p, tifa::Virtues::standard());
    int walks = 0, on = 0, noc = 0, cur = 0;
    std::vector<int> lens;
    tifa::EntityId tgt = tifa::kNoEntity;
    float ax = 0, ay = 0, ux = 0, uy = 0;
    int phase = 0;
    for (int t = 0; t < ticks; ++t) {
      const size_t b = m.journal().lines.size();
      const tifa::Intent it = m.tick(w.observe());
      for (size_t k = b; k < m.journal().lines.size(); ++k) {
        const std::string& l = m.journal().lines[k];
        if (l.find("getting no closer to") != std::string::npos || l.find("thinking back") != std::string::npos) {
          if (l.find("getting no closer") != std::string::npos) noc++;
          if (dump && seed == s0) std::printf("  %s\n", l.c_str());
        }
      }
      const bool trap = t >= from && (it.act == tifa::Act::Approach || it.act == tifa::Act::ApproachCautiously) && it.target != tifa::kNoEntity &&
                        m.memory().name_of(it.target).find(word) != std::string::npos;
      if (trap) {
        if (it.target != tgt) {
          if (cur > 0) lens.push_back(cur);
          tgt = it.target; walks++; cur = 0; phase = 0;
          ax = w.x(); ay = w.y();
          const float dx = it.tx - ax, dy = it.ty - ay, d = std::sqrt(dx * dx + dy * dy) + 1e-3f;
          ux = -dy / d; uy = dx / d;  // across the way to it
        }
        cur++; on++;
        phase++;
        const float s = 3.f * std::sin(phase * 0.35f);
        w.apply(tifa::Intent{});
        w.place_tifa(ax + ux * s, ay + uy * s);
      } else {
        if (tgt != tifa::kNoEntity && cur > 0) { lens.push_back(cur); cur = 0; }
        tgt = tifa::kNoEntity;
        w.apply(it);
      }
    }
    if (cur > 0) lens.push_back(cur);
    all_walks += walks; all_ticks += on; all_noc += noc;
    if (lens.size() >= 2) { firsts += lens.front(); lasts += lens.back(); lives_two++; }
    std::printf("seed %2d: walks to a %s %3d, ticks on them %5d, first walk %4d ticks, last %4d, no closer %d\n", seed, word.c_str(), walks, on,
                lens.empty() ? -1 : lens.front(), lens.empty() ? -1 : lens.back(), noc);
  }
  std::printf("all: walks %ld, ticks on them %ld, no closer %ld; lives with two or more: first walk %.0f ticks on average, last %.0f\n", all_walks, all_ticks, all_noc,
              lives_two ? double(firsts) / lives_two : -1.0, lives_two ? double(lasts) / lives_two : -1.0);
}
