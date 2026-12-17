// Her advisor as a library (the world model, phase 1): advisor/advisor.h
// behind a C API a Unity app (or anything else) can call in process. It
// asks the language model on the Raspberry Pi 5 (the tifa-llm service,
// llama-server) for suggestions, one at a time, on a thread of its own, and
// queues each as it arrives. It suggests; she decides. One handle is one
// advisor, created from options as JSON:
//
//   {"host": "192.168.0.7", "port": 8080, "key_file": "/path/tifa-llm.key",
//    "suggestions": 3, "max_tokens": 120, "action_chars": 80,
//    "reason_chars": 160, "connect_ms": 2000, "answer_ms": 180000,
//    "retry_ms": 10000, "instructions": "...", "model": ""}
//
// Every key is optional; an unknown one is refused (a misspelt key would
// otherwise be lost without a word). "key" gives the server's API key
// itself, "key_file" a file holding it (read once, here); without either no
// key is sent, and a server that wants one says 401 (status says so).
//
// A situation goes in as JSON, its layers steadiest first, any of them
// empty or left out:
//
//   {"persona": "who she is", "area": "this area, as she remembers it",
//    "working": "what is around her now", "focus": "the thing in focus",
//    "question": "What could she do next?", "choices": ["...", "..."]}
//
// With "choices", every suggestion is one of them, word for word, and none
// comes twice: the thinker's own options, ranked one at a time.
//
// Suggestions come back as JSON, from tifa_advisor_take:
//
//   {"suggestions": [{"context": 3, "index": 1, "action": "step back from the stove",
//     "confidence": 85, "reason": "...", "read": 41, "cached": 1730,
//     "tokens": 38, "seconds": 21.3}]}
//
// A card (Tifa on the Quest 19): a situation with "schema" (a JSON schema,
// as an object or as text) is her own question, answered once in that form:
// its one suggestion carries the JSON object the model wrote, as text, in
// "answer" (empty for an ordinary suggestion), and no action. "instructions"
// in a situation is its first layer, in place of the options'.
//
// "context" is the number tifa_advisor_ask gave; "index" counts the
// suggestions for it from 1; "confidence" is a whole percent; "read" and
// "cached" are the prompt tokens the server read and the ones it had
// already. Strings the functions return belong to the handle and stay valid
// until the next call on that handle that returns one; copy them if you keep
// them. Call it from one thread (the app's main thread): the asking happens
// on the advisor's own.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(TIFA_ADVISOR_NATIVE_BUILD)
#define TIFA_ADVISOR_API __declspec(dllexport)
#else
#define TIFA_ADVISOR_API __declspec(dllimport)
#endif
#else
#define TIFA_ADVISOR_API __attribute__((visibility("default")))
#endif

typedef struct tifa_advisor tifa_advisor;

// The library's version: the delivery it was built from.
TIFA_ADVISOR_API const char* tifa_advisor_version(void);

// Make an advisor (its thread starts, idle until asked). NULL on a bad
// option or a key file that cannot be read, with the reason in
// tifa_advisor_last_error. Returns at once: nothing is sent yet.
TIFA_ADVISOR_API tifa_advisor* tifa_advisor_create(const char* options_json);
TIFA_ADVISOR_API const char* tifa_advisor_last_error(void);

// A new situation (JSON, above): suggestions for it from now on, none more
// for the one before, and what is still queued for that one let go. Returns
// the situation's number, or 0 on JSON that is not a situation (the reason
// in tifa_advisor_last_error). The same situation asked again while it
// stands keeps its number and changes nothing, so an app may ask every
// frame. Returns at once.
TIFA_ADVISOR_API unsigned long long tifa_advisor_ask(tifa_advisor* h, const char* context_json);

// No more suggestions until the next ask: the request in flight is dropped
// (what is queued stays).
TIFA_ADVISOR_API void tifa_advisor_stop(tifa_advisor* h);

// The suggestions that have arrived since the last take, oldest first
// ({"suggestions": []} when none have). Never waits.
TIFA_ADVISOR_API const char* tifa_advisor_take(tifa_advisor* h);

// How it is going, as JSON: {"context": 3, "busy": true, "given": 1,
// "wanted": 3, "reachable": true, "requests": 2, "failed": 0, "error": ""}.
// "busy": a request in flight, or waiting to try again; "reachable": the
// last request reached the server; "error": why the last one failed (empty
// since one that worked).
TIFA_ADVISOR_API const char* tifa_advisor_status(tifa_advisor* h);

// What happened since the last call (requests, suggestions with their
// timings, failures), a line each; empty when nothing did.
TIFA_ADVISOR_API const char* tifa_advisor_take_log(tifa_advisor* h);

// Close the advisor: the request in flight is dropped and its thread ends
// (a moment at most).
TIFA_ADVISOR_API void tifa_advisor_destroy(tifa_advisor* h);

// Quest 29, understanding (advisor/understand.h): the situation that asks a small model what one sentence means in
// her words (a card: give it to tifa_advisor_ask on an advisor made with the understanding server's options, port
// 8083), and the meaning read out of the card's answer: {"ok", "phrase", "need", "thing", "negated", "asks", "error"}.
// phrases_json: a JSON array of strings (since q45c not in the card: "[]" will do). needs_json: a JSON array of her
// needs' words (tifa_need_words_json from the bridge) or, since q45c, of {"need", "says"} objects, each need with the
// ways it is said (tifa_need_cues_json), which the card lists.
TIFA_ADVISOR_API const char* tifa_advisor_understand_context(const char* sentence, const char* phrases_json, const char* needs_json);
TIFA_ADVISOR_API const char* tifa_advisor_parse_meaning(const char* answer, const char* phrases_json, const char* needs_json);
// The options for the understanding server (understand_options), as JSON for tifa_advisor_create: host (NULL or
// empty: 192.168.0.7) and port (0: 8083).
TIFA_ADVISOR_API const char* tifa_advisor_understand_options(const char* host, int port);

#ifdef __cplusplus
}
#endif
