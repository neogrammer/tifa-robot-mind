// Her ears as a library (Tifa on the Quest 5): the tifa_ears program's
// wire without the socket, behind a C API a Unity app (or anything else) can
// call in process, so the ears run on the headset with the mind and the
// eyes. The same two recognizers listen (Vosk with her grammar, checked by
// Vosk with the whole language, over one model loaded once), the same name
// rules and the same calibration table apply (ears/hearing.h), and the same
// answer comes back. One handle is one pair of ears, created from options as
// JSON:
//
//   {"model": "/path/to/vosk-model-small-en-us-0.15",
//    "calibration": "/path/to/tifa-ears-calibration.json", "check": true}
//
// Every key is optional. Without "model" the ears hear only words given in
// writing ({"cmd":"say"}), as the program does without Vosk. "calibration"
// is the table (iteration 15); without it, tifa-ears-calibration.json in the
// model folder is read when it is there. "check": false listens with her
// grammar alone (the program's --no-check).
//
// Sound is pushed as it comes from a microphone, at whatever rate it comes
// (brought to 16 kHz here), and heard on a thread of the ears' own, a tenth
// of a second at a time as the program hears it: pushing returns at once.
// What was heard is asked for with the program's own lines through
// tifa_ears_command ({"cmd":"heard"}, "status", "grammar", "say", "ping"),
// and the answers are the program's (bridge/PROTOCOL.md, the ears' lines).
//
// Her own voice: a microphone beside her speaker hears what she says. Tell
// the ears when she starts saying a line (tifa_ears_self with its words) and
// when she has stopped (tifa_ears_self with NULL): whatever they hear while
// she speaks, and for 0.6 seconds after, is let go as her own voice,
// noises too, but for a stop that is not in her own words (a stop not meant
// costs nothing, a stop missed could). A word given in writing is never her
// own voice.
//
// Strings the functions return belong to the handle and stay valid until
// the next call on that handle that returns one; copy them if you keep them.
// Push and self may be called from one thread and command and take_log from
// another (the app's audio and main threads, say); settle waits for the
// ears' thread.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(TIFA_EARS_NATIVE_BUILD)
#define TIFA_EARS_API __declspec(dllexport)
#else
#define TIFA_EARS_API __declspec(dllimport)
#endif
#else
#define TIFA_EARS_API __attribute__((visibility("default")))
#endif

typedef struct tifa_ears tifa_ears;

// The library's version: the delivery it was built from.
TIFA_EARS_API const char* tifa_ears_version(void);

// 1 when Vosk is built in (the ears can listen), 0 when they can only take
// words given in writing.
TIFA_EARS_API int tifa_ears_has_vosk(void);

// Open the ears. NULL on a bad option or a model that cannot be loaded, with
// the reason in tifa_ears_last_error. Loading the model takes a moment (a
// second or two on the headset): call it off the app's main thread.
TIFA_EARS_API tifa_ears* tifa_ears_create(const char* options_json);
TIFA_EARS_API const char* tifa_ears_last_error(void);

// What the program would have printed (the model, the table, and since then
// each phrase let go as her own voice), a line each; empty when there is
// nothing new.
TIFA_EARS_API const char* tifa_ears_take_log(tifa_ears* h);

// Sound as it comes: n samples of one channel at `rate` samples a second,
// floats from -1 to 1 (as a Unity AudioClip holds them) or 16-bit. Returns at
// once.
TIFA_EARS_API void tifa_ears_push(tifa_ears* h, const float* samples, int n, int rate);
TIFA_EARS_API void tifa_ears_push_s16(tifa_ears* h, const short* samples, int n, int rate);

// She starts saying `words` now (a new line ends the one before), or, with
// NULL or "", she has stopped.
TIFA_EARS_API void tifa_ears_self(tifa_ears* h, const char* words);

// Wait until everything pushed has been heard. With `end` the sound is over:
// whatever is pending is a phrase (the program's end of a file).
TIFA_EARS_API void tifa_ears_settle(tifa_ears* h, int end);

// A request line ({"cmd":"heard"} and the rest): its answer line.
TIFA_EARS_API const char* tifa_ears_command(tifa_ears* h, const char* line);

// Close the ears (their thread stops; what is still unheard is dropped).
TIFA_EARS_API void tifa_ears_destroy(tifa_ears* h);

#ifdef __cplusplus
}
#endif
