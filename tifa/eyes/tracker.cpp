// tifa_eyes (iteration 10): the drone-style tracker. SORT (simple online
// realtime tracking), in floor coordinates rather than pixels: a turn of the
// head moves everything in the picture, but nothing on the floor.
#include <algorithm>
#include <cmath>
#include <limits>

#include "vision.h"

namespace tifa {
namespace eyes {

namespace {

// Minimum-cost assignment of rows to columns (the Hungarian method, with
// potentials). Pairs costing kBig or more are no match.
constexpr double kBig = 1e6;

std::vector<int> hungarian(const std::vector<std::vector<double>>& cost, size_t cols) {
  const size_t rows = cost.size();
  const size_t n = (std::max)(rows, cols);
  std::vector<int> match(rows, -1);
  if (rows == 0 || cols == 0) return match;
  auto a = [&](size_t i, size_t j) { return i <= rows && j <= cols ? cost[i - 1][j - 1] : kBig; };
  const double inf = std::numeric_limits<double>::infinity();
  std::vector<double> u(n + 1, 0.0), v(n + 1, 0.0);
  std::vector<size_t> p(n + 1, 0), way(n + 1, 0);
  for (size_t i = 1; i <= n; ++i) {
    p[0] = i;
    size_t j0 = 0;
    std::vector<double> minv(n + 1, inf);
    std::vector<char> used(n + 1, 0);
    do {
      used[j0] = 1;
      const size_t i0 = p[j0];
      size_t j1 = 0;
      double delta = inf;
      for (size_t j = 1; j <= n; ++j) {
        if (used[j]) continue;
        const double cur = a(i0, j) - u[i0] - v[j];
        if (cur < minv[j]) {
          minv[j] = cur;
          way[j] = j0;
        }
        if (minv[j] < delta) {
          delta = minv[j];
          j1 = j;
        }
      }
      for (size_t j = 0; j <= n; ++j) {
        if (used[j]) {
          u[p[j]] += delta;
          v[j] -= delta;
        } else {
          minv[j] -= delta;
        }
      }
      j0 = j1;
    } while (p[j0] != 0);
    do {
      const size_t j1 = way[j0];
      p[j0] = p[j1];
      j0 = j1;
    } while (j0 != 0);
  }
  for (size_t j = 1; j <= n; ++j)
    if (p[j] >= 1 && p[j] <= rows && j <= cols && cost[p[j] - 1][j - 1] < kBig) match[p[j] - 1] = static_cast<int>(j - 1);
  return match;
}

// How sure a position reading is: a few centimetres close up, more further off.
float reading_spread(float distance) { return 0.05f + 0.02f * distance; }

void predict(Tracker::Track& tr, float dt) {
  // x' = x + vx dt; the spread grows with the time and with what a kick or a
  // turn could do to the velocity (acceleration noise, 4 (m/s^2)^2).
  tr.x += tr.vx * dt;
  tr.y += tr.vy * dt;
  float F[4][4] = {{1, 0, dt, 0}, {0, 1, 0, dt}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  float FP[4][4] = {}, P2[4][4] = {};
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j)
      for (int k = 0; k < 4; ++k) FP[i][j] += F[i][k] * tr.P[k][j];
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j)
      for (int k = 0; k < 4; ++k) P2[i][j] += FP[i][k] * F[j][k];
  const float q = 4.f, dt2 = dt * dt, dt3 = dt2 * dt, dt4 = dt3 * dt;
  P2[0][0] += q * dt4 / 4.f;
  P2[1][1] += q * dt4 / 4.f;
  P2[0][2] += q * dt3 / 2.f;
  P2[2][0] += q * dt3 / 2.f;
  P2[1][3] += q * dt3 / 2.f;
  P2[3][1] += q * dt3 / 2.f;
  P2[2][2] += q * dt2;
  P2[3][3] += q * dt2;
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) tr.P[i][j] = P2[i][j];
}

void correct(Tracker::Track& tr, float zx, float zy, float spread) {
  // The position is measured; the velocity follows from it.
  const float r2 = spread * spread;
  const float S00 = tr.P[0][0] + r2, S01 = tr.P[0][1], S10 = tr.P[1][0], S11 = tr.P[1][1] + r2;
  const float det = S00 * S11 - S01 * S10;
  if (std::fabs(det) < 1e-12f) return;
  const float I00 = S11 / det, I01 = -S01 / det, I10 = -S10 / det, I11 = S00 / det;
  float K[4][2];
  for (int i = 0; i < 4; ++i) {
    K[i][0] = tr.P[i][0] * I00 + tr.P[i][1] * I10;
    K[i][1] = tr.P[i][0] * I01 + tr.P[i][1] * I11;
  }
  const float y0 = zx - tr.x, y1 = zy - tr.y;
  tr.x += K[0][0] * y0 + K[0][1] * y1;
  tr.y += K[1][0] * y0 + K[1][1] * y1;
  tr.vx += K[2][0] * y0 + K[2][1] * y1;
  tr.vy += K[3][0] * y0 + K[3][1] * y1;
  float P2[4][4];
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) P2[i][j] = tr.P[i][j] - (K[i][0] * tr.P[0][j] + K[i][1] * tr.P[1][j]);
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) tr.P[i][j] = P2[i][j];
}

