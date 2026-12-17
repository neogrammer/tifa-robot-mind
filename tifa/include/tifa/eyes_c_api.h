// Her eyes as a library (Tifa on the Quest, phase 2): the tifa_eyes
// program's wire without the socket, behind a C API a Unity app (or anything
// else) can call in process, so the eyes run on the headset with the mind.
// One handle is one pair of eyes, created from the program's options as JSON:
//
//   {"models": "/path/to/models", "yunet": "/path/face_detection_yunet_2023mar.onnx",
//    "sface": "/path/face_recognition_sface_2021dec.onnx", "gallery": "/path/faces.json"}
//
// Every key is optional: "models" is a folder holding both face models
// (under their usual names); without them she sees no faces, and the rest
// of the eyes work as ever. "gallery" is where the faces she has learned
// are kept between runs (loaded at create, saved by the "save" command and
// at destroy).
//
// A frame is what a body sends the program (bridge/PROTOCOL.md, "The eyes'
// wire"): the header line, and then the colour, depth and heat bytes the
// header describes, handed over here by pointer. The answer is the
// program's answer line: the sightings in the mind's own format, the room's
// scan, corners and doorways. Control lines ({"cmd":"ping"}, {"cmd":"save"},
// {"cmd":"faces"}) go through tifa_eyes_command.
//
// Strings the functions return belong to the handle and stay valid until
// the next call on that handle; copy them if you keep them. Thread-naive:
// call it from one thread.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(TIFA_EYES_NATIVE_BUILD)
#define TIFA_EYES_API __declspec(dllexport)
#else
#define TIFA_EYES_API __declspec(dllimport)
#endif
#else
#define TIFA_EYES_API __attribute__((visibility("default")))
#endif

typedef struct tifa_eyes tifa_eyes;

// The library's version: the iteration it was built from.
TIFA_EYES_API const char* tifa_eyes_version(void);

// Open the eyes. NULL on a bad option, with the reason in tifa_eyes_last_error.
TIFA_EYES_API tifa_eyes* tifa_eyes_create(const char* options_json);
TIFA_EYES_API const char* tifa_eyes_last_error(void);

// What the program would have printed at start (faces on or not, the
// gallery), once; empty after.
TIFA_EYES_API const char* tifa_eyes_take_log(tifa_eyes* h);

// One frame: the header line and its pictures' bytes (each as many as the
// header says). The answer line, or {"error": "..."} when the frame cannot
// be read.
TIFA_EYES_API const char* tifa_eyes_see(tifa_eyes* h, const char* header_line, const void* color, size_t color_bytes,
                                        const void* depth, size_t depth_bytes, const void* heat, size_t heat_bytes);

// A control line ({"cmd":"ping"} and the rest): its answer line.
TIFA_EYES_API const char* tifa_eyes_command(tifa_eyes* h, const char* line);

// Close the eyes (the faces she learned are saved to the gallery, if one was given).
TIFA_EYES_API void tifa_eyes_destroy(tifa_eyes* h);

#ifdef __cplusplus
}
#endif
