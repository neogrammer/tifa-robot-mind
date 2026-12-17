// tifa_eyes (iteration 10): finding things in a frame, reading them, and the
// snapshot handed to the mind. See vision.h for the four steps.
#include "vision.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <numeric>

#include <opencv2/imgproc.hpp>

namespace tifa {
namespace eyes {

namespace {

constexpr float kPi = 3.14159265358979f;

float len(Vec3 v) { return std::sqrt(dot(v, v)); }

struct UnionFind {
  std::vector<int> parent;
  explicit UnionFind(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0); }
  int find(int a) {
    while (parent[static_cast<size_t>(a)] != a) {
      parent[static_cast<size_t>(a)] = parent[static_cast<size_t>(parent[static_cast<size_t>(a)])];
      a = parent[static_cast<size_t>(a)];
    }
    return a;
  }
  void join(int a, int b) {
    a = find(a);
    b = find(b);
    if (a != b) parent[static_cast<size_t>(b)] = a;
  }
};

// The share of a surface lying in a few flat faces (up to three), and the
// facing of the biggest: a box is nearly all faces, a ball or a pot none.
// Normals within 10 degrees of each other are one face; a face must hold at
// least 15% of the surface (a cylinder's normals sweep round, so no 10
// degree cone holds that much of it).
float planar_share(const std::vector<Vec3>& normals, Vec3* biggest) {
  if (normals.size() < 8) return -1.f;
  const float cos_cone = std::cos(10.f * kPi / 180.f);
  std::vector<char> used(normals.size(), 0);
  size_t covered = 0;
  const size_t step = (std::max)(static_cast<size_t>(1), normals.size() / 150);
  for (int round = 0; round < 3; ++round) {
    size_t best = normals.size(), best_count = 0;
    for (size_t a = 0; a < normals.size(); a += step) {
      if (used[a]) continue;
      size_t count = 0;
      for (size_t b = 0; b < normals.size(); ++b)
        if (!used[b] && dot(normals[a], normals[b]) > cos_cone) count++;
      if (count > best_count) {
        best_count = count;
        best = a;
      }
    }
    if (best == normals.size() || static_cast<float>(best_count) < 0.15f * static_cast<float>(normals.size())) break;
    if (round == 0 && biggest) *biggest = normals[best];
    const Vec3 n = normals[best];
    for (size_t b = 0; b < normals.size(); ++b)
      if (!used[b] && dot(n, normals[b]) > cos_cone) {
        used[b] = 1;
        covered++;
      }
  }
  return static_cast<float>(covered) / static_cast<float>(normals.size());
}

// How long a thing is on the floor: the longer side of the rectangle of
// least perimeter round its points seen from above, tried along each edge of
// their hull. (Least perimeter, not least area: two faces of a box seen
// corner-on make an L, which a square and a diagonal strip enclose with the
// same area, but only the square with the least perimeter.)
float footprint_of(const std::vector<cv::Point2f>& pts) {
  if (pts.size() < 2) return 0.f;
  std::vector<cv::Point2f> hull;
  cv::convexHull(pts, hull);
  if (hull.size() < 2) return 0.f;
  float best_perimeter = 1e30f, best_long = 0.f;
  for (size_t e = 0; e < hull.size(); ++e) {
    const cv::Point2f a = hull[e], b = hull[(e + 1) % hull.size()];
    const float ex = b.x - a.x, ey = b.y - a.y, el = std::sqrt(ex * ex + ey * ey);
    if (el < 1e-6f) continue;
    const float ux = ex / el, uy = ey / el;  // along the edge, and across it
    float lo_u = 1e30f, hi_u = -1e30f, lo_v = 1e30f, hi_v = -1e30f;
    for (const auto& p : hull) {
      const float u = p.x * ux + p.y * uy, v = -p.x * uy + p.y * ux;
      lo_u = (std::min)(lo_u, u);
      hi_u = (std::max)(hi_u, u);
      lo_v = (std::min)(lo_v, v);
      hi_v = (std::max)(hi_v, v);
    }
    const float w = hi_u - lo_u, h = hi_v - lo_v;
    if (w + h < best_perimeter) {
      best_perimeter = w + h;
      best_long = (std::max)(w, h);
    }
  }
  return best_long;
}

// A thing's rough shape from its build and its faces: upright (much taller
// than wide), flat (much wider than tall), else a box (mostly flat faces) or
// round (none). How sure, 0 to 1: the margin past each line.
void shape_of(const Thing& t, std::string& shape, float& sure) {
  if (t.upright) {
    shape = "upright";
    sure = 1.f;
  } else if (t.flat) {
    shape = "flat";
    sure = 1.f;
  } else if (t.planar < 0.f) {
    shape = "box";  // too small to see its faces: a guess
    sure = 0.f;
  } else if (t.planar >= 0.55f) {
    shape = "box";
    sure = (std::min)(1.f, (t.planar - 0.55f) / 0.3f + 0.5f);
  } else if (t.planar <= 0.3f) {
    shape = "round";
    sure = (std::min)(1.f, (0.3f - t.planar) / 0.3f + 0.5f);
  } else {
    shape = t.planar >= 0.425f ? "box" : "round";
    sure = 0.f;
  }
}

// A pixel's hue (degrees), saturation and brightness, 0 to 1.
void hsv_of(const cv::Vec3b& bgr, float& h, float& s, float& v) {
  const float b = bgr[0] / 255.f, g = bgr[1] / 255.f, r = bgr[2] / 255.f;
  const float hi = (std::max)(r, (std::max)(g, b)), lo = (std::min)(r, (std::min)(g, b));
  v = hi;
  s = hi > 0.f ? (hi - lo) / hi : 0.f;
  h = 0.f;
  const float c = hi - lo;
  if (c <= 0.f) return;
  if (hi == r) h = 60.f * std::fmod((g - b) / c, 6.f);
  else if (hi == g) h = 60.f * ((b - r) / c + 2.f);
  else h = 60.f * ((r - g) / c + 4.f);
  if (h < 0.f) h += 360.f;
}

// Hue families: 0 red, 1 orange, 2 yellow, 3 green, 4 blue, 5 purple, 6 pink.
int hue_family(float h) {
  if (h < 15.f || h >= 345.f) return 0;
  if (h < 45.f) return 1;
  if (h < 70.f) return 2;
  if (h < 165.f) return 3;
  if (h < 255.f) return 4;
  if (h < 290.f) return 5;
  return 6;
}

// What colour a thing is, from all its pixels, as a person would say it
// under any light: by the family of hues most of it shows, or, if most of it
// shows none, by how bright its best-lit quarter is (a silver box is still
// silver on its shaded side). Brightness then splits the families a word
// depends on: dark orange is brown, pale red is pink. A pixel is grey below
// grey_line in saturation (0.18; color_of below tries the line a little
// either side).
std::string color_vote(const std::vector<cv::Vec3b>& px, float grey_line, float& share) {
  share = 0.f;
  if (px.empty()) return "";
  std::vector<float> grey_v;
  std::vector<std::vector<float>> fam_v(7), fam_s(7);
  for (const auto& p : px) {
    float h = 0.f, s = 0.f, v = 0.f;
    hsv_of(p, h, s, v);
    if (s < grey_line || v < 0.18f) grey_v.push_back(v);
    else {
      const int f = hue_family(h);
      fam_v[static_cast<size_t>(f)].push_back(v);
      fam_s[static_cast<size_t>(f)].push_back(s);
    }
  }
  auto best_lit = [](std::vector<float> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() * 3 / 4];
  };
  size_t best = 0;
  for (size_t f = 1; f < 7; ++f)
    if (fam_v[f].size() > fam_v[best].size()) best = f;
  const float n = static_cast<float>(px.size());
  if (grey_v.size() >= fam_v[best].size()) {
    share = static_cast<float>(grey_v.size()) / n;
    const float v = best_lit(grey_v);
    return v >= 0.92f ? "white" : v >= 0.4f ? "silver" : v >= 0.18f ? "grey" : "black";
  }
  share = static_cast<float>(fam_v[best].size()) / n;
  const float v = best_lit(fam_v[best]), s = best_lit(fam_s[best]);
  switch (best) {
    case 0:
      return v < 0.35f ? "brown" : (s < 0.5f && v > 0.6f ? "pink" : "red");
    case 1:
      return v < 0.7f ? "brown" : "orange";
    case 2:
      return "yellow";
    case 3:
      return "green";
    case 4:
      return "blue";
    case 5:
      return "purple";
    default:
      return s < 0.5f ? "pink" : "purple";
  }
}

}  // namespace

