# Innovate for Impact 2026: what was built during the hackathon

**Window:** 29 November 2026 (submissions opened) to 18 December 2026.
**Prior work:** Tifa up to q44 (Quest 28, finished 27 November 2026). Tag `q44`.
**Hackathon work:** Quest 29, q45 to q45h (14 to 17 December 2026). Tags `q45` to `q45h`.

`git diff q44 q45h` is the whole of the hackathon's code change: 31 files, 3,644 added lines and 147 removed, three new source
files (`advisor/understand.h`, `advisor/understand.cpp`, `bridge/unity/TifaUnderstand.cs`, plus the Pi's
`advisor/understand-setup.sh`) and 22 new tests. The five probes in `tools/probes` were written for Quest 29 on
14 December 2026.

## The goal

Make her trustworthy on her own: a helper that keeps itself running, listens before it acts, admits doubt, defers
to people and learns from its own mistakes, without a programmer watching. The plan, set on 14 December:

1. **She keeps herself alive.** A progress watcher on every goal, and a battery budget so she cannot run flat far from
   her dock.
2. **She understands people.** A small, fast local model turns a sentence into her own format, and her attention holds
   until an exchange is settled.
3. **She learns from her own mistakes.** Failures become her data, and her reflection lane thinks them over.

## What each iteration added

| Tag | Date | Added |
| --- | --- | --- |
| `q45` | 14 and 15 Dec | Six rules, each behind a switch: a way home, a progress watcher on every walk, a battery budget, attention until they say what they want, understanding a sentence (Qwen2.5 on the Pi, its answer limited by a JSON schema to her own needs and phrases), her trouble memory with the reflection lane's second job |
| `q45c` | 15 Dec | (with q45b) a heard word waits briefly for its meaning; her trouble memory kept through a restart; the understanding model moved from 1.5B to 3B after a 66 sentence test on the Pi |
| `q45f` | 15 and 16 Dec | (with q45d and q45e) her mind and eyes moved off the frame loop onto their own threads; a person's no counts against her own name for a thing before the facts she knows about its kind; she prefers a name a person gave; word start false friends refused ("handle" is not "hand") |
| `q45g` | 16 and 17 Dec | An ask from where she sees nobody is treated as a call and becomes that person's need |
| `q45h` | 17 Dec | A doubt raised by a person's no is settled only by a person, not by her own picture study; no record takes a place from nowhere |

## Measured, q44 against q45h

Seeded simulated lives in the text world, the same seeds for both versions, run on 17 December 2026 with
`bash tools/run-probes.sh` (Linux, GCC, Release build). The numbers are the probes' own summary lines, in
`probe-results/` after a run.

| Probe (simulated lives) | q44, before | q45h, after |
| --- | --- | --- |
| Route home cut, she can still climb (`homeprobe 1 16 4000 300 30 --stairs-work`): got back to her dock | 8 of 16 | 14 of 16 |
| Same lives: wrote in her journal, shown in her thought bubble, that she had no way home | 0 of 16 | 16 of 16 |
| Stranded in the basement (`homeprobe 1 8`): ticks spent walking home with no line about it in her journal | 4,630 | 0 |
| Same lives: ticks awake after being stranded, average | 1,451 | 1,982 |
| Walks that can never get closer (`paceprobe 1 8`): ticks wasted on them | 17,878 | 12,628 |
| Same lives: ticks on her first hopeless walk, then her last (average) | 61, then 41 | 52, then 18 |
| Her name, then a request 30 ticks later (`attnprobe 1 20 600 30`): tasks of her own started in between | 35 | 10 |
| Same lives: came when called | 19 of 20 | 18 of 20 |
| Trips from 40% battery (`budgetprobe 1 12 6000 40`): trips she turned down and said why | 0 | 9 |
| Six ordinary lives of 6,000 ticks (`lifecount 1 6 6000`): harm events in the world | 120 | 120 |
| Same lives: times she thought a failure over | 0 | 8 |

Caveats, stated plainly:

* In the stranded basement probe her body cannot take her home by design, so both versions run flat; the difference is
  that q45h notes it at once in her journal (shown in her thought bubble) and rests, instead of walking home with no word about it.
* In the battery probe neither version ran flat, so the 9 trips turned down show caution, not saved lives.
* In the control run with nothing broken (`--free`), both versions got home 16 of 16, but q45h said it had no way home
  in 2 lives before getting home anyway.
* In the attention probe she came when called one time fewer (18 of 20 against 19 of 20).

## Checked

* Every Quest 29 rule is behind a switch. With all six off, the regression sweeps reproduced q44 byte for byte
  (133 of 133 files, checked on q45).
* q45h on Windows with MSVC: every suite 0 failures (behaviour tests 8,485 checks, library 606, advisor 287, eyes'
  matcher 93, ears and voice 329, eyes 206, and 226 with the face models), no build warnings.
* On the headset (q45g, 17 December): a median 71 of 72 frames a second.

## Responsible AI

* **No language model writes her words.** Her voice reads only lines her mind built from its state; she may stay
  quiet, but never says what she believes is false.
* **The models advise; they do not decide.** The advisor is asked in a slow lane that never blocks her, and the
  understanding model's answer is limited by a schema to needs and phrases she already has. Hard rules filter every
  choice before it is scored.
* **People outrank her guesses.** A person's no counts against her own guess first; only a person settles a doubt a
  person raised; when she is unsure, her journal says so ("I keep calling it a sink, but I am not sure of it now"), and the
  journal shows in the thought bubble over her head.
* **Private by design.** Everything runs on the headset and a Pi in the same house: her audio, pictures and
  memories never go to a third party. The only outside requests are Wikipedia page lookups while she sleeps, when
  Wi-Fi is there; she works fine without them.
* **Limits.** She has only lived in simulation. The probes measure her in a text world, not with real people or a
  real body, and the understanding model still misreads some sentences (on the Pi's 66 sentence test, the 3B model
  invented a need for 1 of 34 sentences that asked for nothing).