float size_of(const Thing& t) { return 0.5f * (std::max)(t.height, t.footprint); }

// The evidence for a track's motion (iteration 15). A reading cut by the edge
// of the view teaches nothing: where its middle is moves with the view. Else
// the displacement since the last whole reading counts when it is above the
// noise of two readings; a run of them agreeing (within about 37 degrees, and
// from half to twice as far) makes the track one that moves, its velocity
// their mean; a jump that agrees with nothing is a glitch of the eyes (a new
// side, a partial view), and a track moves no more once its displacements
// fall below the noise or stop agreeing.
void weigh_step(Tracker::Track& tr, float zx, float zy, float distance, bool cut) {
  if (cut) return;
  if (!tr.measured) {
    tr.measured = true;
    tr.mx = zx;
    tr.my = zy;
    tr.since = 0.0;
    return;
  }
  const float span = static_cast<float>((std::max)(1e-3, tr.since));
  const float ddx = (zx - tr.mx) / span, ddy = (zy - tr.my) / span;
  const float step = std::sqrt((zx - tr.mx) * (zx - tr.mx) + (zy - tr.my) * (zy - tr.my));
  tr.mx = zx;
  tr.my = zy;
  tr.since = 0.0;
  if (step < 2.f * reading_spread(distance)) {
    tr.steady = 0;
    tr.sx = tr.sy = 0.f;
    tr.dx = tr.dy = 0.f;
    if (tr.moving) {
      tr.moving = false;
      tr.vx = tr.vy = 0.f;
    }
    return;
  }
  const float a = std::sqrt(ddx * ddx + ddy * ddy), b = std::sqrt(tr.dx * tr.dx + tr.dy * tr.dy);
  const bool agrees = tr.steady > 0 && b > 1e-3f && (ddx * tr.dx + ddy * tr.dy) >= 0.8f * a * b && a <= 2.f * b && a >= 0.5f * b;
  if (agrees) {
    tr.steady++;
    tr.sx += ddx;
    tr.sy += ddy;
  } else {
    tr.steady = 1;
    tr.sx = ddx;
    tr.sy = ddy;
    if (tr.moving) {  // it went another way, or the eyes jumped: believed again only on evidence
      tr.moving = false;
      tr.vx = tr.vy = 0.f;
    }
  }
  tr.dx = ddx;
  tr.dy = ddy;
  if (!tr.moving && tr.steady >= Tracker::kSteady) {
    tr.moving = true;
    tr.vx = tr.sx / static_cast<float>(tr.steady);
    tr.vy = tr.sy / static_cast<float>(tr.steady);
  }
}

}  // namespace

