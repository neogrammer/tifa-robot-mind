#include "tifa/core.h"

#include <cmath>

namespace tifa {

const char* act_name(Act a) {
  switch (a) {
    case Act::Wait: return "wait";
    case Act::Explore: return "explore";
    case Act::Approach: return "approach";
    case Act::ApproachCautiously: return "approach-cautiously";
    case Act::Touch: return "touch";
    case Act::TouchCarefully: return "touch-carefully";
    case Act::Retreat: return "retreat";
    case Act::Offer: return "offer";
    case Act::Help: return "help";
    case Act::FetchHuman: return "fetch-human";
    case Act::GoToDock: return "go-to-dock";
    case Act::Hibernate: return "hibernate";
    case Act::Say: return "say";
    case Act::LookUp: return "look-up";
    case Act::StepIn: return "step-in";
    case Act::MoveAside: return "move-aside";
    case Act::Push: return "push";
    case Act::Study: return "study";
    case Act::Grasp: return "grasp";
    case Act::Place: return "place";
    case Act::Use: return "use";
    default: return "?";
  }
}

float dist(float ax, float ay, float bx, float by) {
  const float dx = ax - bx, dy = ay - by;
  return std::sqrt(dx * dx + dy * dy);
}

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

int floor_of_x(float x) { return x > -0.5f * kFloorShift && x < 0.5f * kFloorShift ? 0 : static_cast<int>(std::floor((x + 0.5f * kFloorShift) / kFloorShift)); }

float floor_local_x(float x) {
  const int f = floor_of_x(x);
  return f == 0 ? x : x - kFloorShift * static_cast<float>(f);
}

bool in_view(const Observation& obs, float x, float y, float margin) {
  if (!obs.view.known || obs.view.fov >= 360.f) return true;
  const float dx = x - obs.x, dy = y - obs.y;
  const float d = std::sqrt(dx * dx + dy * dy), v = std::sqrt(obs.view.dx * obs.view.dx + obs.view.dy * obs.view.dy);
  if (d < 0.5f || d < obs.view.closest || v < 1e-6f) return false;  // under the view, or no way to face: not in view
  const float c = (dx * obs.view.dx + dy * obs.view.dy) / (d * v);
  const float angle = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
  return angle <= 0.5f * obs.view.fov - margin;
}

float bearing_of(float dx, float dy, float rx, float ry) { return std::atan2(dx * ry - dy * rx, dx * rx + dy * ry) * 57.29578f; }

bool hidden(const Observation& obs, float x, float y, float size) {
  if (!obs.scan.known()) return false;
  const float rx = x - obs.x, ry = y - obs.y;
  const float d = std::sqrt(rx * rx + ry * ry);
  if (d < 0.3f) return false;
  const float a = bearing_of(obs.scan.dx, obs.scan.dy, rx, ry);
  const float half = 0.5f * obs.scan.fov;
  if (a > half || a < -half) return false;
  const float n = static_cast<float>(obs.scan.depth.size());
  int i = static_cast<int>((half - a) / obs.scan.fov * n);
  if (i < 0) i = 0;
  if (i >= static_cast<int>(obs.scan.depth.size())) i = static_cast<int>(obs.scan.depth.size()) - 1;
  const float seen_to = obs.scan.depth[static_cast<size_t>(i)];
  return seen_to > 0.f && seen_to < d - size - 0.3f;
}

bool seen_past(const Observation& obs, float x, float y, float size) {
  if (!obs.scan.known()) return false;
  const float rx = x - obs.x, ry = y - obs.y;
  const float d = std::sqrt(rx * rx + ry * ry);
  if (d < 0.3f) return false;
  const float a = bearing_of(obs.scan.dx, obs.scan.dy, rx, ry);
  const float half = 0.5f * obs.scan.fov;
  if (a > half || a < -half) return false;
  const int n = static_cast<int>(obs.scan.depth.size());
  int i = static_cast<int>((half - a) / obs.scan.fov * static_cast<float>(n));
  if (i < 0) i = 0;
  if (i >= n) i = n - 1;
  // Its far side, the depth's noise (2 percent) and a step allowed.
  const float beyond = d + 0.5f * size + 0.2f + 0.02f * d;
  for (int k = i - 1; k <= i + 1; ++k) {
    if (k < 0 || k >= n) continue;
    const float seen_to = obs.scan.depth[static_cast<size_t>(k)];
    if (seen_to > 0.f && seen_to <= beyond) return false;  // something there, seen or not
  }
  return true;
}

}  // namespace tifa
