// Her eyes' matcher inside her own head, as part of the advisor's library (25 November 2026; item 4 of the user's
// list of 23 November): advisor/look.h behind a C API, in libtifa_advisor_native.so (tifa_advisor_native.dll), which
// the app already has. Until now a picture her eyes kept went to the matcher on the Raspberry Pi 5 through that
// library (a second advisor at the matcher's port); this is the same matcher run where she is, so her first guess
// by look works anywhere, with the Pi out of reach. No change to her mind: a look goes into an observation as it
// did.
//
// One matcher a process. Open it once, from options as JSON:
//
//   {"model": "/path/vision_model.onnx", "names": "/path/names.txt", "vectors": "/path/names.npy",
//    "runtime": "", "threads": 2}
//
// "model" is the picture half of the Pi's model, "names" her names, one a line, "vectors" their vectors as the Pi
// worked them out (numpy's file). "runtime" names the onnxruntime library to open (empty: libonnxruntime.so, which
// the app ships with her voice; onnxruntime.dll on Windows); "threads" is how many it may use for a look (2, as the
// Pi's). An unknown key is refused. Opening takes a second or two (the model is read): call it off the main thread.
//
// A look takes a picture as pixels (3 or 4 bytes each: red, green, blue and anything; the rows top first, or bottom
// first as Unity's textures have them) and answers as the Pi's matcher does:
//
//   {"name": "chair", "sure": 0.83, "top": [["chair", 0.83], ["stool", 0.11], ["sofa", 0.02]], "ms": 412.0}
//
// "sure" is the name's share of the vote among her names. One look at a time: a second caller waits. Any thread
// may ask. A string that comes back belongs to the library and stays good until the same thread's next call.
#pragma once

#include "tifa/advisor_c_api.h"

#ifdef __cplusplus
extern "C" {
#endif

// 1 when the matcher is open and has looked at a blank picture; 0 with the reason in tifa_advisor_look_error().
TIFA_ADVISOR_API int tifa_advisor_look_open(const char* options_json);
TIFA_ADVISOR_API const char* tifa_advisor_look_error(void);
// A look at a picture. Empty when it could not be made (the reason in tifa_advisor_look_error()).
TIFA_ADVISOR_API const char* tifa_advisor_look_match(const unsigned char* pixels, int width, int height, int channels, int bottom_up);
// {"ready": true, "names": 67, "runtime": "1.17.1", "looks": 12}
TIFA_ADVISOR_API const char* tifa_advisor_look_status(void);
TIFA_ADVISOR_API void tifa_advisor_look_close(void);

#ifdef __cplusplus
}
#endif
