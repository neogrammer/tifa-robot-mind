// tifa_eyes (iteration 10): the test renderer. Plain ray casting with
// Lambert shading from a light above and some ambient light, so colours
// darken on the side away from the light as they do under Unity's lights.
#include "synth.h"

#include <algorithm>
#include <cmath>

namespace tifa {
namespace eyes {
namespace synth {

namespace {

constexpr float kPi = 3.14159265358979f;

struct Hit {
  float t = 1e30f;
  Vec3 n{0.f, 0.f, 1.f};
  int shape = -1;  // -1 floor or wall
  cv::Vec3b bgr{0, 0, 0};
  float temperature = 0.3f;
  bool face = false;
  float fu = 0.f, fv = 0.f;  // where on the face texture
};

Vec3 rotz(Vec3 v, float deg) {
  const float a = deg * kPi / 180.f, c = std::cos(a), s = std::sin(a);
  return {c * v.x - s * v.y, s * v.x + c * v.y, v.z};
}

// A ray from o along unit d against one shape: the nearest hit in front.
bool hit_shape(const Shape& sh, Vec3 o, Vec3 d, float& t, Vec3& n, bool& on_face, float& fu, float& fv) {
  on_face = false;
  if (sh.kind == Shape::Ball) {
    const float r = 0.5f * sh.w;
    const Vec3 c{sh.x, sh.y, r};
    const Vec3 oc = o - c;
    const float b = dot(oc, d), cc = dot(oc, oc) - r * r, disc = b * b - cc;
    if (disc < 0.f) return false;
    float tt = -b - std::sqrt(disc);
    if (tt < 1e-4f) tt = -b + std::sqrt(disc);
    if (tt < 1e-4f) return false;
    t = tt;
    n = normalized((o + d * tt) - c);
    return true;
  }
  if (sh.kind == Shape::Pillar) {
    const float r = 0.5f * sh.w;
    float best = 1e30f;
    Vec3 bn;
    // The side: x^2 + y^2 = r^2 about its axis.
    const float ox = o.x - sh.x, oy = o.y - sh.y;
    const float a = d.x * d.x + d.y * d.y, b = 2.f * (ox * d.x + oy * d.y), c = ox * ox + oy * oy - r * r;
    if (a > 1e-9f) {
      const float disc = b * b - 4.f * a * c;
      if (disc >= 0.f) {
        const float sq = std::sqrt(disc);
        for (float tt : {(-b - sq) / (2.f * a), (-b + sq) / (2.f * a)}) {
          if (tt < 1e-4f) continue;
          const float z = o.z + d.z * tt;
          if (z < 0.f || z > sh.h) continue;
          if (tt < best) {
            best = tt;
            bn = normalized(Vec3{ox + d.x * tt, oy + d.y * tt, 0.f});
          }
          break;
        }
      }
    }
    // The top.
    if (std::fabs(d.z) > 1e-9f) {
      const float tt = (sh.h - o.z) / d.z;
      if (tt > 1e-4f && tt < best) {
        const float px = ox + d.x * tt, py = oy + d.y * tt;
        if (px * px + py * py <= r * r) {
          best = tt;
          bn = {0.f, 0.f, 1.f};
        }
      }
    }
    if (best >= 1e30f) return false;
    t = best;
    n = bn;
    // A face, wrapped round the front near the top: 80 degrees wide, 28 cm tall.
    if (!sh.face.empty() && bn.z == 0.f) {
      const float z = o.z + d.z * best;
      float ang = std::atan2(bn.y, bn.x) * 180.f / kPi - sh.yaw;
      while (ang > 180.f) ang -= 360.f;
      while (ang < -180.f) ang += 360.f;
      const float top = sh.h - 0.04f, bottom = sh.h - 0.32f;
      if (z <= top && z >= bottom && std::fabs(ang) <= 40.f) {
        on_face = true;
        fu = 0.5f + ang / 80.f;  // what the viewer sees on the right is the picture's right
        fv = (top - z) / (top - bottom);
      }
    }
    return true;
  }
  // A box or a plate: in its own frame, a slab test.
  const Vec3 c{sh.x, sh.y, 0.5f * sh.h};
  const Vec3 lo = rotz(o - c, -sh.yaw), ld = rotz(d, -sh.yaw);
  const float half[3] = {0.5f * sh.w, 0.5f * sh.d, 0.5f * sh.h};
  const float ov[3] = {lo.x, lo.y, lo.z}, dv[3] = {ld.x, ld.y, ld.z};
  float t0 = -1e30f, t1 = 1e30f;
  int axis = -1;
  float sign = 1.f;
  for (int k = 0; k < 3; ++k) {
    if (std::fabs(dv[k]) < 1e-9f) {
      if (ov[k] < -half[k] || ov[k] > half[k]) return false;
      continue;
    }
    float ta = (-half[k] - ov[k]) / dv[k], tb = (half[k] - ov[k]) / dv[k];
    float s = -1.f;
    if (ta > tb) {
      std::swap(ta, tb);
      s = 1.f;
    }
    if (ta > t0) {
      t0 = ta;
      axis = k;
      sign = s;
    }
    t1 = (std::min)(t1, tb);
    if (t0 > t1) return false;
  }
  if (t1 < 1e-4f || axis < 0) return false;
  t = t0 > 1e-4f ? t0 : t1;
  Vec3 ln{0.f, 0.f, 0.f};
  if (axis == 0) ln.x = sign;
  if (axis == 1) ln.y = sign;
  if (axis == 2) ln.z = sign;
  n = rotz(ln, sh.yaw);
  return true;
}

Hit cast(const Scene& s, Vec3 o, Vec3 d) {
  Hit h;
  for (size_t i = 0; i < s.shapes.size(); ++i) {
    float t = 0.f, fu = 0.f, fv = 0.f;
    Vec3 n;
    bool face = false;
    if (hit_shape(s.shapes[i], o, d, t, n, face, fu, fv) && t < h.t) {
      h.t = t;
      h.n = n;
      h.shape = static_cast<int>(i);
      h.bgr = s.shapes[i].bgr;
      h.temperature = s.shapes[i].temperature;
      h.face = face;
      h.fu = fu;
      h.fv = fv;
    }
  }
  // The floor, then the walls of the room.
  if (d.z < -1e-6f) {
    const float t = -o.z / d.z;
    const Vec3 p = o + d * t;
    if (t < h.t && p.x >= s.x0 && p.x <= s.x1 && p.y >= s.y0 && p.y <= s.y1) {
      h.t = t;
      h.n = {0.f, 0.f, 1.f};
      h.shape = -1;
      h.bgr = s.floor_bgr;
      h.temperature = s.room_temperature;
      h.face = false;
    }
  }
  if (s.walls) {
    const float xs[2] = {s.x0, s.x1}, ys[2] = {s.y0, s.y1};
    for (int k = 0; k < 2; ++k) {
      if (std::fabs(d.x) > 1e-9f) {
        const float t = (xs[k] - o.x) / d.x;
        const Vec3 p = o + d * t;
        if (t > 1e-4f && t < h.t && p.z >= 0.f && p.z <= s.wall_h && p.y >= s.y0 && p.y <= s.y1) {
          h.t = t;
          h.n = {k == 0 ? 1.f : -1.f, 0.f, 0.f};
          h.shape = -1;
          h.bgr = s.wall_bgr;
          h.temperature = s.room_temperature;
          h.face = false;
        }
      }
      if (std::fabs(d.y) > 1e-9f) {
        const float t = (ys[k] - o.y) / d.y;
        const Vec3 p = o + d * t;
        if (t > 1e-4f && t < h.t && p.z >= 0.f && p.z <= s.wall_h && p.x >= s.x0 && p.x <= s.x1) {
          h.t = t;
          h.n = {0.f, k == 0 ? 1.f : -1.f, 0.f};
          h.shape = -1;
          h.bgr = s.wall_bgr;
          h.temperature = s.room_temperature;
          h.face = false;
        }
      }
    }
  }
  // Inner walls with a doorway (iteration 16), with or without the outer
  // walls (16.1: a scene of one inner wall and nothing beyond the gap, as
  // the user's Unity room is).
  for (const auto& w : s.inner) {
    if (std::fabs(d.x) <= 1e-9f) continue;
    const float t = (w.x - o.x) / d.x;
    const Vec3 p = o + d * t;
    if (t > 1e-4f && t < h.t && p.z >= 0.f && p.z <= s.wall_h && p.y >= s.y0 && p.y <= s.y1 && (p.y < w.door_y0 || p.y > w.door_y1)) {
      h.t = t;
      h.n = {o.x < w.x ? -1.f : 1.f, 0.f, 0.f};
      h.shape = -1;
      h.bgr = s.wall_bgr;
      h.temperature = s.room_temperature;
      h.face = false;
    }
  }
  return h;
}

}  // namespace

Picture render(const Scene& scene, const Camera& cam, cv::Size color_size, cv::Size depth_size) {
  Picture pic;
  const Vec3 light = normalized(Vec3{0.3f, 0.5f, 1.f});
  pic.color = cv::Mat(color_size, CV_8UC3, cv::Scalar(0, 0, 0));
  for (int j = 0; j < color_size.height; ++j)
    for (int i = 0; i < color_size.width; ++i) {
      const Vec3 d = normalized(cam.ray(static_cast<float>(i) + 0.5f, static_cast<float>(j) + 0.5f, color_size.width, color_size.height));
      const Hit h = cast(scene, cam.pos, d);
      if (h.t >= 1e30f) continue;
      const float lambert = (std::max)(0.f, dot(h.n, light));
      cv::Vec3b c = h.bgr;
      float shade = 0.6f + 0.4f * lambert;  // a bright room: ambient light, and a light from above
      if (h.face) {
        const cv::Mat& tex = scene.shapes[static_cast<size_t>(h.shape)].face;
        const int tu = (std::min)(tex.cols - 1, (std::max)(0, static_cast<int>(h.fu * static_cast<float>(tex.cols))));
        const int tv = (std::min)(tex.rows - 1, (std::max)(0, static_cast<int>(h.fv * static_cast<float>(tex.rows))));
        c = tex.at<cv::Vec3b>(tv, tu);
        shade = 0.85f + 0.15f * lambert;  // a face is lit softly, so it can be made out
      }
      for (int k = 0; k < 3; ++k) c[k] = cv::saturate_cast<uchar>(static_cast<float>(c[k]) * shade);
      pic.color.at<cv::Vec3b>(j, i) = c;
    }
  pic.depth = cv::Mat(depth_size, CV_32FC1, cv::Scalar(0.f));
  pic.heat = cv::Mat(depth_size, CV_32FC1, cv::Scalar(scene.room_temperature));
  for (int j = 0; j < depth_size.height; ++j)
    for (int i = 0; i < depth_size.width; ++i) {
      const Vec3 d = normalized(cam.ray(static_cast<float>(i) + 0.5f, static_cast<float>(j) + 0.5f, depth_size.width, depth_size.height));
      const Hit h = cast(scene, cam.pos, d);
      if (h.t >= 1e30f) continue;
      pic.depth.at<float>(j, i) = h.t;
      pic.heat.at<float>(j, i) = h.temperature;
    }
  return pic;
}

Frame frame_of(const Scene& scene, const Camera& cam, bool look, float look_x, float look_y, cv::Size color_size, cv::Size depth_size) {
  const Picture pic = render(scene, cam, color_size, depth_size);
  Frame f;
  f.cam = cam;
  f.color = pic.color;
  f.depth = pic.depth;
  f.heat = pic.heat;
  f.depth_is_range = true;
  f.has_look = look;
  f.look_x = look_x;
  f.look_y = look_y;
  if (scene.walls) {
    f.extent.known = true;
    f.extent.xmin = scene.x0;
    f.extent.xmax = scene.x1;
    f.extent.ymin = scene.y0;
    f.extent.ymax = scene.y1;
  }
  return f;
}

}  // namespace synth
}  // namespace eyes
}  // namespace tifa