void Tracker::update(std::vector<Thing>& things, double dt_seconds, const Camera& cam, int w, int h) {
  const float dt = static_cast<float>((std::max)(1e-3, dt_seconds));
  for (auto& tr : tracks_) {
    predict(tr, dt);
    tr.since += dt;  // the time since its last whole reading (iteration 15), seen this frame or not
  }
  // What each pairing costs: how far the thing is from where the track was
  // expected, plus a little for looking different (another colour, a very
  // different size). Too far is no pairing at all.
  std::vector<std::vector<double>> cost(tracks_.size(), std::vector<double>(things.size(), kBig));
  for (size_t i = 0; i < tracks_.size(); ++i)
    for (size_t j = 0; j < things.size(); ++j) {
      const Track& tr = tracks_[i];
      const Thing& th = things[j];
      const float d = std::sqrt((tr.x - th.x) * (tr.x - th.x) + (tr.y - th.y) * (tr.y - th.y));
      if (d > cfg_.gate) continue;
      float c = d;
      // (Not for a colour word that turns with the light: color_of.)
      if (!tr.color.empty() && !th.color.empty() && th.color_steady && tr.color != th.color) c += 0.4f;
      const float s = size_of(th);
      if ((std::max)(tr.size, s) > 0.f && std::fabs(tr.size - s) / (std::max)(tr.size, s) > 0.5f) c += 0.3f;
      cost[i][j] = c;
    }
  const std::vector<int> match = hungarian(cost, things.size());
  std::vector<char> taken(things.size(), 0);
  for (size_t i = 0; i < tracks_.size(); ++i) {
    Track& tr = tracks_[i];
    if (match[i] < 0) {
      tr.misses++;
      continue;
    }
    Thing& th = things[static_cast<size_t>(match[i])];
    taken[static_cast<size_t>(match[i])] = 1;
    // Iteration 15: a reading cut by the edge of the view moves the track
    // with wide error bars and teaches it no velocity; a still track's
    // velocity stays nothing until the evidence is in (weigh_step).
    const float keep_vx = tr.vx, keep_vy = tr.vy, zx = th.x, zy = th.y;
    correct(tr, th.x, th.y, reading_spread(th.distance) * (th.cut_place ? 4.f : 1.f));
    if (th.cut_place || !tr.moving) {
      tr.vx = keep_vx;
      tr.vy = keep_vy;
    }
    const bool was_moving = tr.moving;
    weigh_step(tr, zx, zy, th.distance, th.cut_place);
    if (!tr.moving) tr.vx = tr.vy = 0.f;
    // A displacement above the noise not yet believed as motion (or the
    // first of a run of them): the track goes where the reading is, so it
    // does not lag a thing that has begun to move; its velocity waits.
    if (!th.cut_place && !tr.moving && tr.steady >= 1) {
      tr.x = zx;
      tr.y = zy;
    }
    if (tr.moving && !was_moving) {  // believed just now: from where it is
      tr.x = zx;
      tr.y = zy;
    }
    tr.hits++;
    tr.misses = 0;
    if (!th.color.empty() && th.color_steady) tr.color = th.color;
    tr.size = 0.7f * tr.size + 0.3f * size_of(th);
    th.track = tr.id;
    th.vx = tr.vx;
    th.vy = tr.vy;
    // Where it is, as the track has it: steadier than one frame's reading
    // (a thing seen from a new side shifts its middle a little, and a
    // still thing must not seem to come at her).
    th.x = tr.x;
    th.y = tr.y;
  }
  // Something new: a track of its own, its velocity unknown yet.
  for (size_t j = 0; j < things.size(); ++j) {
    if (taken[j]) continue;
    Track tr;
    tr.id = next_id_++;
    tr.x = things[j].x;
    tr.y = things[j].y;
    const float r = reading_spread(things[j].distance);
    tr.P[0][0] = tr.P[1][1] = r * r;
    tr.P[2][2] = tr.P[3][3] = 4.f;
    tr.hits = 1;
    tr.color = things[j].color_steady ? things[j].color : std::string();
    tr.size = size_of(things[j]);
    weigh_step(tr, things[j].x, things[j].y, things[j].distance, things[j].cut_place);
    things[j].track = tr.id;
    things[j].vx = things[j].vy = 0.f;
    tracks_.push_back(tr);
  }
  // Unseen for too long: dropped. Where it should be in view, sooner; out of
  // view (the head turned away), later, so a glance back finds the same track.
  tracks_.erase(std::remove_if(tracks_.begin(), tracks_.end(),
                               [&](const Track& tr) {
                                 if (tr.misses == 0) return false;
                                 float px = 0.f, py = 0.f;
                                 const bool in_view = cam.project(Vec3{tr.x, tr.y, 0.3f}, w, h, px, py) && px >= 0.f && py >= 0.f &&
                                                      px < static_cast<float>(w) && py < static_cast<float>(h);
                                 return tr.misses > (in_view ? cfg_.max_misses_in_view : cfg_.max_misses_out_of_view);
                               }),
                tracks_.end());
}

}  // namespace eyes
}  // namespace tifa