Vec3 normalized(Vec3 v) {
  const float n = len(v);
  return n > 1e-9f ? v * (1.f / n) : Vec3{1.f, 0.f, 0.f};
}

Camera Camera::looking_at(float x, float y, float z, float look_x, float look_y, float look_z, float hfov_deg) {
  Camera c;
  c.pos = {x, y, z};
  c.forward = normalized(Vec3{look_x - x, look_y - y, look_z - z});
  c.up = {0.f, 0.f, 1.f};
  c.hfov = hfov_deg;
  return c;
}

void Camera::axes(Vec3& f, Vec3& r, Vec3& u) const {
  f = normalized(forward);
  r = cross(f, up);
  if (len(r) < 1e-4f) r = cross(f, Vec3{0.f, 1.f, 0.f});
  r = normalized(r);
  u = cross(r, f);
}

float Camera::focal(int w) const { return 0.5f * static_cast<float>(w) / std::tan(0.5f * hfov * kPi / 180.f); }

Vec3 Camera::ray(float px, float py, int w, int h) const {
  Vec3 f, r, u;
  axes(f, r, u);
  const float fl = focal(w);
  return f + r * ((px - 0.5f * static_cast<float>(w)) / fl) - u * ((py - 0.5f * static_cast<float>(h)) / fl);
}

bool Camera::project(Vec3 p, int w, int h, float& px, float& py) const {
  Vec3 f, r, u;
  axes(f, r, u);
  const Vec3 v = p - pos;
  const float zc = dot(v, f);
  if (zc <= 1e-4f) return false;
  const float fl = focal(w);
  px = 0.5f * static_cast<float>(w) + fl * dot(v, r) / zc;
  py = 0.5f * static_cast<float>(h) - fl * dot(v, u) / zc;
  return true;
}

std::string color_of(const std::vector<cv::Vec3b>& px, float& share, bool& steady) {
  const std::string word = color_vote(px, kGreyLine, share);
  float other = 0.f;
  steady = word.empty() || (color_vote(px, kGreyLine - kGreyBand, other) == word && color_vote(px, kGreyLine + kGreyBand, other) == word);
  return word;
}

std::string color_word(const cv::Vec3b& bgr) {
  float share = 0.f;
  bool steady = true;
  return color_of({bgr}, share, steady);
}

Eyes::Eyes(Config cfg) : cfg_(std::move(cfg)), tracker_(cfg_) { faces_.match_threshold = cfg_.face_match; }

bool Eyes::load_faces(std::string& err) {
  if (cfg_.yunet_model.empty() || cfg_.sface_model.empty()) {
    err = "no face models given";
    return false;
  }
  return faces_.load_models(cfg_.yunet_model, cfg_.sface_model, err);
}

