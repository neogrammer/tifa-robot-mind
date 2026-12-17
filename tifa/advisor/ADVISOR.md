# Her advisor (the world model, phase 1)

Tifa's line to the language model on the Raspberry Pi 5: the `tifa-llm`
service (llama-server with Qwen3 8B, at 192.168.0.7:8080). The advisor
suggests; she decides. Nothing in it acts.

It takes what she knows in layers, steadiest first, and a question; on a
thread of its own it asks the model for one suggestion at a time, and queues
each the moment it arrives. In Unity the `TifaAdvisor` component hands each
one over through its `Suggested` event, on the main thread.

## How it asks

**Layers, steadiest first.** The system message is the instructions, then
who she is (`persona`), the area as she remembers it (`area`, long term
memory), what is around her now (`working`, working memory) and the thing in
focus (`focus`, focus memory). The question goes last, in a message of its
own. The server keeps the prompt it read last, so each request reads only
what changed: a new question costs its own words, a new focus a little more,
a new area most. Empty layers are left out.

**One suggestion at a time.** Each suggestion is a request of its own. The
next one is asked for with the ones before it named ("Already suggested:
... Suggest something different."), so the three are three different ideas,
and the thinker has the first while the second is still being written. The
answer's shape is fixed by a JSON schema that llama-server turns into a
grammar, so the model can write nothing else: the action (a short
instruction to her), the confidence (a whole percent, 0 to 100) and the
reason (a sentence).

**Choices.** Give a situation `choices` (the thinker's own options, word for
word) and every suggestion is one of them, none twice: the model ranks them
one at a time, the best first. The grammar allows nothing but the choices
not yet given.

**A new situation supersedes the old.** `Ask` with a new situation drops the
request in flight (the server stops working on it once the connection
closes) and lets go of anything still queued for the old one. Asking the
same situation again changes nothing, so the app may call `Ask` every frame
with what she knows. `Stop` drops the request in flight and asks no more
until the next `Ask`.

**When things go wrong.** When the Pi cannot be reached (off, another
network, the service starting) the advisor tries again every 10 seconds for
as long as the situation stands. When the server refuses (a wrong key: 401;
a prompt too long for it: 400) or answers with something that is not a
suggestion, the situation is given up, and the status says why. A model that
suggests the same thing again has nothing more to give, and the situation
ends there.

## What it costs (measured on the Pi, 18 November 2026)

The model writes about 2.8 tokens a second; reading the changed part of the
prompt is quick.

| | first suggestion | each one after |
|---|---|---|
| with a reason (the default) | 23 to 34 s (cold: 258 prompt tokens read) | 20 to 23 s (25 to 30 read, about 250 from the cache) |
| without a reason (`reason_chars` 0, `noReason` in Unity) | 18 s | 14 to 16 s |

Without a reason the model puts more into the action itself, so it saves
about a third, not more. A new situation's first suggestion came 20.7 s after
it was asked, the old one's request having been dropped. From the PC over
the network it was the same: the network costs nothing next to the model.

## Setting it up

1. **The Pi.** `tifa-llm` runs as a service and starts when the Pi does.
   `curl http://192.168.0.7:8080/health` says `{"status":"ok"}`. Give the Pi a
   fixed address on the router (a DHCP reservation for `wifibodypi`), or
   change `host` when it moves.
2. **The key.** The server wants its API key, `~/llm-bench/tifa-llm.key` on
   the Pi. Copy it without showing it, then put it where the app looks
   (`Application.persistentDataPath`), and delete the copy:

       scp cidpi@wifibodypi:llm-bench/tifa-llm.key .
       adb push tifa-llm.key /sdcard/Android/data/<the app's package>/files/tifa-llm.key
       copy tifa-llm.key "%USERPROFILE%\AppData\LocalLow\<company>\<product>\tifa-llm.key"
       del tifa-llm.key

   (The last copy is for Play mode in the Editor. Or type the key into the
   component's Key field, which is then saved with the scene.)
3. **Build.** `build-android.bat` builds `libtifa_advisor_native.so` with the
   rest (it needs nothing more), and copies it into the Unity project with
   `TIFA_UNITY_PROJECT` set. `build-windows.bat` builds
   `tifa_advisor_native.dll` for the Editor and runs its tests.
4. **Unity.** `TifaAdvisorNative.cs` and `TifaAdvisor.cs` go in
   `Assets/Tifa`; the libraries in `Assets/Plugins/Android/arm64-v8a` (Android,
   CPU ARM64 ticked) and `Assets/Plugins/x86_64` (Editor and Standalone,
   x86_64). `apply.ps1 -Unity` in the drop does all of that, the import
   settings included. Put `TifaAdvisor` on the Tifa GameObject next to
   `TifaClient`, press Play, and from the component's menu (the three dots in
   its Inspector header) choose **Ask a test situation**: three suggestions
   come to the console, the first in about half a minute.
5. **The network.** The headset and the Pi on the same Wi-Fi. The library's
   sockets are its own, so in Player Settings set Internet Access to Require
   (Unity cannot see them to add the permission itself).

The Pi also carries the foot pedals' relay for the drum demo:
`~/pedals/DEMO_RESTART.txt` there says to stop `tifa-llm` for that demo, and
while it is stopped the advisor says the Pi cannot be reached.

## In code

Unity:

    var advisor = GetComponent<TifaAdvisor>();
    advisor.Suggested += s => Debug.Log(s.index + ": " + s.action + " " + s.confidence + "% because " + s.reason);
    advisor.Ask(persona, area, working, focus);                       // free suggestions
    advisor.Ask(persona, area, working, focus, null, new[] { "approach the kettle", "keep away from the kettle", "go to Jay" });  // her own options, ranked

C++ (`advisor.h`), every function safe from any thread:

    tifa::advisor::Options o;          // host, port, key, suggestions, ...
    o.key = "...";
    tifa::advisor::Advisor adv(o);
    tifa::advisor::Context c;          // persona, area, working, focus, question, choices
    const auto id = adv.ask(c);
    for (const auto& s : adv.take()) { /* s.action, s.confidence, s.reason */ }

C (`include/tifa/advisor_c_api.h`): options, situations and suggestions as
JSON, the way her other libraries talk to the app.

## Handing suggestions to the thinker

Each suggestion reaches Unity the moment it arrives (`Suggested`). What the
mind does with one is the mind's own design, for an iteration of its own;
it takes no advice yet. Two shapes the advisor is ready for:

* **Advice as a cause.** The observation the app sends each tick carries the
  latest suggestions, `"advice": [{"action": ..., "confidence": ...,
  "reason": ...}]`, and the mind weighs them as one more cause, and says in her
  journal when one moved her.
* **Her own options, ranked.** The thinker sends the acts it is weighing as
  `choices` (in words the model can read: "go carefully toward the silver
  box"), and each suggestion is one of them word for word, so the mind can
  add to that option's score by the confidence.

## Tests

`tifa_advisor_tests` (24 tests): the request and the answer, the advisor
against a stand-in for llama-server on a port of the same machine (one at a
time, superseded, stopped, unreachable then found, a wrong key, a server
loading its model, a chunked answer, a hang up, an answer too slow, a repeat,
choices, quitting at once), and the C API through the shared library. With
`TIFA_ADVISOR_LIVE=192.168.0.7:8080` and `TIFA_ADVISOR_KEY_FILE` set to a
file holding the key, it also asks the real server (two or three minutes).

Run before delivery, all passing: on Linux with GCC 13 and Clang 18 (and
under ThreadSanitizer, AddressSanitizer and UBSan); on the Pi 5 with GCC 14,
live against `tifa-llm`; on the PC with Visual Studio 2026 (live over the
network) and with VS 2022's compiler (the v143 toolset your build folder uses,
`tifa_windows_macros` included); for the headset with Unity's NDK through
`build-android.bat` (only the C API leaves the library). `TifaAdvisor.cs`
compiled against Unity 6000.3's own assemblies without a warning.

## The files

    advisor/advisor.h, advisor.cpp        the advisor (C++17, sockets only)
    advisor/advisor_c_api.cpp             its C API
    advisor/advisor_native.map            only the C API leaves the library
    include/tifa/advisor_c_api.h          the C API
    tests/advisor_tests.cpp               its tests
    bridge/unity/TifaAdvisorNative.cs     the C API in C#
    bridge/unity/TifaAdvisor.cs           the component
    CMakeLists.txt, build-android.bat, build-windows.bat, tests/windows_macros.cpp   changed to build and check it


## On the headset (q30, 18 November 2026)

`TifaAdvisor.cs` finds the way to the Pi by itself: it asks `/health` (no key
needed) at Host (the Pi's address at home) and then at Away Host (the house's
name on the internet, once the router there forwards the port), and only a
tifa-llm answer counts. With Ask On Her Own ticked she asks by herself, one
situation at a time: who she is (fixed words and the first line of her
worldview), the floor she is on, her newest five journal lines, and how she
says she is. Each suggestion shows in her thought bubble for 15 seconds, the
wrist panel's journal page says how the asking goes, and `tifa-advice.txt`
beside her journal keeps every question and suggestion.

The mind still takes no advice. How the model becomes part of her, instead of
running beside her, is the pivot of 18 November: the project doc
`claude/tifa-design-pivot-llm-integration.md`.

## A card (Tifa on the Quest 19)

A situation with `schema` (a JSON schema, as an object or as text through the C API) is her mind's own question about a thing: it is asked once, the schema is the answer's grammar (the request's `json_schema`, named "card"), `Options::card_tokens` (240) bounds the answer, and the one suggestion that comes back carries the JSON object the model wrote in `answer`, with no action, confidence or reason. `instructions` in a situation is its first layer in place of the options'. A card's layers are titled as her own words ("Where she is, in her words:", "What she is doing and what her body can do, in her words:", "The thing in front of her, in her words:"). A schema that is not a JSON object is given up before anything is sent. In Unity, `TifaAdvisor.AskCard` sends her question and `TakeCards` hands the answers to `TifaClient`, which puts them into the next observation's `"advice"`; the mind makes her card of each (`card_from_answer` in `src/web.cpp`).

On the Pi 5 (Qwen3 8B Q4_0, 19 November): about 50 s a card with the steady layers cached, 86 s cold; about 95 tokens written, 67 when it leaves the line breaks out.

## Her picture (19 November 2026, q31)

A situation may carry `picture`: a PNG as base64 text (`Context::picture`; `"picture"` through the C API, base64 and nothing else, so a file's name is refused). The user's message then has two parts, the image as a data URL and her words after it, which llama-server takes when it was started with a vision model and its `--mmproj` file; a server without one answers with an error. Only the picture goes: never its file's name, which in the sim says what the thing is.

Her eyes' matcher on the Pi (`tifa-eyes`, port 8082) answers at the same door (`POST /v1/chat/completions` with the picture in the user's message), so a second advisor made for that port asks it as it is; the answer's content is `{"name": ..., "sure": ...}`.

On the Pi 5 (Qwen3-VL 8B Q4_0, 19 November): about 58 s a card with a small picture (48 to 70), 90 to 140 s with one of 400 pixels before `--image-max-tokens 96`; the matcher (CLIP ViT-B/16) about 0.6 s a look.

## Wikipedia, read for her (21 November 2026, q32)

In her sleep her body looks up on Wikipedia a name she calls a thing by, and the model reads the article into her card's form: the same request as a card, with `wiki instructions` (from the native console) as the first layer and, in the focus layer, the name and the article's summary ("The name she calls such things by: stove. Wikipedia's article "Kitchen stove" says: ..."). No picture. The Pi answers one thing at a time and her own questions come first: the app sends an article only when no question of hers is out, and a question asked while one is being read sends it back to wait.

On the Pi 5 (Qwen3-VL 8B Q4_0, 21 November): see the notes of 21 November for what it made of the articles on her 67 names, and the seconds.

## Her slow lane (24 November 2026, q38)

The user, after his q37 run: "we need to have a second thread that runs advisor commands back and forth on a dedicated connection, and then the main thread runs the model with actions that can happen as soon as they occur or initiated. so the advisor dont lock up the model on every new thing." The thread and the connection are this library's since q30 (every request is made on the advisor's own thread, over a connection of its own, and the app only ever takes what has arrived). What held her was her mind: one question out at a time, and up to a minute of standing at a thing for the answer.

Now `TifaAdvisor.AskCard(..., lane: true)` puts her question at the end of a queue (`cardQueue`) instead of in the place of the one that is out. `Update` sends the next one when the library has answered the one before it, or has let it go (seen at two looks half a second apart, so a card that has just come is taken first), and after an article the Pi is reading for her has had its time. `TifaClient` says the lane in every observation (`"advisor_lane"`, Lane Holds on the component, 3) and her mind does the rest (the README's Quest 23). The wrist panel's advisor line shows the lane: how many are out, how many waited their turn, the most at once.

On the Pi a card still takes 50 to 100 s (the user's q37 run: 50.1, 50.5, 52.9, 54.3, 81.2 and 98.5 s, the last two with 714 and 752 prompt tokens to read: a cold start and her picture), so a lane of three is two to five minutes deep.

## Her eyes' matcher in her own head (25 November 2026, q41)

Item 4 of the user's list of 23 November: "Her eyes' matcher inside the headset. There is no mind change, and her first guess by look then works anywhere, even with the Pi out of reach." Until now `TifaAdvisor` sent each picture her eyes kept to `tifa-eyes` on the Pi through a second advisor at the matcher's port (the q31 section). The same matcher is now in this library, run where she is.

`advisor/look.h` and `look.cpp` are the Pi's `~/tifa-vision/tifa_eyes.py`, step for step: the picture as RGB, padded to a square with the colour of its border (numpy's median of its four edges), made 224 by 224 as Pillow's `resize(..., BICUBIC)` makes it (its fixed point arithmetic, bit for bit), CLIP's mean and deviation, the picture half of the Pi's model (`vision_model.onnx`: Xenova's clip-vit-base-patch16, 345 MB), the vector made one long, and the softmax over 100 times its cosine with each of her names' vectors (the Pi's `names-<tag>.npy`, numpy's file, read by `read_npy`). `sure` is the best name's share of that vote; her mind's bar is 0.7 as before.

The model is run by onnxruntime, which is not built in: its library is opened by name when the matcher is opened (`libonnxruntime.so`, which the app ships for her voice; `onnxruntime.dll` on Windows; or the path given as `"runtime"`), and its C API is reached through `advisor/ort_min.h`, a header of our own with the places of the 27 calls used in onnxruntime's table of functions (the table only ever grows at its end, so a place holds for every version; they were checked against onnxruntime's own header, and end to end against a real library). Two threads for a look, as on the Pi, sleeping between looks.

