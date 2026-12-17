// tifa_eyes (iteration 10): merging the body's hints into what the eyes saw.
#include "hints.h"

#include <cmath>

namespace tifa {
namespace eyes {

namespace {

bool emergency(const std::string& state) { return state == "hurt" || state == "danger" || state == "unconscious" || state == "agitated"; }

Quality* find_key(Sighting& s, const std::string& key) {
  for (auto& q : s.qualities)
    if (q.key == key) return &q;
  return nullptr;
}

}  // namespace

void add_hints(Snapshot& snap, const std::vector<Hint>& hints, const HintOptions& opt) {
  // Nearest first: each sighting takes the nearest hint not yet taken.
  std::vector<char> used(hints.size(), 0);
  for (size_t i = 0; i < snap.sightings.size(); ++i) {
    Sighting& s = snap.sightings[i];
    int best = -1;
    float bd = opt.radius;
    for (size_t h = 0; h < hints.size(); ++h) {
      if (used[h]) continue;
      const float d = std::sqrt((hints[h].x - s.x) * (hints[h].x - s.x) + (hints[h].y - s.y) * (hints[h].y - s.y));
      if (d <= bd) {
        bd = d;
        best = static_cast<int>(h);
      }
    }
    if (best < 0) continue;
    used[static_cast<size_t>(best)] = 1;
    const Hint& h = hints[static_cast<size_t>(best)];
    const bool focus = static_cast<int>(i) == snap.focus;
    if (Quality* kind = find_key(s, "kind")) kind->tag = h.dock ? "dock" : (h.person ? "person" : "object");
    if (h.person && !h.state.empty()) {
      if (focus) s.qualities.push_back(Quality::Tag("state", h.state, 0.9f));
      else if (emergency(h.state)) s.qualities.push_back(Quality::Tag("state", h.state, 0.4f));
    }
    if (!focus) continue;
    if (h.person) {
      if (!h.age.empty()) s.qualities.push_back(Quality::Tag("age", h.age, h.age_conf));
      if (!h.sex.empty()) s.qualities.push_back(Quality::Tag("sex", h.sex, h.sex_conf));
      if (opt.face_when_unseen && !h.face.empty() && !find_key(s, "face")) s.qualities.push_back(Quality::Tag("face", h.face, 0.9f));
    }
    for (const auto& q : h.details) s.qualities.push_back(q);
  }
}

}  // namespace eyes
}  // namespace tifa
