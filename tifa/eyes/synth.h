// tifa_eyes (iteration 10): a small ray-cast renderer, so the eyes can be
// tested without Unity: a room of balls, boxes, upright pillars (people) and
// flat plates (a dock), seen through a camera, as colour, depth (distance
// along each ray, as Unity's raycasts give it) and a heat view. A pillar can
// wear a face (a photo wrapped round its front, near the top).
#pragma once

#include <vector>

#include <opencv2/core.hpp>

#include "vision.h"

namespace tifa {
namespace eyes {
namespace synth {

struct Shape {
  enum Kind { Ball, Box, Pillar, Plate };
  Kind kind = Box;
  float x = 0.f, y = 0.f;  // its centre on the floor
  // A box or plate: width (along its own x), depth and height. A ball: w is
  // its diameter. A pillar: w is its diameter, h its height.
  float w = 0.5f, d = 0.5f, h = 0.5f;
  float yaw = 0.f;  // degrees: which way it is turned (a pillar's face looks along it)
  cv::Vec3b bgr{128, 128, 128};
  float temperature = 0.3f;  // her scale: 0.3 the room, 0.95 a hot stove
  cv::Mat face;              // BGR; a pillar wears it
};

// An inner wall across the room at x, from y0 to y1 of the room, with a
// doorway from door_y0 to door_y1 (iteration 16).
struct InnerWall {
  float x = 5.f;
  float door_y0 = 4.f, door_y1 = 6.f;
};

struct Scene {
  std::vector<Shape> shapes;
  bool walls = true;
  float x0 = 0.f, x1 = 10.f, y0 = 0.f, y1 = 10.f, wall_h = 2.5f;
  std::vector<InnerWall> inner;  // iteration 16
  cv::Vec3b floor_bgr{80, 85, 90}, wall_bgr{190, 195, 200};
  float room_temperature = 0.3f;
};

struct Picture {
  cv::Mat color;  // CV_8UC3 BGR
  cv::Mat depth;  // CV_32FC1, range in metres, 0 where nothing was hit
  cv::Mat heat;   // CV_32FC1, 0..1
};

Picture render(const Scene& scene, const Camera& cam, cv::Size color_size = cv::Size(640, 480), cv::Size depth_size = cv::Size(160, 120));

// A whole frame for the eyes: rendered from cam, looking at (look_x, look_y)
// if look is set.
Frame frame_of(const Scene& scene, const Camera& cam, bool look = false, float look_x = 0.f, float look_y = 0.f,
               cv::Size color_size = cv::Size(640, 480), cv::Size depth_size = cv::Size(160, 120));

}  // namespace synth
}  // namespace eyes
}  // namespace tifa