The C API (`include/tifa/look_c_api.h`, exported with the rest of `tifa_advisor_*`; one matcher a process, any thread may ask, one look at a time):

```c
int tifa_advisor_look_open("{\"model\":\".../vision_model.onnx\",\"names\":\".../names.txt\",\"vectors\":\".../names.npy\",\"runtime\":\"\",\"threads\":2}");
const char* tifa_advisor_look_match(pixels, width, height, channels /* 3 or 4 */, bottom_up /* 1: Unity's rows */);
   // {"name":"chair","sure":0.830,"top":[["chair",0.830],["stool",0.110],["sofa",0.020]],"ms":412.0}   ("" on failure)
const char* tifa_advisor_look_status(void);   // {"ready":true,"names":67,"runtime":"1.27.1","looks":12}
const char* tifa_advisor_look_error(void);
void tifa_advisor_look_close(void);
```

Opening reads her names and their vectors, the model, and takes one look at a blank picture, so that a model whose vector is not as wide as her names' vectors is refused there and the first real look does not pay for the start; it takes a second or two and belongs off the main thread. `tifa_advisor_version()` says 1.1.

In the app: `TifaMatcher.cs` (added to her by `TifaAdvisor`, Look In Headset) copies the files out of the APK once (`StreamingAssets/tifa-look`: `vision_model.onnx`, `names.npy`, `names.txt`, and `model.txt`, which lists them), opens the matcher on a thread of its own and makes the looks there; `TifaAdvisor.AskLook` asks it first, and the Pi's matcher only while it is not ready. When her names change on the Pi (a new `names-<tag>.npy`), the three files in `StreamingAssets/tifa-look` and `model.txt` want replacing together, and the app rebuilt.

Tests (`tests/look_tests.cpp`, 8 tests): the picture made ready against Pillow 12.3.0's and numpy 2.5.3's own answers (21 cases, kept in the test as hashes), pixels both ways up and with a fourth byte, numpy's file read and refused, the vote, and refusals through the C API. With `TIFA_LOOK_DIR` (the three files), `TIFA_LOOK_RUNTIME` (an onnxruntime library) and `TIFA_LOOK_REFERENCE` (the folder `tools/look_reference.py` writes: her pictures as pixels and the answers of Python's onnxruntime with Pillow) the real model too: all 43 pictures of her picture test get the same name, how sure within 0.0005; two threads asking at once; closed and opened again; names of another width refused.
