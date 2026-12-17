// The store check (Tifa on the Quest 6): her memory in chunks must change
// nothing she does. Two Tifas live the same life in the same building, one
// with all she knows in RAM, one with her store on disk; every tick their
// intents and their journals are compared, and at the end the second brings
// everything back and the two memories are compared whole. Any body read
// while it is on disk stops the run (strict).
//
// Not built by CMake. Build it against a finished build (from inside tifa/):
//   g++ -std=c++17 -O2 -Iinclude -Isim tools/store_check.cpp build/libtifa_sim.a build/libtifa.a -o build/store_check
//   ./build/store_check DIR [seeds=8] [ticks=6000] [radius=1] [first_seed=1]
// Prints a line a life (the floors she stood on, what was put away and
// brought back) and "same" or the first difference; exit 0 when every life
// is the same.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>

#include "scenarios.h"
#include "tifa/mind.h"
#include "tifa/protocol.h"
#include "tifa/worldview.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: store_check DIR [seeds] [ticks] [radius] [first_seed]\n");
    return 2;
  }
  const std::string root = argv[1];
  const int seeds = argc > 2 ? std::atoi(argv[2]) : 8;
  const int ticks = argc > 3 ? std::atoi(argv[3]) : 6000;
  const int radius = argc > 4 ? std::atoi(argv[4]) : 1;
  const int first = argc > 5 ? std::atoi(argv[5]) : 1;
  tifa::set_store_strict(true);
  tifa::Worldview wv;
  std::string wv_where, werr;
  const bool have_wv = tifa::find_worldview("", wv, wv_where, werr);
  int differ = 0;
  for (int seed = first; seed < first + seeds; ++seed) {
    sim::Config c;
    c.fov = 90.f;
    c.places_from_sight = true;
    c.sight = true;
    const std::uint64_t useed = static_cast<std::uint64_t>(seed);
    sim::BuildingInfo ia, ib;
    sim::World wa = sim::tower(useed, c, &ia), wb = sim::tower(useed, c, &ib);
    tifa::Personality p = tifa::Personality::roll(useed);
    p.threat = 0.5f;
    p.ei = 0.5f;
    p = tifa::Personality::fence(p);
    tifa::Mind ma(useed, p, tifa::Virtues::standard()), mb(useed, p, tifa::Virtues::standard());
    if (have_wv) {
      ma.take_worldview(wv, "", "");
      mb.take_worldview(wv, "", "");
    }
    const std::string dir = root + "/life-" + std::to_string(seed);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::string err;
    if (!mb.use_store(dir, err)) {
      std::fprintf(stderr, "store: %s\n", err.c_str());
      return 2;
    }
    mb.memory().set_store_radius(radius);
    std::string first_diff;
    size_t ja = 0;
    std::set<int> floors;
    for (int t = 0; t < ticks && first_diff.empty(); ++t) {
      const tifa::Observation oa = wa.observe(), ob = wb.observe();
      const tifa::Intent ia_ = ma.tick(oa), ib_ = mb.tick(ob);
      floors.insert(wa.floor());
      const std::string sa = tifa::intent_to_json(ia_).dump(), sb = tifa::intent_to_json(ib_).dump();
      if (sa != sb) first_diff = "tick " + std::to_string(t) + ": intents differ\n  " + sa + "\n  " + sb;
      const auto& la = ma.journal().lines;
      const auto& lb = mb.journal().lines;
      if (first_diff.empty() && la.size() != lb.size()) first_diff = "tick " + std::to_string(t) + ": journals differ in length";
      for (size_t i = ja; first_diff.empty() && i < la.size(); ++i)
        if (la[i] != lb[i]) first_diff = "tick " + std::to_string(t) + ": journal differs\n  " + la[i] + "\n  " + lb[i];
      ja = la.size();
      wa.apply(ia_);
      wb.apply(ib_);
    }
    const tifa::StoreStats st = mb.memory().store_stats();
    const int in_ram = mb.memory().resident_count(), things = static_cast<int>(mb.memory().entities.size());
    if (first_diff.empty()) {
      // Everything back, then the two memories whole.
      for (const auto& e : mb.memory().entities) mb.memory().entity(e.id);
      const std::string a = ma.to_json().dump(), b = mb.to_json().dump();
      if (a != b) {
        size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        const size_t from = i > 120 ? i - 120 : 0;
        first_diff = "the memories differ at byte " + std::to_string(i) + "\n  " + a.substr(from, 240) + "\n  " + b.substr(from, 240);
      }
    }
    std::string fl;
    for (int f : floors) fl += (fl.empty() ? "" : ",") + std::to_string(f);
    std::printf("seed %d: floors %s; %d things, %d in RAM at the end; floors put away %lld, brought back %lld; bodies put away %lld, brought back %lld, fetched one by one %lld; files written %lld (%lld KB), read %lld (%lld KB); faults %lld: %s\n",
                seed, fl.c_str(), things, in_ram, st.floors_out, st.floors_in, st.put_away, st.brought_back, st.fetched, st.writes, st.bytes_written / 1024,
                st.reads, st.bytes_read / 1024, tifa::body_faults(), first_diff.empty() ? "same" : "DIFFERENT");
    if (!first_diff.empty()) {
      std::printf("  %s\n", first_diff.c_str());
      differ++;
    }
    std::fflush(stdout);
  }
  std::printf("%d of %d lives the same\n", seeds - differ, seeds);
  return differ == 0 ? 0 : 1;
}
