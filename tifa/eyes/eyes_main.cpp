// tifa_eyes (iteration 10): Tifa's eyes as a program of their own, so the
// mind stays free of dependencies and a robot runs the same program on its
// depth camera. The body connects, sends frames (colour, depth, a heat
// view, where the camera is and where she wants to look) and gets back
// what is in view, as sightings in the mind's format: everything loosely,
// the thing in focus thoroughly. The body then hands them to the mind
// (Unity adds the tags the eyes cannot see yet: a person's state, age and
// sex, which thing is the dock). bridge/PROTOCOL.md has the wire.
//
//   tifa_eyes [--port 7778] [--models DIR] [--yunet FILE] [--sface FILE]
//             [--gallery faces.json] [--quiet]
//
// --models DIR is where face_detection_yunet_2023mar.onnx and
// face_recognition_sface_2021dec.onnx are (opencv_zoo); --yunet and --sface
// name them one by one. Without them she sees no faces. --gallery keeps the
// faces she has seen between sessions (read at start, written when the body
// hangs up and on {"cmd":"save"}), so a face she knew is still that person.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "server.h"

int main(int argc, char** argv) {
  int port = 7778;
  std::string models, yunet, sface;
  tifa::eyes::ServeOptions opt;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--models") == 0 && i + 1 < argc) models = argv[++i];
    else if (std::strcmp(argv[i], "--yunet") == 0 && i + 1 < argc) yunet = argv[++i];
    else if (std::strcmp(argv[i], "--sface") == 0 && i + 1 < argc) sface = argv[++i];
    else if (std::strcmp(argv[i], "--gallery") == 0 && i + 1 < argc) opt.gallery = argv[++i];
    else if (std::strcmp(argv[i], "--quiet") == 0) opt.quiet = true;
    else {
      std::printf("usage: tifa_eyes [--port 7778] [--models DIR] [--yunet FILE] [--sface FILE] [--gallery faces.json] [--quiet]\n");
      return std::strcmp(argv[i], "--help") == 0 ? 0 : 2;
    }
  }
  if (!models.empty()) {
    if (yunet.empty()) yunet = models + "/face_detection_yunet_2023mar.onnx";
    if (sface.empty()) sface = models + "/face_recognition_sface_2021dec.onnx";
  }
  tifa::eyes::Config cfg;
  cfg.yunet_model = yunet;
  cfg.sface_model = sface;
  tifa::eyes::Eyes eyes(cfg);
  std::string err;
  if (yunet.empty() && sface.empty()) {
    std::printf("tifa_eyes: no face models (--models DIR): she will see no faces\n");
  } else if (!eyes.load_faces(err)) {
    std::printf("tifa_eyes: %s: she will see no faces\n", err.c_str());
  } else {
    std::printf("tifa_eyes: faces on (YuNet finds them, SFace tells them apart)\n");
  }
  if (!opt.gallery.empty()) {
    if (eyes.faces().load(opt.gallery, err))
      std::printf("tifa_eyes: knows %zu faces from %s\n", eyes.faces().gallery().size(), opt.gallery.c_str());
    else
      std::printf("tifa_eyes: no faces known yet (%s); they will be kept in %s\n", err.c_str(), opt.gallery.c_str());
  }
  if (!tifa::eyes::net_start(err)) {
    std::fprintf(stderr, "tifa_eyes: %s\n", err.c_str());
    return 1;
  }
  int bound = 0;
  const tifa::eyes::sock_t ls = tifa::eyes::listen_on(port, bound, err);
  if (ls == tifa::eyes::kNoSocket) {
    std::fprintf(stderr, "tifa_eyes: %s\n", err.c_str());
    return 1;
  }
  std::printf("tifa_eyes: listening on port %d; waiting for a body (Unity's TifaEyes)\n", bound);
  std::fflush(stdout);
  for (;;) {
    const tifa::eyes::sock_t s = tifa::eyes::accept_one(ls);
    if (s == tifa::eyes::kNoSocket) continue;
    std::printf("tifa_eyes: a body connected\n");
    std::fflush(stdout);
    const std::int64_t frames = tifa::eyes::serve(s, eyes, opt);
    tifa::eyes::close_socket(s);
    std::printf("tifa_eyes: the body hung up after %lld frames\n", static_cast<long long>(frames));
    std::fflush(stdout);
  }
}
