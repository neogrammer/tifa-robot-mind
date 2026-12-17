# T.I.F.A.: a robot mind you can trust

T.I.F.A. (Tifa) is a mind for a future robot body, written in C++ and running today on a **Meta Quest 3**, where she lives in a five floor simulated building with people in it. You can walk into her world with the headset on and talk to her. Her mind, eyes, ears and voice all run on the headset itself. A **Raspberry Pi 5** on the home network runs two small language models that give her suggestions. Nothing goes to the cloud.

She is not a chatbot in a body. Her choices come from drives, feelings, memory, personality and a fixed set of virtues, under hard rules that nothing can outvote:

* she never uses force on a person,
* what she says is read from her actual state (no language model writes her words, and she never says what she believes is false),
* a "no" from a person is respected and never counted against them,
* what she reads is information, never orders,
* she works fine offline.

## Built for Innovate for Impact 2026

The hackathon opened on **29 November 2026**. Everything up to **q44 (27 November 2026)** is earlier work and is disclosed as such. The work built inside the window is **Quest 29**, q45 to q45h (14 to 17 December 2026): making her trustworthy on her own, with nobody watching.

| Trust problem | What Quest 29 built |
| --- | --- |
| Robots that strand themselves (stuck, or flat in a corner) | A way home when her route is gone, a progress watcher on every walk, and a battery budget so she never takes a trip she cannot come back from |
| Robots that ignore you or talk over you | Attention: her name opens an exchange, and nothing of her own starts until you say what you want |
| Robots that only understand fixed commands | A small local model (Qwen2.5 3B on the Pi) turns a sentence into her own needs and words. A schema limits its answer to needs and phrases she already has, so it can point her at what she knows how to do but cannot invent a new one |
| Robots that repeat the same mistake | Her trouble memory: failures become her own data, weigh on similar choices, fade with success, and her reflection lane thinks them over and picks a better first try |
| AI that is confidently wrong | A person's "no" counts against her own guess first. She prefers names a person confirmed, writes in her journal (shown in the thought bubble over her head) when she is no longer sure, and only a person can settle a doubt a person raised |

Measured results, the full list of changes and how to check every claim are in **[HACKATHON.md](HACKATHON.md)**. The git history has one commit for q44 (the starting point) and one commit per Quest 29 iteration, so `git diff q44 q45h` shows exactly what was built during the hackathon.

## How it runs

```
 Meta Quest 3 (standalone, 72 fps)                       Raspberry Pi 5 (home Wi-Fi)
 ┌──────────────────────────────────────────┐            ┌──────────────────────────────────┐
 │ Unity 6.3 + OpenXR: the building, people │  slow lane │ tifa-llm: llama.cpp server,      │
 │ her mind (libtifa_native, C++17)         │◄──────────►│   Qwen3-VL 8B (her advisor)       │
 │ her eyes (OpenCV + CLIP ViT-B/16, ONNX)  │  never     │ tifa-understand: Qwen2.5 3B      │
 │ her ears (Vosk) and voice (sherpa-onnx)  │  blocking  │   (a sentence into her words)    │
 │ her memory, saved on the headset         │            └──────────────────────────────────┘
 └──────────────────────────────────────────┘
```

Without the Pi she carries on: questions for the advisor wait in a queue, and anything she could not check is marked as not yet known rather than guessed.

## Build and test (Linux, macOS or Windows)

```
cmake -S tifa -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
ctest --test-dir build --output-on-failure
```

The behaviour tests run her mind in a headless text world (no headset needed). The Quest 29 probes, which measure q44 against Quest 29, are in `tools/probes/`; `tools/run-probes.sh` builds and runs them (see HACKATHON.md). The headset build needs the Android NDK and Unity; `tifa/bridge/unity/QUEST.md` walks through it.

## What is where

| Path | What |
| --- | --- |
| `tifa/src`, `tifa/include/tifa` | Her mind: drives, feelings, memory, choosing, speech, persistence |
| `tifa/sim` | The text world her tests and probes run in |
| `tifa/tests` | Behaviour tests (8,485 checks on q45h), plus tests for the library, advisor, eyes, ears and voice |
| `tifa/advisor` | The clients for the Pi's language models (`understand.cpp` is new in Quest 29) |
| `tifa/eyes`, `tifa/ears`, `tifa/voice` | Her senses and her voice |
| `tifa/bridge` | The C API and protocol between the mind and a body; `bridge/unity` holds the Unity scripts |
| `tifa/docs` | Design documents (`tifa-the-whole-system.md` is the overview) |
| `tools/probes` | The five Quest 29 probes |

## Acknowledgments and disclosure

* **Prior work.** Iterations 1 to Quest 28 (up to q44, 27 November 2026) were built before the hackathon. Only Quest 29 (q45 to q45h) is submitted as hackathon work.
* **AI-assisted development.** The code and documents were written with **Claude (Anthropic)** as the coding assistant. neogrammer designed Tifa, made the design decisions, ran her on the headset and the Pi, and tested and directed every iteration. Commits carry a `Co-authored-by: Claude` line.
* **Libraries:** OpenCV (Apache 2.0), Vosk and the `vosk-model-small-en-us-0.15` model (Apache 2.0), sherpa-onnx (Apache 2.0), ONNX Runtime (MIT), llama.cpp (MIT), Unity 6.3 with the OpenXR plugin.
* **Models:** Qwen3-VL 8B (Apache 2.0) as her advisor; Qwen2.5 3B Instruct (Qwen Research License, used non-commercially) for understanding sentences; CLIP ViT-B/16 (MIT) as her eyes' matcher; the Piper voice `en_US-lessac-medium` (used under its own model card). None of the models are included in this repository.
* **Data:** Wikipedia articles (CC BY-SA 4.0), read by her while she sleeps to learn what things are.
* **Font:** Lato (SIL Open Font License 1.1), `tifa/bridge/unity/Resources/TifaFont-OFL.txt`.

## License

All rights reserved; see [LICENSE](LICENSE). You may read, build and run this code to evaluate the project.