std::vector<Thing> Eyes::detect(const Frame& fr) const {
  std::vector<Thing> out;
  if (fr.depth.empty() || fr.depth.type() != CV_32FC1) return out;
  const int W = fr.depth.cols, H = fr.depth.rows;
  Vec3 f, r, u;
  fr.cam.axes(f, r, u);
  const float fl = fr.cam.focal(W);
  const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
  std::vector<Vec3> P(N);
  std::vector<float> range(N, 0.f);
  std::vector<unsigned char> on(N, 0);
  for (int j = 0; j < H; ++j) {
    const float* row = fr.depth.ptr<float>(j);
    for (int i = 0; i < W; ++i) {
      const float d = row[i];
      if (!(d > 0.f) || !std::isfinite(d)) continue;
      const Vec3 ray = f + r * ((static_cast<float>(i) + 0.5f - 0.5f * static_cast<float>(W)) / fl) -
                       u * ((static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(H)) / fl);
      const Vec3 p = fr.cam.pos + (fr.depth_is_range ? normalized(ray) : ray) * d;
      const size_t k = static_cast<size_t>(j) * static_cast<size_t>(W) + static_cast<size_t>(i);
      P[k] = p;
      range[k] = fr.depth_is_range ? d : len(ray) * d;
      // Standing up off the floor, and inside the walkable area if it is
      // known (beyond it is the room itself).
      bool inside = true;
      if (fr.extent.known)
        inside = p.x > fr.extent.xmin + 0.05f && p.x < fr.extent.xmax - 0.05f && p.y > fr.extent.ymin + 0.05f && p.y < fr.extent.ymax - 0.05f;
      if (p.z > cfg_.floor_eps && p.z < cfg_.max_height + 1.f && inside) on[k] = 1;
    }
  }
  // Neighbours close in space are one thing; a jump in depth splits two. The
  // gap allowed grows with distance (pixels are further apart out there).
  // A surface seen at a slant spreads its pixels far apart in depth, so two
  // neighbours are one thing as well when the second carries on the surface
  // the first lies on: it is where the line through the pixel before them
  // (on either side) says it should be.
  UnionFind uf(N);
  auto gap = [&](size_t a) { return 0.06f + 3.f * range[a] / fl; };
  auto carries_on = [&](size_t before, size_t a, size_t b) {
    if (!on[before]) return false;
    const Vec3 step = P[a] - P[before];
    return len(step) < 1.f && len(P[b] - (P[a] + step)) < 0.5f * gap(a);
  };
  // A level surface (the top of a low thing, a mat on the floor) seen at a
  // slant spreads one pixel over range^2 / (height of the camera above it x
  // focal length) of floor: at the same height, that far apart is still one.
  auto level = [&](size_t a, size_t b) {
    if (std::fabs(P[a].z - P[b].z) > 0.03f) return false;
    const float above = (std::max)(0.05f, fr.cam.pos.z - P[a].z);
    const float spread = range[a] * range[a] / (above * fl);
    return std::hypot(P[a].x - P[b].x, P[a].y - P[b].y) < 1.5f * spread;
  };
  auto link = [&](size_t a, size_t b, size_t stride, bool has_before, bool has_after) {
    if (!on[a] || !on[b]) return;
    const bool adjacent = len(P[a] - P[b]) < gap(a);
    const bool surface = (has_before && carries_on(a - stride, a, b)) || (has_after && carries_on(b + stride, b, a)) || level(a, b);
    if (adjacent || surface) uf.join(static_cast<int>(a), static_cast<int>(b));
  };
  const size_t row = static_cast<size_t>(W);
  for (int j = 0; j < H; ++j)
    for (int i = 0; i < W; ++i) {
      const size_t k = static_cast<size_t>(j) * row + static_cast<size_t>(i);
      if (i + 1 < W) link(k, k + 1, 1, i > 0, i + 2 < W);
      if (j + 1 < H) link(k, k + row, row, j > 0, j + 2 < H);
    }
  std::map<int, std::vector<int>> parts;
  for (size_t k = 0; k < N; ++k)
    if (on[k]) parts[uf.find(static_cast<int>(k))].push_back(static_cast<int>(k));

  // The floor directions: ahead, and to the right.
  Vec3 ahead = normalized(Vec3{f.x, f.y, 0.f});
  if (std::fabs(f.x) + std::fabs(f.y) < 1e-4f) ahead = normalized(Vec3{u.x, u.y, 0.f});
  const Vec3 right{ahead.y, -ahead.x, 0.f};
  std::vector<int> label(N, -1);
  for (auto& kv : parts) {
    const std::vector<int>& px = kv.second;
    if (static_cast<int>(px.size()) < cfg_.min_pixels) continue;
    Thing t;
    t.pixels = px;
    float lat_lo = 1e9f, lat_hi = -1e9f, along_lo = 1e9f, along_hi = -1e9f, top = -1e9f, mean_range = 0.f;
    int x0 = W, x1 = -1, y0 = H, y1 = -1;
    std::vector<float> off;  // Quest 13: how far each of its points is from the camera, on the floor
    off.reserve(px.size());
    for (int k : px) {
      const Vec3 p = P[static_cast<size_t>(k)] - fr.cam.pos;
      const float lat = dot(p, right), along = dot(p, ahead);
      off.push_back(std::sqrt(lat * lat + along * along));
      lat_lo = (std::min)(lat_lo, lat);
      lat_hi = (std::max)(lat_hi, lat);
      along_lo = (std::min)(along_lo, along);
      along_hi = (std::max)(along_hi, along);
      top = (std::max)(top, P[static_cast<size_t>(k)].z);
      mean_range += range[static_cast<size_t>(k)];
      const int i = k % W, j = k / W;
      x0 = (std::min)(x0, i);
      x1 = (std::max)(x1, i);
      y0 = (std::min)(y0, j);
      y1 = (std::max)(y1, j);
    }
    mean_range /= static_cast<float>(px.size());
    // One pixel's width, out there, so a thing a pixel wide is not nothing wide.
    const float pixel = mean_range / fl;
    t.width = lat_hi - lat_lo + pixel;
    t.height = top;
    t.box = cv::Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    t.cut = x0 == 0 || y0 == 0 || x1 == W - 1 || y1 == H - 1;
    const bool cut_side = x0 == 0 || x1 == W - 1;  // how wide it is, unknown
    t.cut_place = cut_side || y1 == H - 1;         // and where its middle is (its near face below the frame)
    // How far its nearest part is, on the floor (Quest 13): the distance a
    // few of its points are nearer than (the 3rd in a hundred, one at least),
    // so that one stray point of depth does not bring the thing nearer; not
    // said of a thing that runs off the bottom of the frame, whose nearest
    // part is not in view.
    if (y1 < H - 1 && !off.empty()) {
      const size_t nth = (std::min)(off.size() - 1, (std::max)(static_cast<size_t>(1), off.size() * 3 / 100));
      std::nth_element(off.begin(), off.begin() + static_cast<std::ptrdiff_t>(nth), off.end());
      t.nearest = off[nth];
    }
    // Its centre: halfway across, and as deep behind its nearest face as it
    // is wide (a ball's centre, a box seen face-on), or halfway through what
    // can be seen of it, whichever is further (something long seen end-on).
    const float lat_c = 0.5f * (lat_lo + lat_hi);
    const float along_c = (std::max)(along_lo + 0.5f * t.width, 0.5f * (along_lo + along_hi));
    const Vec3 c = fr.cam.pos + ahead * along_c + right * lat_c;
    t.x = c.x;
    t.y = c.y;
    t.distance = std::sqrt(along_c * along_c + lat_c * lat_c);
    // How big it is on the floor, whichever way it is turned: the longer side
    // of the smallest rectangle round what can be seen of it from above (a
    // box turned 45 degrees is as wide across as its diagonal, but no bigger).
    std::vector<cv::Point2f> floor_pts;
    floor_pts.reserve(px.size());
    for (int k : px) floor_pts.emplace_back(P[static_cast<size_t>(k)].x, P[static_cast<size_t>(k)].y);
    t.footprint = footprint_of(floor_pts) + pixel;
    t.upright = !cut_side && t.height >= 1.6f * t.width && t.height >= 0.5f;
    t.flat = !t.upright && t.height <= 0.35f * t.footprint && t.height <= 0.3f;
    t.person_like = t.upright && t.height >= 0.9f && t.height <= 2.1f && t.width >= 0.25f && t.width <= 0.9f;
    // Its faces, from its surface normals.
    std::vector<Vec3> normals;
    for (int k : px) {
      const int i = k % W, j = k / W;
      if (i + 1 >= W || j + 1 >= H) continue;
      const size_t a = static_cast<size_t>(k), b = a + 1, d = a + static_cast<size_t>(W);
      if (uf.find(static_cast<int>(b)) != kv.first || uf.find(static_cast<int>(d)) != kv.first || !on[b] || !on[d]) continue;
      Vec3 n = cross(P[b] - P[a], P[d] - P[a]);
      if (len(n) < 1e-9f) continue;
      n = normalized(n);
      if (dot(n, fr.cam.pos - P[a]) < 0.f) n = n * -1.f;  // facing the camera
      normals.push_back(n);
    }
    Vec3 biggest{0.f, 0.f, 1.f};
    t.planar = planar_share(normals, &biggest);
    // The room, not a thing: too tall or too wide, or a big upright flat face
    // running off the edge of the view (a stretch of wall).
    if (t.height > cfg_.max_height || t.width > cfg_.max_width) continue;
    // (Off the side or the top: a thing close up runs off the bottom too,
    // and a stove is no wall; a wall is wide or reaches high.)
    if ((cut_side || y0 == 0) && t.planar >= 0.7f && std::fabs(biggest.z) < 0.25f && (t.width >= 1.5f || t.height >= 1.8f) && !t.person_like) continue;
    for (int k : px) label[static_cast<size_t>(k)] = static_cast<int>(out.size());
    out.push_back(std::move(t));
  }

  // Colours, from the colour pixels inside each thing (not its rim, where
  // the floor or what is behind it shows through).
  if (!fr.color.empty() && fr.color.type() == CV_8UC3) {
    const int Wc = fr.color.cols, Hc = fr.color.rows;
    for (size_t n = 0; n < out.size(); ++n) {
      Thing& t = out[n];
      const int cx0 = t.box.x * Wc / W, cx1 = (t.box.x + t.box.width) * Wc / W, cy0 = t.box.y * Hc / H, cy1 = (t.box.y + t.box.height) * Hc / H;
      t.color_box = cv::Rect(cx0, cy0, (std::max)(1, cx1 - cx0), (std::max)(1, cy1 - cy0));
      std::vector<cv::Vec3b> inner, rim;
      for (int cj = cy0; cj < cy1 && cj < Hc; ++cj)
        for (int ci = cx0; ci < cx1 && ci < Wc; ++ci) {
          const int i = ci * W / Wc, j = cj * H / Hc;
          const size_t k = static_cast<size_t>(j) * static_cast<size_t>(W) + static_cast<size_t>(i);
          if (label[k] != static_cast<int>(n)) continue;
          const bool in = i > 0 && j > 0 && i + 1 < W && j + 1 < H && label[k - 1] == label[k] && label[k + 1] == label[k] &&
                          label[k - static_cast<size_t>(W)] == label[k] && label[k + static_cast<size_t>(W)] == label[k];
          (in ? inner : rim).push_back(fr.color.at<cv::Vec3b>(cj, ci));
        }
      if (inner.size() < 12) inner.insert(inner.end(), rim.begin(), rim.end());  // a small thing: its rim is most of it
      t.color = color_of(inner, t.color_share, t.color_steady);
    }
  }
  return out;
}

