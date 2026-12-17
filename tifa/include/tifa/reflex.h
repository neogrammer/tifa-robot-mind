// The reflex layer sits beneath the mind and the mind cannot overrule it.
// It holds the stop, the battery stages and the never-fading hazards.
//
// Hazards are not learned and never fade. Today's list:
//   * harming a person: no touching people, carefully or not, and no moving
//     a person, even out of harm's way (iteration 11);
//   * collisions: a move the body had to stop (a wall, an edge) is not tried
//     again the same way for a while, whatever goal it would serve; it is
//     routed around, never feared;
//   * falls are the body's own business (balance is a low-level competence);
//     the body reports them as collisions.
#pragma once

#include <vector>

#include "tifa/core.h"

namespace tifa {

enum class ReflexState { Normal, Tired, WindDown, Hibernate, Stopped };

struct ReflexConfig {
  float tired_at = 15.f;      // econ mode and the flat tired drive appear
  float wind_down_at = 8.f;   // put things down, go somewhere safe, save memory
  float hibernate_at = 4.f;   // cut power and wait to be plugged in
  float tired_level = 0.6f;   // the flat level of the tired drive
  Tick collision_hold = 12;   // ticks during which the move that collided is not repeated
};

ReflexState reflex_state(const BodyState& body, const ReflexConfig& cfg);
const char* reflex_name(ReflexState s);

// The last few moves that the body had to stop. Kept by the mind, consulted
// by the reflex filter; never written into memory as a fear. More than one is
// kept so that two blocked moves cannot be tried in turns.
struct CollisionMemo {
  struct Stopped {
    Intent intent;
    Tick until = 0;
    // The way itself: where she stood and which way she was heading (a unit
    // vector, zero when there was no heading), so a new goal that sets off
    // the same way from the same spot is the same move.
    float fx = 0.f, fy = 0.f, hx = 0.f, hy = 0.f;
  };
  std::vector<Stopped> stopped;
  bool active = false;  // anything still held
  Intent intent;        // the latest, for the journal
  Tick until = 0;
  void note(const Intent& it, Tick hold_until, float from_x = 0.f, float from_y = 0.f, float head_x = 0.f,
            float head_y = 0.f) {
    active = true;
    intent = it;
    until = hold_until;
    stopped.push_back(Stopped{it, hold_until, from_x, from_y, head_x, head_y});
    if (stopped.size() > 6) stopped.erase(stopped.begin());
  }
};

// Hazards that never fade and are not learned: these filter actions before
// any scoring. Returns true if the intent is forbidden.
bool reflex_forbids(const Intent& intent, bool target_is_person);
bool reflex_forbids(const Intent& intent, bool target_is_person, const CollisionMemo& memo, Tick now);
// The way the body was stopped going: setting off from about the same spot
// (within 0.75) in about the same direction (within 60 degrees), while the
// hold lasts. Whatever the goal, that is the same move; another way is free.
bool way_blocked(const CollisionMemo& memo, Tick now, float x, float y, float head_x, float head_y);

}  // namespace tifa
