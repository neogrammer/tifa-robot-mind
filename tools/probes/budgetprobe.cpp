// Quest 29 quick probe: tower lives that start at BATTERY percent. Counts floors gone away from her dock's floor, the
// budget's lines, and lives that end hibernated off her dock.
#include "scenarios.h"
#include "tifa/mind.h"
#include <cstdio>
#include <cstdlib>
#include <string>
int main(int argc, char** argv) {
  const int s0 = std::atoi(argv[1]), s1 = std::atoi(argv[2]), ticks = std::atoi(argv[3]);
  const float bat = std::atof(argv[4]);
  int dead = 0, declined = 0, away = 0;
  for (int seed = s0; seed <= s1; ++seed) {
    sim::Config cfg; cfg.sight = true; cfg.fov = 90.f; cfg.places_from_sight = true;
    sim::World w = sim::tower(seed, cfg);
    w.set_battery(bat);
    tifa::Personality p; p.ei = 0.3f; p.sn = 0.5f; p.tf = 0.5f; p.jp = 0.5f; p.threat = 0.5f;
    tifa::Mind m(seed, p, tifa::Virtues::standard());
    bool hib = false, docked_after = false;
    int far = 0;
    for (int t = 0; t < ticks; ++t) {
      const size_t b = m.journal().lines.size();
      const tifa::Intent it = m.tick(w.observe());
      for (size_t k = b; k < m.journal().lines.size(); ++k)
        if (m.journal().lines[k].find("not enough charge to go") != std::string::npos) declined++;
      w.apply(it);
      if (w.floor() != 0) far = std::max(far, std::abs(w.floor()));
      if (w.hibernating() && !w.docked()) hib = true;
    }
    dead += hib;
    away += far > 0;
    std::printf("seed %2d: furthest floor from the dock's %d, hibernated off her dock %d\n", seed, far, hib);
  }
  std::printf("all: lives that left the dock's floor %d, budget lines %d, hibernated off her dock %d\n", away, declined, dead);
}