void Eyes::read_thoroughly(const Frame& fr, Thing& t) {
  // Shape: its build, then its faces. Faces need pixels to be seen, and the
  // whole of the thing: one fewer than ten pixels across, or cut off by the
  // edge of the view (a slice of a ball is nearly flat), says too little.
  float sure = 0.f;
  shape_of(t, t.shape, sure);
  if ((std::min)(t.box.width, t.box.height) < 10 || t.cut) sure = 0.f;
  t.shape_conf = (t.upright || t.flat) ? (t.cut ? 0.65f : 0.85f) : 0.45f + 0.45f * sure;
  // How warm it is: the heat view's middle reading over it, surest close up
  // (as near qualities are), less so further off (sure enough to about 7.5).
  if (!fr.heat.empty() && fr.heat.type() == CV_32FC1 && fr.heat.size() == fr.depth.size()) {
    std::vector<float> hv;
    hv.reserve(t.pixels.size());
    for (int k : t.pixels) hv.push_back(fr.heat.at<float>(k / fr.heat.cols, k % fr.heat.cols));
    if (!hv.empty()) {
      std::nth_element(hv.begin(), hv.begin() + static_cast<std::ptrdiff_t>(hv.size() / 2), hv.end());
      t.temperature = hv[hv.size() / 2];
      t.temperature_conf = t.distance <= cfg_.close_look ? 0.9f : (std::max)(0.3f, 0.9f - 0.06f * (t.distance - cfg_.close_look));
    }
  }
  // A face, for someone built like a person: the upper part of them.
  if (t.person_like && faces_.ready() && !fr.color.empty()) {
    cv::Rect head = t.color_box;
    const int grow = head.width / 3;
    head.x -= grow;
    head.width += 2 * grow;
    head.height = (std::max)(1, head.height * 2 / 5);
    head &= cv::Rect(0, 0, fr.color.cols, fr.color.rows);
    std::string introduced;
    float nearest = 0.75f;
    for (const auto& n : fr.names) {
      const float d = std::sqrt((n.x - t.x) * (n.x - t.x) + (n.y - t.y) * (n.y - t.y));
      if (d < nearest) {
        nearest = d;
        introduced = n.name;
      }
    }
    FaceBook::Seen seen;
    if (head.area() > 0 && faces_.look(fr.color, head, introduced, seen)) {
      t.face = seen.name;
      t.face_conf = seen.conf;
      t.face_new = seen.is_new;
    }
  }
}

