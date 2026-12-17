// Tifa as a library (Tifa on the Quest, phase 1): the bridge's line protocol
// without the socket, behind a C API a Unity app (or anything else) can call
// in process. One handle is one Tifa, created from the same options the
// tifa_bridge program takes, given as JSON:
//
//   {"memory": "/path/tifa-memory.json", "web": "/path/web-sample.json",
//    "worldview": "/path/worldview.json", "seed": 1, "type": "INTP",
//    "threat": 0.5, "mood_ticks": 4500, "belief": "...", "lifestyle": "...",
//    "no_drift": false, "no_worldview": false, "name_only": false,
//    "speak_on_reply": true}
//
// Every key is optional. "speak_on_reply" puts each line she would have sent
// to the voice program on the reply instead ("speak", "loud"), for the world
// to say. Strings the functions return belong to the handle and stay valid
// until the next call on that handle; copy them if you keep them.
//
// The library is thread-naive, as the mind is: call it from one thread.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(TIFA_NATIVE_BUILD)
#define TIFA_API __declspec(dllexport)
#else
#define TIFA_API __declspec(dllimport)
#endif
#else
#define TIFA_API __attribute__((visibility("default")))
#endif

typedef struct tifa_bridge tifa_bridge;

// The library's version: the iteration it was built from.
TIFA_API const char* tifa_bridge_version(void);

// Creates her from the options (JSON, above). On a bad option returns NULL
// and tifa_bridge_last_error() says what was wrong.
TIFA_API tifa_bridge* tifa_bridge_create(const char* options_json);
TIFA_API const char* tifa_bridge_last_error(void);
// Quest 29: the needs she knows, by their words, as a JSON array of strings (for the understanding server).
TIFA_API const char* tifa_need_words_json(void);
// Quest 29: the phrases she knows, as a JSON array of strings (the understanding server's other list).
TIFA_API const char* tifa_phrases_json(void);
// q45c: the needs she knows with a few of the ways each is said, as a JSON array of {"need": "for sitting on",
// "says": ["sit", "sit down", "a seat"]} (the understanding server's card lists them so).
TIFA_API const char* tifa_need_cues_json(void);

// One line from the world, one line back, exactly the wire's: an observation
// gets her intent (with feelings, mood, causes, "journal" lines since the
// last reply, and "speak" when she says something); a {"cmd": ...} line
// gets its reply ("say", "journal", "state", "worldview", "save", "sleep",
// and "console" with "words" for the typed commands' text).
TIFA_API const char* tifa_bridge_exchange(tifa_bridge* h, const char* line);

// The typed commands of the bridge's window, answered as text: say, journal,
// memory, sources, state, worldview, save, sleep, help.
TIFA_API const char* tifa_bridge_console(tifa_bridge* h, const char* words);

// What the bridge program would have printed since the last call (start-up
// notes, saves, the ears' notes), one line per '\n'. Empty when nothing.
TIFA_API const char* tifa_bridge_take_log(tifa_bridge* h);

// Writes the memory file now (when the options named one). why is for the
// log, e.g. "app paused".
TIFA_API void tifa_bridge_save(tifa_bridge* h, const char* why);

// Saves (as when the world disconnects) and frees her.
TIFA_API void tifa_bridge_destroy(tifa_bridge* h);

#ifdef __cplusplus
}
#endif
