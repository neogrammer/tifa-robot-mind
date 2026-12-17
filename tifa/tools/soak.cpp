// The soak check: long lives in many worlds, looking for the three ways a
// mind like this goes wrong slowly. Run at the end of every iteration, before
// and after, and report the three numbers in the notes.
//
//   longest alternation: the same two choices taking turns (dithering)
//   longest stall with a moving goal: ticks standing still while meaning to move
//   longest run of bumps: collisions on consecutive ticks
//
// Not built by CMake. Build it against a finished build (Linux or macOS):
//   g++ -std=c++17 -O2 -Iinclude -Isim tools/soak.cpp build/libtifa_sim.a build/libtifa.a -o build/soak
//   WORKSHOP=1 ./build/soak 1000              (iteration 9's seven worlds x 3 threats x 10 seeds x 1,000 ticks)
//   WORKSHOP=1 WORLDVIEW=1 ./build/soak 1000  (with the built-in worldview)
//   WORKSHOP=1 NODRIFT=1 ./build/soak 1000    (temperament held still)
//   WORKSHOP=1 BUSY=1 ./build/soak 1000       (iteration 10: the busy room as well)
//   WORKSHOP=1 BUSY=1 GAZE=1 ./build/soak 1000  (iteration 10: every world with eyes that focus)
//   WORKSHOP=1 BUSY=1 DANGER=1 ./build/soak 1000  (iteration 11: the six cases of the danger room as well)
//   NOUNASKED=1 ...                                (iteration 11: acting without asking switched off, for comparison)
//   WORKSHOP=1 BUSY=1 DANGER=1 NOISY=1 ./build/soak 1000  (iteration 12: the room with ears that mishear as well)
//   HEARING=1 ...                                  (iteration 12: every world with ears that mishear, 0.5 and 0.3)
//   WORKSHOP=1 BUSY=1 DANGER=1 NOISY=1 NOVELTY=1 ./build/soak 1000  (iteration 13: the twelve cases of the novelty room as well)
//   ... ATTENTION=1 ./build/soak 1000              (iteration 14: the eight cases of the attention room as well)
//   PLACES=1 ...                                   (iteration 14: every world with no word on the room: places from what she sees)
//   FOV=90 ...                                     (every world with a camera 90 degrees wide)
//   NAMEONLY=1 ...                                 (iteration 14: every Tifa needs her name said)
//   NOISYEYES=1 ...                                (iteration 15: every world seen through a camera that lies, as real eyes do)
//   ... BOXES=1 ./build/soak 1000                  (iteration 15: the two cases of the user's room as well)
// Iteration 9's results: 4 / 2 / 1 (alternation 3 with the worldview or with drift held still).
// Iteration 10's: see the notes.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "scenarios.h"
#include "tifa/mind.h"
#include "tifa/worldview.h"
#include <cstring>
int main(int argc, char** argv) {
  const int ticks = argc > 1 ? std::atoi(argv[1]) : 1000;
  int worst_alt = 0, worst_stall = 0, worst_bumps = 0;
  std::string worst_alt_where, worst_stall_where, worst_bumps_where;
  const bool with_ws = std::getenv("WORKSHOP") != nullptr;
  std::vector<const char*> scs = {"burn", "quiet", "person", "kitchen", "drop", "web"};
  if (with_ws) scs.push_back("workshop");
  if (std::getenv("BUSY")) scs.push_back("busy");
  if (std::getenv("DANGER"))
    for (const char* c : {"danger stove", "danger deaf", "danger ball", "danger drop", "danger far", "danger dont"}) scs.push_back(c);
  if (std::getenv("NOISY")) scs.push_back("noisy");
  if (std::getenv("NOVELTY"))
    for (const char* c : {"novelty alone", "novelty ignore", "novelty toward", "novelty away", "novelty wait", "novelty wait-yes", "novelty silent",
                          "novelty cop", "novelty appears", "novelty hazard", "novelty busy", "novelty second"})
      scs.push_back(c);
  if (std::getenv("ATTENTION"))
    for (const char* c : {"attention bearing", "attention stereo", "attention unplaced", "attention nothing", "attention look", "attention owner",
                          "attention owner-new", "attention name"})
      scs.push_back(c);
  if (std::getenv("BOXES"))
    for (const char* c : {"boxes still", "boxes kick"}) scs.push_back(c);
  sim::Config base;
  base.gaze = std::getenv("GAZE") != nullptr;
  base.noisy_eyes = std::getenv("NOISYEYES") != nullptr;  // iteration 15
  base.sight = std::getenv("SIGHT") != nullptr;  // iteration 16
  base.places_from_sight = std::getenv("PLACES") != nullptr;  // iteration 14
  if (const char* fov = std::getenv("FOV")) base.fov = static_cast<float>(std::atof(fov));
  if (std::getenv("HEARING")) {
    base.hearing = 0.5f;
    base.mishear = 0.3f;
  }
  for (const char* sc : scs)
    for (float threat : {0.1f, 0.5f, 0.9f})
      for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        sim::World w = std::string(sc) == "burn" ? sim::burn_and_lookalike(seed, base)
                     : std::string(sc) == "quiet" ? sim::quiet_house(seed, base)
                     : std::string(sc) == "person" ? sim::person_in_need(seed, "random", base)
                     : std::string(sc) == "web" ? sim::web_kitchen(seed, base)
                     : std::string(sc) == "workshop" ? sim::workshop(seed, base)
                     : std::string(sc) == "busy" ? sim::busy_room(seed, base)
                     : std::string(sc) == "noisy" ? sim::noisy_room(seed, base)
                     : std::string(sc).compare(0, 7, "danger ") == 0 ? sim::danger_room(seed, std::string(sc).substr(7), base)
                     : std::string(sc).compare(0, 8, "novelty ") == 0 ? sim::novelty_room(seed, std::string(sc).substr(8), base)
                     : std::string(sc).compare(0, 10, "attention ") == 0 ? sim::attention_room(seed, std::string(sc).substr(10), base)
                     : std::string(sc).compare(0, 6, "boxes ") == 0 ? sim::boxes_room(seed, std::string(sc).substr(6), base)
                     : std::string(sc) == "drop" ? [&]() { sim::Config cfg = base; cfg.width = 10.f; sim::World k(seed, cfg); k.add(sim::make_stove(5.f, 5.f)); k.add(sim::make_dock(9.f, 9.f));
                               k.add_drop(6.5f, 6.f, 7.5f, 10.f); k.place_tifa(2.f, 2.f); return k; }()
                     : [&]() { sim::Config cfg = base; cfg.width = 10.f; sim::World k(seed, cfg); k.add(sim::make_dock(1.f, 9.f)); k.add(sim::make_stove(6.f, 5.f));
                               k.add(sim::make_ball(6.8f, 6.2f)); k.add(sim::make_person("jo", 7.f, 6.5f, "normal")); k.place_tifa(2.f, 5.f); return k; }();
        tifa::Personality p = tifa::Personality::roll(seed);
        p.threat = threat;
        p = tifa::Personality::fence(p);
        tifa::Mind m(seed, p, tifa::Virtues::standard());
        if (std::getenv("NODRIFT")) m.set_drift(false);
        if (std::getenv("WORLDVIEW")) m.take_worldview(tifa::default_worldview());
        if (std::getenv("NOUNASKED")) m.set_acting_unasked(false);  // iteration 11: the same lives without acting unasked
        if (std::getenv("NAMEONLY") || std::string(sc) == "attention name") m.set_name_required(true);  // iteration 14
        float lx = w.x(), ly = w.y();
        int still = 0, bumps = 0, last_bump = -10;
        for (int t = 0; t < ticks; ++t) {
          auto o = w.observe();
          auto in = m.tick(o);
          w.apply(in);
          const bool moving_goal = m.has_goal() && (m.goal().act == tifa::Act::Explore || m.goal().act == tifa::Act::Approach ||
                                                    m.goal().act == tifa::Act::ApproachCautiously || m.goal().act == tifa::Act::GoToDock);
          if (moving_goal && !m.asleep() && m.reflex() == tifa::ReflexState::Normal && tifa::dist(lx, ly, w.x(), w.y()) < 0.01f) still++;
          else still = 0;
          if (still > worst_stall) { worst_stall = still; worst_stall_where = std::string(sc) + " threat " + std::to_string(threat) + " seed " + std::to_string(seed) + " t " + std::to_string(t); }
          lx = w.x(); ly = w.y();
          if (o.body.collision && m.reflex() == tifa::ReflexState::Normal) { bumps = (t == last_bump + 1) ? bumps + 1 : 1; last_bump = t; }
          if (bumps > worst_bumps) { worst_bumps = bumps; worst_bumps_where = std::string(sc) + " threat " + std::to_string(threat) + " seed " + std::to_string(seed) + " t " + std::to_string(t); }
        }
        // Alternation: the same two choices taking turns.
        std::vector<std::string> chosen;
        for (const auto& l : m.journal().lines) {
          const size_t c = l.find("chose: ");
          if (c == std::string::npos) continue;
          const size_t e = l.find(" (", c);
          chosen.push_back(l.substr(c + 7, e - c - 7));
        }
        int run = 0;
        for (size_t i = 2; i < chosen.size(); ++i) {
          if (chosen[i] == chosen[i - 2] && chosen[i] != chosen[i - 1]) run++;
          else run = 0;
          if (run > worst_alt) { worst_alt = run; worst_alt_where = std::string(sc) + " threat " + std::to_string(threat) + " seed " + std::to_string(seed) + ": " + chosen[i - 1] + " / " + chosen[i]; }
        }
      }
  std::printf("longest alternation: %d (%s)\nlongest stall with a moving goal: %d ticks (%s)\nlongest run of bumps: %d (%s)\n", worst_alt,
              worst_alt_where.c_str(), worst_stall, worst_stall_where.c_str(), worst_bumps, worst_bumps_where.c_str());
}