Sighting to_sighting(const Thing& t) {
  Sighting s;
  s.x = t.x;
  s.y = t.y;
  s.track = t.track;  // iteration 15: the track, a second witness to continuity
  s.cut = t.cut_place;  // and whether where it is, is in doubt (only part of it in view)
  s.nearest = t.nearest;  // Quest 13: how far its nearest part is, when it is in view
  if (!t.focus) {
    // The corner of her eye: what kind of thing, its rough shape, colour and
    // size, at glimpse confidence (as the text world gives them).
    std::string shape;
    float sure = 0.f;
    shape_of(t, shape, sure);
    s.qualities.push_back(Quality::Tag("kind", t.person_like ? "person" : "object", 0.5f));
    s.qualities.push_back(Quality::Tag("shape", shape, 0.4f));
    if (!t.color.empty()) s.qualities.push_back(Quality::Tag("color", t.color, 0.4f));
    s.qualities.push_back(Quality::Num("size", clamp01(0.5f * (std::max)(t.height, t.footprint)), 0.4f));
    return s;
  }
  // In focus: everything she needs, each as sure as the reading is.
  const bool person = !t.face.empty() || t.person_like;
  s.qualities.push_back(Quality::Tag("kind", person ? "person" : "object", !t.face.empty() ? 0.95f : (person ? 0.65f : 0.9f)));
  s.qualities.push_back(Quality::Tag("shape", t.shape.empty() ? "box" : t.shape, t.shape_conf));
  // A doubtful colour word (Tifa on the Quest, phase 2: see color_of) at a
  // glimpse's confidence, below what she takes as seen clearly: she knows
  // the thing by its place, shape, size and warmth, and not by a word that
  // turns with the light.
  if (!t.color.empty())
    s.qualities.push_back(Quality::Tag(
        "color", t.color, !t.color_steady ? 0.45f : (t.color_share >= 0.5f ? 0.85f : (t.color_share >= 0.3f ? 0.65f : 0.45f))));
  s.qualities.push_back(Quality::Num("size", clamp01(0.5f * (std::max)(t.height, t.footprint)), t.cut ? 0.5f : 0.85f));
  if (t.temperature >= 0.f) s.qualities.push_back(Quality::Num("temperature", clamp01(t.temperature), t.temperature_conf));
  if (!t.face.empty()) s.qualities.push_back(Quality::Tag("face", t.face, t.face_conf));
  return s;
}

Snapshot Eyes::see(const Frame& f) {
  const auto t0 = std::chrono::steady_clock::now();
  std::vector<Thing> things = detect(f);
  tracker_.update(things, f.dt, f.cam, f.depth.cols, f.depth.rows);
  // The focus: the thing nearest the look point, within the focus radius
  // (measured to its near side: a big thing is in focus when she looks at
  // any of it).
  int focus = -1;
  if (f.has_look) {
    float best = cfg_.focus_radius;
    for (size_t i = 0; i < things.size(); ++i) {
      const float d = std::sqrt((things[i].x - f.look_x) * (things[i].x - f.look_x) + (things[i].y - f.look_y) * (things[i].y - f.look_y));
      const float reach = (std::max)(0.f, d - 0.5f * things[i].width);
      if (reach <= best) {
        best = reach;
        focus = static_cast<int>(i);
      }
    }
  }
  Snapshot snap;
  snap.frame = f.frame;
  if (focus >= 0) {
    Thing& ft = things[static_cast<size_t>(focus)];
    ft.focus = true;
    read_thoroughly(f, ft);
  }
  for (size_t i = 0; i < things.size(); ++i) {
    snap.sightings.push_back(to_sighting(things[i]));
    snap.tracks.push_back(things[i].track);
    snap.vx.push_back(things[i].vx);
    snap.vy.push_back(things[i].vy);
  }
  snap.focus = focus;
  last_ = std::move(things);
  if (room) {  // iteration 16
    RoomView rv = room_view(f, cfg_);
    snap.scan = std::move(rv.scan);
    snap.corners = std::move(rv.corners);
    snap.doorways = std::move(rv.doorways);
    snap.walls = std::move(rv.walls);  // Quest 8
  }
  snap.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return snap;
}

