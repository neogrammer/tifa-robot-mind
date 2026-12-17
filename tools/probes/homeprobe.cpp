// Quest 29 probe (14 December 2026): her q44 run's basement night. On the headset she went down to the basement, her
// body could not take her back up (no path), and tired at 20% she set out for her dock on the ground floor and walked
// 580 ticks without a line until she hibernated at 4% off her dock. Here, in tower lives: at tick DROP she is put at
// the basement's stairs with BATTERY percent; from then on her body takes her nowhere off the basement (a climb or a
// walk to her dock on another floor is a step and back), and it says it knows no way home (home_route -1), as the
// headset's NavMesh does. Everything else the body does as always.
//   homeprobe <first seed> <last seed> [ticks] [drop] [battery] [--free: the body is not cut off] [--stairs-work: only
//   the body's own way home is broken (a walk to her dock, the body's route), a climb she makes herself works] [--dump]
// One line a life: battery at drop; the tick tired, wound down, hibernated (-1 never); hibernated off her dock; ticks
// on a walk home with no line about it; her lines about no way home and calls for help.
#include "scenarios.h"
#include "tifa/mind.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static tifa::Personality mid(float threat) {
  tifa::Personality p;
  p.ei = 0.3f;
  p.sn = 0.5f;
  p.tf = 0.5f;
  p.jp = 0.5f;
  p.threat = threat;
  return p;
}

static bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }

int main(int argc, char** argv) {
  int s0 = 1, s1 = 8, ticks = 4000, drop = 300;
  float battery = 30.f;
  bool free_body = false, dump = false, stairs_work = false;
  int pos = 0;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--free")) free_body = true;
    else if (!std::strcmp(argv[i], "--stairs-work")) stairs_work = true;
    else if (!std::strcmp(argv[i], "--dump")) dump = true;
    else {
      switch (pos++) {
        case 0: s0 = std::atoi(argv[i]); break;
        case 1: s1 = std::atoi(argv[i]); break;
        case 2: ticks = std::atoi(argv[i]); break;
        case 3: drop = std::atoi(argv[i]); break;
        case 4: battery = static_cast<float>(std::atof(argv[i])); break;
      }
    }
  }
  int lives = 0, dead_off_dock = 0, home = 0, noticed = 0;
  long silent_all = 0, help_all = 0;
  for (int seed = s0; seed <= s1; ++seed) {
    sim::Config cfg;
    cfg.sight = true;
    cfg.fov = 90.f;
    cfg.places_from_sight = true;
    sim::World w = sim::tower(static_cast<std::uint64_t>(seed), cfg);
    tifa::Mind m(static_cast<std::uint64_t>(seed), mid(0.5f), tifa::Virtues::standard());
    int dock_floor = 0;
    for (int i = 0; i < w.count(); ++i)
      if (w.object(i).dock) dock_floor = w.object(i).floor;
    int t_tired = -1, t_wind = -1, t_hib = -1, t_notice = -1, docked_at = -1, silent = 0, run_silent = 0, help = 0;
    float b_drop = -1.f;
    for (int t = 0; t < ticks; ++t) {
      if (t == drop) {
        for (int i = 0; i < w.count(); ++i) {
          const auto& o = w.object(i);
          if (o.floor == -1 && o.stairs != 0) {
            w.set_floor(-1);
            w.place_tifa(o.x + 1.f, o.y);
            break;
          }
        }
        w.set_battery(battery);
        b_drop = w.battery();
      }
      tifa::Observation obs = w.observe();
      const bool cut = !free_body && t >= drop && w.floor() != dock_floor;
      if (cut) obs.home_route = -1.f;  // the headset's NavMesh: no path home
      const size_t before = m.journal().lines.size();
      const tifa::Intent it = m.tick(obs);
      bool line_home = false;
      for (size_t k = before; k < m.journal().lines.size(); ++k) {
        const std::string& l = m.journal().lines[k];
        if (t >= drop && (has(l, "no way home") || has(l, "cannot get home") || has(l, "cannot get to my dock") || has(l, "not getting closer"))) {
          line_home = true;
          if (t_notice < 0) t_notice = t;
        }
        if (t >= drop && (has(l, "plug me in") || has(l, "help me get") || has(l, "carry me"))) help++;
        if (t >= drop && t_tired < 0 && has(l, "tired")) t_tired = t;
        if (t >= drop && t_wind < 0 && has(l, "wind-down")) t_wind = t;
        if (dump && seed == s0 && t >= drop &&
            (has(l, "dock") || has(l, "home") || has(l, "nowhere") || has(l, "tired") || has(l, "reflex") || has(l, "help") || has(l, "chose:")))
          std::printf("  t=%d %.1f%% %s\n", t, w.battery(), l.c_str());
      }
      if (t >= drop && it.act == tifa::Act::GoToDock) {
        run_silent = line_home ? 0 : run_silent + 1;
        if (!line_home) silent++;
      }
      const float x0 = w.x(), y0 = w.y();
      const int f0 = w.floor();
      const bool climbing_now = w.on_flight();
      w.apply(it);
      if (cut && !climbing_now && ((it.climb != 0 && !stairs_work) || it.act == tifa::Act::GoToDock) && w.floor() == f0 && !w.on_flight()) w.place_tifa(x0, y0);
      if (cut && !stairs_work && w.on_flight()) {  // a step onto the flight is taken back too: the way up is not hers
        w.set_floor(f0);
        w.place_tifa(x0, y0);
      }
      if (t >= drop && t_hib < 0 && w.hibernating()) t_hib = t;
      if (t >= drop && docked_at < 0 && w.docked()) docked_at = t;
    }
    lives++;
    const bool dead = t_hib >= 0 && docked_at < 0;
    dead_off_dock += dead;
    home += docked_at >= 0;
    noticed += t_notice >= 0;
    silent_all += silent;
    help_all += help;
    std::printf("seed %2d: battery at drop %.0f, tired %5d, wind-down %5d, hibernated %5d%s, docked %5d, on a walk home without a word %4d, first word of no way home %5d, calls for help %d\n",
                seed, b_drop, t_tired, t_wind, t_hib, dead ? " (off her dock)" : "", docked_at, silent, t_notice, help);
  }
  std::printf("all %d lives: hibernated off her dock %d, docked %d, said she has no way home %d, ticks on a walk home without a word %ld, calls for help %ld\n",
              lives, dead_off_dock, home, noticed, silent_all, help_all);
  return 0;
}
