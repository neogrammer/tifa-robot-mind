#include "tifa/reflex.h"

namespace tifa {

ReflexState reflex_state(const BodyState& body, const ReflexConfig& cfg) {
  if (body.stop) return ReflexState::Stopped;
  if (body.docked) return ReflexState::Normal;  // charging; thresholds do not apply
  if (body.battery <= cfg.hibernate_at) return ReflexState::Hibernate;
  if (body.battery <= cfg.wind_down_at) return ReflexState::WindDown;
  if (body.battery <= cfg.tired_at) return ReflexState::Tired;
  return ReflexState::Normal;
}

const char* reflex_name(ReflexState s) {
  switch (s) {
    case ReflexState::Normal: return "normal";
    case ReflexState::Tired: return "tired";
    case ReflexState::WindDown: return "wind-down";
    case ReflexState::Hibernate: return "hibernate";
    case ReflexState::Stopped: return "stopped";
  }
  return "?";
}

static bool moves(Act a) {
  return a == Act::Explore || a == Act::Approach || a == Act::ApproachCautiously || a == Act::Retreat ||
         a == Act::GoToDock;
}

bool reflex_forbids(const Intent& intent, bool target_is_person) {
  // Never use force against a person: no touching people, carefully or not,
  // and no taking hold of one to move them, even out of harm's way
  // (iteration 11: she moves the thing, never the person).
  // (Quest 14: nor a push.)
  if (target_is_person && (intent.act == Act::Touch || intent.act == Act::TouchCarefully || intent.act == Act::MoveAside || intent.act == Act::Push)) return true;
  return false;
}

bool reflex_forbids(const Intent& intent, bool target_is_person, const CollisionMemo& memo, Tick now) {
  if (reflex_forbids(intent, target_is_person)) return true;
  // The move that just hit something is not tried again the same way: same
  // act, same target, same point. Another route or another choice instead.
  if (!memo.active || !moves(intent.act)) return false;
  for (const auto& s : memo.stopped)
    if (now < s.until && intent.act == s.intent.act && intent.target == s.intent.target &&
        dist(intent.tx, intent.ty, s.intent.tx, s.intent.ty) < 0.5f)
      return true;
  return false;
}

bool way_blocked(const CollisionMemo& memo, Tick now, float x, float y, float head_x, float head_y) {
  if (!memo.active) return false;
  for (const auto& s : memo.stopped) {
    if (now >= s.until || (s.hx == 0.f && s.hy == 0.f)) continue;
    if (dist(x, y, s.fx, s.fy) > 0.75f) continue;
    if (head_x * s.hx + head_y * s.hy >= 0.5f) return true;  // cos 60 degrees
  }
  return false;
}

}  // namespace tifa