// ---------------------------------------------------------------- the room (iteration 16)

RoomView room_view(const Frame& fr, const Config& cfg) {
  (void)cfg;
  RoomView out;
  if (fr.depth.empty() || fr.depth.type() != CV_32FC1) return out;
  const int W = fr.depth.cols, H = fr.depth.rows;
  Vec3 f, r, u;
  fr.cam.axes(f, r, u);
  const float fl = fr.cam.focal(W);
  // The scan: per column, the nearest surface between knee and head height
  // (what would hide a thing), as a point on the floor plane; and how high
  // that surface reaches. A wall reaches 2.3 m (Quest 8: the doorways'
  // height; nothing she can handle is that tall, and people are 1.75). It
  // was 1.6 m, and the user's twins and cool big silver box are 1.6 m cubes:
  // walls by height whenever their tops were in view, and a box face as a
  // wall made doorways with the wall at an angle beside it (the hot box's
  // face and the west wall's end) and with the other twin's face on the same
  // line, and corners pointing at her out of its own two faces: the headset
  // hall cut into eleven rooms in one night (the q12 run).
  const float kLow = 0.25f, kHigh = 1.8f, kWall = 2.3f;
  std::vector<float> near(static_cast<size_t>(W), 0.f), top(static_cast<size_t>(W), 0.f);
  std::vector<Vec3> at(static_cast<size_t>(W));
  std::vector<char> reaches_top(static_cast<size_t>(W), 0);
  for (int i = 0; i < W; ++i) {
    float best = 0.f;
    Vec3 bp;
    for (int j = 0; j < H; ++j) {
      const float d = fr.depth.at<float>(j, i);
      if (!(d > 0.f) || !std::isfinite(d)) continue;
      const Vec3 ray = f + r * ((static_cast<float>(i) + 0.5f - 0.5f * static_cast<float>(W)) / fl) -
                       u * ((static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(H)) / fl);
      const Vec3 p = fr.cam.pos + (fr.depth_is_range ? normalized(ray) : ray) * d;
      if (p.z < kLow || p.z > kHigh) continue;
      const float floor_d = std::hypot(p.x - fr.cam.pos.x, p.y - fr.cam.pos.y);
      if (best <= 0.f || floor_d < best) {
        best = floor_d;
        bp = p;
      }
    }
    near[static_cast<size_t>(i)] = best;
    at[static_cast<size_t>(i)] = bp;
    if (best <= 0.f) continue;
    // How high the surface at that range goes in this column.
    float hi = 0.f;
    for (int j = 0; j < H; ++j) {
      const float d = fr.depth.at<float>(j, i);
      if (!(d > 0.f) || !std::isfinite(d)) continue;
      const Vec3 ray = f + r * ((static_cast<float>(i) + 0.5f - 0.5f * static_cast<float>(W)) / fl) -
                       u * ((static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(H)) / fl);
      const Vec3 p = fr.cam.pos + (fr.depth_is_range ? normalized(ray) : ray) * d;
      const float floor_d = std::hypot(p.x - fr.cam.pos.x, p.y - fr.cam.pos.y);
      if (std::fabs(floor_d - best) > 0.25f + 0.03f * best) continue;
      hi = (std::max)(hi, p.z);
      if (j == 0) reaches_top[static_cast<size_t>(i)] = 1;
    }
    top[static_cast<size_t>(i)] = hi;
  }
  out.scan.fov = fr.cam.hfov;
  const float fl2 = std::hypot(f.x, f.y);
  out.scan.dx = fl2 > 1e-6f ? f.x / fl2 : 1.f;
  out.scan.dy = fl2 > 1e-6f ? f.y / fl2 : 0.f;
  out.scan.depth = near;
  // Runs: columns in a row whose points carry on in a straight line with no
  // jump in range. Each run has its two end points and whether it is a wall.
  struct Run {
    int a, b;  // columns, inclusive
    float x0, y0, x1, y1;
    bool wall;
  };
  std::vector<Run> runs;
  // Wall-high: the surface reaches 2.3 m. Maybe a wall: it runs off the top
  // of the view lower than that, so its height is unknown (the head aims 0.4
  // m above the floor at what she looks at, so anything near runs off the
  // top). A run of unknown height is a wall only when it is long (3 m: a box
  // face is 2 m at most) or runs off a side of the view (a wall seen close
  // up with the head down fills the view; a box face shows both its ends).
  auto is_wall = [&](int i) { return top[static_cast<size_t>(i)] >= kWall; };
  auto maybe_wall = [&](int i) { return reaches_top[static_cast<size_t>(i)] && top[static_cast<size_t>(i)] < kWall; };
  int i = 0;
  while (i < W) {
    if (near[static_cast<size_t>(i)] <= 0.f) {
      ++i;
      continue;
    }
    int j = i;
    // The run's line: through its first point and its fourth, fixed once
    // it has four; a point off that line, or a few points heading another
    // way, end the run (a corner); so does a jump in range (an edge).
    float lx = 0.f, ly = 0.f;
    bool line = false;
    while (j + 1 < W && near[static_cast<size_t>(j + 1)] > 0.f) {
      const Vec3& q = at[static_cast<size_t>(j + 1)];
      const float jump = std::fabs(near[static_cast<size_t>(j + 1)] - near[static_cast<size_t>(j)]);
      if (jump > 0.3f + 0.05f * near[static_cast<size_t>(j)]) break;
      const Vec3& s0 = at[static_cast<size_t>(i)];
      if (!line && j - i >= 3) {
        lx = at[static_cast<size_t>(j)].x - s0.x;
        ly = at[static_cast<size_t>(j)].y - s0.y;
        const float ll = std::hypot(lx, ly);
        if (ll > 0.2f) {
          lx /= ll;
          ly /= ll;
          line = true;
        }
      }
      if (line) {
        const float off = std::fabs((q.x - s0.x) * ly - (q.y - s0.y) * lx);
        if (off > 0.08f + 0.015f * near[static_cast<size_t>(j)]) break;
        if (j - i >= 5) {  // the last few points heading another way
          const Vec3& back = at[static_cast<size_t>(j - 3)];
          const float vx = q.x - back.x, vy = q.y - back.y, vl = std::hypot(vx, vy);
          if (vl > 0.3f && std::fabs(vx * lx + vy * ly) / vl < 0.87f) break;  // more than 30 degrees off the line
        }
      }
      ++j;
    }
    Run run{i, j, at[static_cast<size_t>(i)].x, at[static_cast<size_t>(i)].y, at[static_cast<size_t>(j)].x, at[static_cast<size_t>(j)].y, false};
    int walls = 0, maybe = 0;
    for (int k = i; k <= j; ++k) {
      walls += is_wall(k) ? 1 : 0;
      maybe += maybe_wall(k) ? 1 : 0;
    }
    const int cols = j - i + 1;
    const float len_run = std::hypot(run.x1 - run.x0, run.y1 - run.y0);
    run.wall = cols >= 4 && (walls * 3 >= cols * 2 || ((walls + maybe) * 3 >= cols * 2 && (len_run >= 3.f || i == 0 || j == W - 1)));
    runs.push_back(run);
    i = j + 1;
  }
  auto length = [](const Run& a) { return std::hypot(a.x1 - a.x0, a.y1 - a.y0); };
  // Corners: two wall runs that meet (no jump between them) at an angle.
  for (size_t k = 0; k + 1 < runs.size(); ++k) {
    const Run& a = runs[k];
    const Run& b = runs[k + 1];
    if (!a.wall || !b.wall || b.a != a.b + 1 || length(a) < 0.6f || length(b) < 0.6f) continue;
    const float jump = std::fabs(near[static_cast<size_t>(b.a)] - near[static_cast<size_t>(a.b)]);
    if (jump > 0.3f + 0.05f * near[static_cast<size_t>(a.b)]) continue;
    const float ax = a.x1 - a.x0, ay = a.y1 - a.y0, bx = b.x1 - b.x0, by = b.y1 - b.y0;
    const float cosang = (ax * bx + ay * by) / (std::hypot(ax, ay) * std::hypot(bx, by));
    if (cosang > 0.6f || cosang < -0.6f) continue;  // not an angle a corner makes (within about 53 degrees of a right angle)
    // The lines meet where?
    const float den = ax * by - ay * bx;
    if (std::fabs(den) < 1e-6f) continue;
    const float t = ((b.x0 - a.x0) * by - (b.y0 - a.y0) * bx) / den;
    Corner c;
    c.x = a.x0 + t * ax;
    c.y = a.y0 + t * ay;
    c.confidence = 0.8f;
    if (std::hypot(c.x - a.x1, c.y - a.y1) > 0.6f) continue;  // the meeting point is not where the runs end: not a corner in view
    // Pointing at her (Quest 4): she is outside the angle the two walls make
    // (each runs away from her from the corner), as the inner corner of a
    // room that goes round a corner is, seen from inside it.
    const float hx = fr.cam.pos.x - c.x, hy = fr.cam.pos.y - c.y;
    c.convex = hx * (a.x0 - c.x) + hy * (a.y0 - c.y) < 0.f && hx * (b.x1 - c.x) + hy * (b.y1 - c.y) < 0.f;
    out.corners.push_back(c);
  }
  // Doorways: a wall run, then columns that see past the wall's line (the
  // view goes on through the gap: something further, or nothing at all,
  // as when no wall stands beyond), and a wall run that carries the first
  // on along the same line. (16.1: a gap with nothing behind it made no run
  // at all, so the far wall run came next in the list and was taken for a
  // corner; the gap is judged by its columns now, not by the runs.)
  for (size_t k = 0; k < runs.size(); ++k) {
    const Run& a = runs[k];
    if (!a.wall || length(a) < 0.5f) continue;
    const float ax = a.x1 - a.x0, ay = a.y1 - a.y0, al = std::hypot(ax, ay);
    if (al < 1e-3f) continue;
    // Signed distance from the wall's line, positive on the camera's side.
    auto side = [&](float x, float y) { return ((x - a.x0) * ay - (y - a.y0) * ax) / al; };
    const float cam_side = side(fr.cam.pos.x, fr.cam.pos.y) >= 0.f ? 1.f : -1.f;
    auto past = [&](int c) {
      const size_t ci = static_cast<size_t>(c);
      return near[ci] <= 0.f || side(at[ci].x, at[ci].y) * cam_side < -0.4f;
    };
    // The other side of a gap: the same wall carried on along the line;
    // or (Quest 6: the doorway beside a corner, as the stair core's, which
    // has 0.4 m of wall past it and then the core's side wall) a short
    // stub of wall on the line, or a wall at an angle starting on the line
    // itself (the corner at the doorway's side).
    auto at_angle = [&](const Run& c) {
      const float cx = c.x1 - c.x0, cy = c.y1 - c.y0, cl = std::hypot(cx, cy);
      return c.wall && cl >= 0.5f && std::fabs((ax * cx + ay * cy) / (al * cl)) <= 0.6f;
    };
    // A stub: a few columns of wall on the line (shorter than a wall run
    // needs), wall-high: the wall's end beside the doorway, whatever comes
    // after it (a corner, or the wall's free end).
    auto stub = [&](const Run& c) {
      if (c.b - c.a < 1 || length(c) < 0.15f || length(c) >= 0.5f) return false;
      int high = 0;
      for (int q = c.a; q <= c.b; ++q) high += is_wall(q) ? 1 : 0;
      return high * 3 >= (c.b - c.a + 1) * 2 && std::fabs(side(c.x0, c.y0)) <= 0.4f && std::fabs(side(c.x1, c.y1)) <= 0.4f;
    };
    auto add_door = [&](float x0, float y0, float x1, float y1) {
      const float gap = std::hypot(x1 - x0, y1 - y0);
      if (gap < 0.5f || gap > 3.f) return false;
      Doorway d;
      d.x0 = x0;
      d.y0 = y0;
      d.x1 = x1;
      d.y1 = y1;
      out.doorways.push_back(d);
      return true;
    };
    for (size_t m = k + 1; m < runs.size(); ++m) {
      const Run& b = runs[m];
      if (past(b.a)) continue;  // seen through the gap: carry on to what ends it
      if (b.a <= a.b + 1) break;  // nothing between the runs: a corner or a thing, not a gap
      bool through = true;
      for (int c = a.b + 1; c < b.a && through; ++c) through = past(c);
      if (!through) break;  // something at the wall's range in the gap: no doorway in view
      const bool on_line = std::fabs(side(b.x0, b.y0)) <= 0.4f;
      if (stub(b)) {
        add_door(a.x1, a.y1, b.x0, b.y0);  // the wall's last stub before a corner or its end
        break;
      }
      if (on_line && at_angle(b)) {
        add_door(a.x1, a.y1, b.x0, b.y0);  // the corner at the doorway's side
        break;
      }
      if (!b.wall || length(b) < 0.5f) break;  // what ends the gap is not a wall
      const float bx = b.x1 - b.x0, by = b.y1 - b.y0;
      const float cosang = (ax * bx + ay * by) / (al * std::hypot(bx, by));
      if (cosang < 0.94f) break;  // not the same wall carried on
      if (!on_line) break;  // b's start is not on a's line
      add_door(a.x1, a.y1, b.x0, b.y0);
      break;
    }
    // The same the other way (Quest 6): the stub or the corner on the
    // near side of the gap, this wall on the far side. (Two walls along the
    // line are found from the nearer, above.)
    for (size_t m = k; m-- > 0;) {
      const Run& b = runs[m];
      if (past(b.b)) continue;
      if (b.b + 1 >= a.a) break;
      bool through = true;
      for (int c = b.b + 1; c < a.a && through; ++c) through = past(c);
      if (!through) break;
      const bool on_line = std::fabs(side(b.x1, b.y1)) <= 0.4f;
      if (stub(b)) {
        add_door(b.x1, b.y1, a.x0, a.y0);
        break;
      }
      if (on_line && at_angle(b)) {
        add_door(b.x1, b.y1, a.x0, a.y0);
        break;
      }
      break;
    }
  }
  // The wall runs (Quest 8, the user's baseboard rule), each with what ends
  // it: the view's side or nothing seen there (view); a doorway's edge read
  // above (opening); a nearer surface, or one at the same range that is no
  // wall, cutting it off (thing: something standing in front of the wall;
  // behind, when the nearer surface is wall-high: it goes on behind that
  // wall); another wall meeting it with no jump (corner); a jump to further
  // off that no doorway explains (free: the wall's end, the room going round
  // a corner).
  auto jump_at = [&](int c, int d) {
    return std::fabs(near[static_cast<size_t>(c)] - near[static_cast<size_t>(d)]) > 0.3f + 0.05f * near[static_cast<size_t>(d)];
  };
  auto door_edge_at = [&](float x, float y) {
    for (const auto& d : out.doorways)
      if (std::hypot(d.x0 - x, d.y0 - y) <= 0.3f || std::hypot(d.x1 - x, d.y1 - y) <= 0.3f) return true;
    return false;
  };
  for (size_t k = 0; k < runs.size(); ++k) {
    const Run& a = runs[k];
    if (!a.wall || length(a) < 0.3f) continue;
    WallRun w;
    w.x0 = a.x0;
    w.y0 = a.y0;
    w.x1 = a.x1;
    w.y1 = a.y1;
    auto end_of = [&](int end, int past_col, float ex, float ey, const Run* neighbour) {
      if (past_col < 0 || past_col >= W) return WallRun::View;
      const size_t pc = static_cast<size_t>(past_col);
      if (near[pc] <= 0.f) return door_edge_at(ex, ey) ? WallRun::Opening : WallRun::View;
      if (near[pc] < near[static_cast<size_t>(end)] && jump_at(past_col, end)) return is_wall(past_col) || maybe_wall(past_col) ? WallRun::Behind : WallRun::Thing;
      if (jump_at(past_col, end)) return door_edge_at(ex, ey) ? WallRun::Opening : WallRun::Free;
      // No jump: the run next to it.
      if (neighbour != nullptr && neighbour->wall) return WallRun::Corner;
      return WallRun::Thing;
    };
    w.end0 = end_of(a.a, a.a - 1, a.x0, a.y0, k > 0 && runs[k - 1].b == a.a - 1 ? &runs[k - 1] : nullptr);
    w.end1 = end_of(a.b, a.b + 1, a.x1, a.y1, k + 1 < runs.size() && runs[k + 1].a == a.b + 1 ? &runs[k + 1] : nullptr);
    out.walls.push_back(w);
  }
  return out;
}

}  // namespace eyes
}  // namespace tifa
