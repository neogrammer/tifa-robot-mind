# Tifa

A mind for a robot body, written in C++, modelled at the level of drives, fears,
virtues, personality and remembered experience. Iteration 1 built the core
loop, a headless 2D world for tests, and a bridge so Unity (or a robot body)
can be the world. Iteration 2 added memory that survives between sessions,
lingering and re-checking of familiar things (an E/I trait), self-play during
sleep, and a sweep tool. Iteration 3 made Tifa speak in plain words, gave its
trust records teeth (asked vs forced, who plugged it in), put walls and
doorways in the world with navigation as a body competence, added the slow
learner that guesses when memory has nothing close, and the rescue order for
two people in need. Iteration 4 gave Tifa a track record it reads its
confidence from, trust with specificity, five more words you can say to it,
and falls. Iteration 5 gave it things to say to people, and a check on what
people tell it about things. Iteration 6 gave feared things a wide berth and
gave Tifa her own word. Iteration 7 gave her feelings: three voices (passion,
desire, reason) decide every choice, eight emotions with sparks and a mood,
habits, the seven causes named for every act, and MBTI done right, with any
type settable by hand. Iteration 8 gave her a knowledge ladder: what she
reads online, dreams or guesses is a possible truth until she tries it,
small; a source caught saying something untrue has its word set aside until
a good deed (a website, for good); every memory notes which world it was
lived in; and her temperament drifts, slowly, within limits. Iteration 9
gave her a worldview, read from `worldview.json`, a file you edit: a belief
(given, or rolled at birth, and always said as belief, never as knowledge),
the values it gives her, a lifestyle she chooses from those her values
allow, and the focuses that lifestyle gives her: what the things she meets
remind her of, and so what she goes to first. Iteration 10 gave her eyes:
a camera on her head, read by a narrow vision AI of her own (`tifa_eyes`,
with OpenCV), that hands her mind everything in view roughly and the one
thing she looks at in detail; the mind gained attention (where to look,
what breaks in, what it sets aside and goes back to) and focus-gated recall
(only what she has in mind is searched for in memory). Iteration 11 lets her
act without being asked, but only when serious harm is seconds away for
someone, and only in the smallest way that can work in time: a word first,
then her body in the way (touching no one), then moving the thing (never the
person, never a hazard). Nothing she does unasked is ever learned from, and
a "don't" afterwards means she only warns that person there from then on.
Iteration 12 gave her ears and a voice: a narrow AI of her own (`tifa_ears`,
with Vosk) turns what the microphone hears into her words, each with how
sure the ears are, and a word she is not sure of is asked back ("Did you
say "help"?") rather than acted on, except a stop, which counts even when
doubtful; her lines are said aloud by `tifa_voice` (with Piper), louder when
she calls a warning out. Along the way she stopped going round in circles
(a thing she goes up to and turns away from twice is left be for a while),
and with a camera on her head she now glances at people on the move and
over her shoulder, so a danger behind her is caught too. Iteration 13 lets
the unexpected take her over: a noise, or a thing that appears where she
had looked and seen nothing, takes all her attention, what she was doing is
set aside (no credit or blame) and looked at again afterwards, and what to
do about it is decided in a fixed order: the authority she is under (asked,
and obeyed within her virtues), then the tribe (what the people around do
about it), then her own call. What is put off goes on a list she works
through when she is free, and her ears now hear a bang as well as a word.
Iteration 14 gave her a sense of where a sound came from: heard as a
direction only (a microphone array's bearing, or a stereo pair's left or
right, which cannot tell front from back), it turns her head that way, and
what is new or on the move where she then looks is taken for its source;
with a camera on her head and a noise from nowhere she can tell, she looks
round. She reads the others by where they look as well as by how they move,
takes a standing authority ("I am your owner", from someone she knows and
trusts) and asks them first about anything unexpected, answers to her name
(a word said with it is surer, one said to someone else less so, and with a
setting a request without it is let be), and, in a body that cannot tell
her which room she is in, works the room out from its stay-put things. The
camera's blind spot behind her is smaller, and the soak check, run with a
camera for the first time, found dithering it caused and that is fixed:
what she is going to stays her goal when her head turns from it, and while
she waits she looks about the room. Through a camera she also keeps a
closer eye (a glance every second) on anyone within reach of a danger she
knows of, looks again at someone she finds has moved, to see where they are
going, and goes to meet a thing coming at someone that she cannot get in
front of in time, to move it aside: through a camera with a focus, Jo is
kept from the hot box in 93 to 100 lives of 100 (69 to 85 in iteration 13),
though a ball or a child behind her is still missed more often than with
eyes that see all round. Iteration 15 made her senses honest about being
wrong, on the user's two rules of 28 October: a thing counts as coming at
someone only after three steps in a row that agree (a step her own turning
head could have made is not trusted, and a thing on the move a step or two
is watched, nothing more); a thing seen where a known thing was seen since
she came into the room is that thing, whatever its colour looks like from
here, with a closer look when a reading differs; the eyes send a velocity
only when their evidence is in; the ladder steps in at once, saying the
word as she goes, when a word alone would leave no time; a voice from where
nobody can be seen is the person last seen there, or looked for, and a
stereo pair says from which side words came; she looks round a room she
comes into; and the text world's camera can lie as real eyes do
(`--noisy-eyes`: the scene is never cleaned, the simulation is dirtied),
which the soak then ran through, finding and fixing what a narrow, lying
view costs a mind that stops to think at each change. The ears' confidence
is calibrated by a table made from recordings.

The design is in `docs/` (the Thinker design document and the prior-work
review). Everything here follows those.

## Layout

```
include/tifa/   the mind (a library with no dependencies)
  core.h          qualities, sightings, observations, intents: the one format everywhere
  personality.h   five sliders rolled at birth (or set by hand with --type)
  feelings.h      eight emotions: sparks, the mood, and the leanings each letter gives
  virtues.h       twelve fixed settings, one meaning each
  affect.h        drives, fears, and the reward bookkeeping (a "no" is worth zero, etc.)
  memory.h        qualities stored once, entities as bundles, experiences, fear on things and qualities
  reflex.h        the layer the mind cannot overrule: stop, battery stages, hard rules
  mind.h          one tick: sense -> recognize -> feel -> learn -> choose (the three voices)
  words.h         what was said, loosely, mapped onto the words Tifa knows
  web.h           the pretend internet: pages, and which ones are about a thing
  worldview.h     belief, values, lifestyle and focuses, read from worldview.json (iteration 9)
  json_min.h, protocol.h   the wire format
src/            implementations
sim/            the headless world and ready-made scenarios (since iteration 15 a camera that
                lies, --noisy-eyes, and the boxes room, the user's Unity room); tifa_run watches
                a life; tifa_sweep runs a scenario over many seeds and temperaments and prints a table
bridge/         tifa_bridge (TCP server) and its core as a library (bridge_core, shared with
                tifa_native, the mind as a library for the Unity app on the Quest: c_api.cpp,
                include/tifa/c_api.h), PROTOCOL.md, a fake world in Python, web-sample.json
                (pages for --web), and the Unity scripts (TifaClient.cs, TifaEntity.cs,
                TifaTrustSurvey.cs, TifaEyes.cs, TifaEars.cs, TifaNoise.cs; for the Quest:
                TifaNative.cs, TifaVrRig.cs, TifaVrPlayer.cs, TifaVrPanel.cs,
                TifaThoughtBubble.cs, TifaVrUi.cs, and QUEST.md, the set-up)
eyes/           tifa_eyes (iteration 10): the eyes as a narrow vision AI with OpenCV: finding
                things in a depth frame, a drone-style tracker, faces, the heat view, a TCP
                server for the body, the body's hints, and a small renderer for the tests
ears/           tifa_ears (iteration 12): the ears as a narrow AI with Vosk: sound from the
                microphone, a WAV file or stdin; two recognizers (her vocabulary, and the whole
                language to check it) giving each phrase a confidence; a noise detector
                (iteration 13); her name, and a stereo pair's bearing for each noise
                (iteration 14); a bearing for words too, and a confidence calibration table
                made from recordings (iteration 15); a TCP server for the body
voice/          tifa_voice (iteration 12): her lines said aloud with Piper, run as a separate
                program (it is GPL); louder when called out; a queue and a TCP server
net/            the sockets the programs talk over (shared by the eyes, the ears, the voice
                and the bridge's links to the last two)
tests/          behaviour tests, each a claim from the design document (tests.cpp the mind,
                eyes_tests.cpp the eyes, speech_tests.cpp the ears and the voice,
                windows_macros.cpp the Windows macro rule)
tools/          soak.cpp (the soak check: long lives, looking for dithering, stalls and
                runs of bumps), gen_worldview_inc.py (rebuilds the built-in worldview) and
                make-ears-samples (the recordings the ears' speech test listens to)
docs/           the design document, the prior-work review, the whole system in one place,
                the architecture (where everything lives in the code), and the roadmap with
                the questions still open
worldview.json  her belief, values, lifestyles and focuses: yours to rewrite (see below)
```

## Build

Windows: see `GETTING-STARTED-WINDOWS.md`, or double-click `build-windows.bat`
from a "Developer Command Prompt for VS 2022".

Linux / macOS (`./build-unix.sh` does all of this):

```
cmake -S . -B build -G Ninja      # or omit -G Ninja to use make
cmake --build build
./build/tifa_tests
./build/tifa_run --scenario burn --seed 3 --threat 0.4 --ticks 200
```

Windows (Visual Studio 2022 with "Desktop development with C++", or the Build
Tools, plus CMake):

```
cmake -S . -B build
cmake --build build --config Release
build\Release\tifa_tests.exe
build\Release\tifa_run.exe --scenario burn --seed 3 --threat 0.4 --ticks 200
```

No dependencies beyond a C++17 compiler and CMake. The eyes (`tifa_eyes` and
`tifa_eyes_tests`, iteration 10) need OpenCV 4.9 or later and are built only
when CMake finds it: `-DOpenCV_DIR=<OpenCV>/lib/cmake/opencv4` (on Windows,
the folder holding `OpenCVConfig.cmake`; see `GETTING-STARTED-WINDOWS.md`).
Without OpenCV everything else builds as before. The eyes' face tests want
opencv_zoo's two face models in `models/` (or `TIFA_FACE_MODELS=DIR`) and
OpenCV's `samples/data` pictures (`TIFA_OPENCV_SAMPLES=DIR`); without them
those two tests say so and are skipped. `tools/build_opencv.sh` in the
handoff pack is how OpenCV was built for this on Linux.

The ears (`tifa_ears`, iteration 12) listen with Vosk (Apache 2.0) when
CMake finds it: `-DVOSK_DIR=<folder with vosk_api.h and libvosk>` (the
unzipped release from github.com/alphacep/vosk-api/releases; on Windows
`vosk-win64-0.3.45`). Without it the ears build and serve, but hear only
words given in writing. They also need a model folder at run time
(`vosk-model-small-en-us-0.15` from alphacephei.com/vosk/models, unzipped;
`--model DIR` or `TIFA_VOSK_MODEL`). The voice (`tifa_voice`) runs Piper
(GPL-3.0; the 2023.11.14-2 release from github.com/rhasspy/piper/releases)
as a separate program with a voice file (`en_US-lessac-medium.onnx` and its
`.json`, from huggingface.co/rhasspy/piper-voices): `--piper` and `--voice`,
or `TIFA_PIPER` and `TIFA_PIPER_VOICE`. The ears' and the voice's tests
(`tifa_speech_tests`) always run the parts that need neither; the two speech
tests want `TIFA_VOSK_MODEL`, `TIFA_EARS_SAMPLES` (recordings made by
`tools/make-ears-samples` with Piper), `TIFA_PIPER` and `TIFA_PIPER_VOICE`,
and say so and are skipped without them.

## Watching Tifa live

`tifa_run` prints Tifa's journal: what it noticed, chose and learned, and why.

```
tifa_run --scenario burn|web|person|frowning|hurt|battery|quiet|rescue|workshop|busy|danger|noisy|novelty|attention|boxes
         --case stove|deaf|ball|drop|far|dont   which danger (iteration 11; default stove), and the
                             cases of the novelty room (iteration 13), the attention room (14)
                             and the boxes room (15: still, kick)
         --seed N            everything is seeded: any life can be replayed exactly
         --type INTP         her MBTI letters by hand: INTP is pure (100 on every letter),
         --type I70 N60 T80 P55   or give each letter's percent; letters not named are rolled.
                             A type set by hand is taken as given: the limits the dice
                             keep (no N or P past 85 when threat is past 85) do not apply
         --threat 0..1       override the threat-sensitivity slider (rolled letters are
                             fenced again after it)
         --ei 0..1           override the E/I slider (0 = E, 1 = I)
         --mood-ticks N      how long a mood holds, in ticks (default 4500: 15 minutes
                             at Unity's 5 ticks a second)
         --reply yes|no|not now|random   how the person answers offers (person scenario)
         --memory FILE       wake from this file if it exists, and save to it at the end
         --no-drift          hold her temperament still for the run (it drifts by default)
         --worldview FILE    her worldview from FILE (default: worldview.json in this folder,
                             else the built-in copy of it)
         --belief NAME       give her this belief (default: as the file says, or rolled)
         --lifestyle NAME    set her lifestyle by hand, taken as given (default: she chooses)
         --no-worldview      no belief, values or lifestyle: as she was in iteration 8
         --mid               the fixed middle-of-the-road personality the tests use
         --gaze              eyes with a focus (iteration 10): the thing she looks at is seen
                             whole, the rest of the room roughly; without it every world is
                             exactly as in iteration 9
         --hearing 0.5       ears that mishear (iteration 12): the chance a word reaches her
         --mishear 0.3       doubtfully, and the chance a doubtful word is another word
         --fov 90            eyes with a view so many degrees wide (iteration 12), facing where
                             she looks: what is outside it is not seen at all
         --no-sweep          no sweep of her head at people on the move or out of its view
                             (nor, iteration 14, any looking about the room while she waits,
                             any closer eye on people near a danger, or any second look)
         --places-from-sight a body that cannot tell her which room she is in (iteration 14):
                             she works it out from the stay-put things she sees
         --name-only         a request or an order is for her only with her name said (14)
         --kick-heard placed|unplaced|bearing|stereo   a kick is a noise she hears (14), placed,
                             from nowhere she can tell, as a bearing, or by a stereo pair
         --noisy-eyes        a camera that lies as real eyes do (iteration 15): its middle wanders,
                             a new side shifts it, the edge cuts it, frames drop, lookalikes swap
                             tracks, colours misread from afar, the pose lags the head; dice of
                             its own, so without it every world is byte for byte as before
         --look-back         a look back at what she went to before she decides (15; off by
                             default: it costs the child at the drop)
         --ticks N  --quiet
```

`web` is the burn world online: the pretend internet's pages about the stove,
the ball and the cabinet, some right and some wrong (see `bridge/web-sample.json`).
`workshop` is one room with something for each starting lifestyle's focuses: a
radio with buttons, a plain crate, a polished vase, a ball, and Sam sitting
left out in a corner (Sam says yes to an offer). Nothing in it hurts.
`busy` (iteration 10) is one room with a dock, a radio, a crate, a vase, a
ball and Jo: Jo is hurt at tick 50 and says yes, and the ball is kicked at
her at tick 120. With `--gaze` she must look at each thing to see it whole.
`boxes` (iteration 15) is the user's Unity room of 25 October: a dock, a hot
and a cool big silver box, two big blue twins 1.6 apart, a small blue box, a
blue figure, the red ball across the room, and Jo by the hot box, who warns
and does not heed; `--case still` (nothing moves: nothing must be called out
as coming) or `kick` (the ball kicked at Jo at tick 150). With `--noisy-eyes`
it is the room as a real camera shows it.
`danger` (iteration 11) is one room with a hot stove, a ball and Jo, who
warns her about the stove early on; `--case` picks the danger: `stove` (Jo
walks to the stove and heeds a warning), `deaf` (Jo does not heed words),
`ball` (the ball kicked at Jo, who does not heed), `drop` (Ann, a child,
heads for a drop the body knows while Jo is hurt), `far` (Ann walks into the
stove from close by while Tifa waits across the room: nothing but a word can
work in time) and `dont` (as `deaf`, and Jo says "don't do that" when she
steps in, then walks to the stove again later). `noisy` (iteration 12) is
one room with a dock, a radio, a hot stove and Jo beside it, who talks to
her over the life (come here, careful, wait, stop, help, thank you) through
ears that mishear: half the words reach her doubtfully and a third of those
as another word, so she asks back and Jo answers. `novelty` (iteration 13)
is one room with a hot stove, a ball, Jo (trusted) and, by case, Sam and
Ann (the tribe) or Pat (an authority figure): at tick 40 a noise comes from
the far corner, or a vase appears there; `--case` picks who is there and
what they do about it: `alone`, `ignore`, `toward`, `away`, `wait` (Jo's
"wait there", then "no"), `wait-yes`, `silent`, `cop`, `appears`, `hazard`
(the noise from right by the stove Jo warned her of), `busy` (Jo hurt as
it comes) and `second` (a second noise while she is at the first).
`attention` (iteration 14) is the same room: at tick 40 a noise from the far
corner, and `--case` picks how it reaches her and who is there: `bearing`,
`stereo` and `unplaced` (a vase appears with the noise, which reaches her as
a direction only, by a stereo pair, or from nowhere she can tell),
`nothing` (a bearing with nothing there to see), `look` (Sam and Ann turn to
look at the spot and do not move), `owner` (Jo asks her to wait at tick 5,
then says "I am your owner"; the noise comes with no order given),
`owner-new` (Pat, a stranger, says he is her owner) and `name` (for a Tifa
who needs her name said: Jo says "come here", then "Tifa, come here").
`sim/scenarios.h` has the details.

`tifa_sweep` runs a scenario across many seeds and temperaments and prints one
row per temperament, so a change can be judged at a glance:

```
tifa_sweep --scenario burn --seeds 20 --ticks 400 --threats 0.1,0.5,0.9
tifa_sweep --scenario quiet --eis 0.1,0.5,0.9 --threats 0.5
tifa_sweep --scenario person --reply random --csv runs.csv
tifa_sweep --scenario quiet --type INTP      # every life a pure INTP; --eis defaults to its own E/I
tifa_sweep --scenario web                    # look-ups, full and light stove touches, sites caught out
tifa_sweep --scenario burn --no-drift        # every temperament held still
tifa_sweep --scenario workshop --ticks 300 --threats 0.5 --lifestyle hacker   # what a focus does
tifa_sweep --scenario burn --no-worldview    # every life without a worldview, as in iteration 8
tifa_sweep --scenario danger                 # every life through all six dangers (iteration 11)
tifa_sweep --scenario danger --no-unasked    # the same lives with acting without asking off
tifa_sweep --scenario noisy                  # ears that mishear (iteration 12): what she asks back and what gets through
tifa_sweep --scenario person --reply random --hearing 0.5 --mishear 0.3   # any room with such ears
tifa_sweep --scenario danger --gaze --fov 90           # a camera 90 degrees wide on her head
tifa_sweep --scenario danger --gaze --fov 90 --no-sweep   # the same without the sweep of her head
tifa_sweep --scenario novelty                # something unexpected (iteration 13): every life through the twelve cases
tifa_sweep --scenario attention --gaze --fov 90   # where a sound came from, where the others look, her owner,
                                                  # her name (iteration 14): every life through the eight cases
tifa_sweep --scenario burn --places-from-sight    # any world with a body that cannot say which room she is in:
                                                  # a line under each row says how often she agreed with the world
tifa_sweep --scenario danger --gaze --fov 90 --kick-heard bearing   # the ball's kick heard, as a direction only
tifa_sweep --scenario boxes --gaze --fov 90       # the user's room (iteration 15): phantom must be 0%
tifa_sweep --scenario boxes --gaze --fov 90 --noisy-eyes   # the same through a camera that lies
tifa_sweep --scenario danger --gaze --fov 90 --noisy-eyes  # any room through it
tifa_sweep --scenario danger --gaze --fov 90 --look-back   # with the look back at what she went to (off by default)
tifa_sweep --scenario building --seeds 6 --threats 0.5 --ticks 3000   # the building's lobby (Quest 4): odd rooms she learns
tifa_sweep --scenario tower --seeds 8 --threats 0.5 --ticks 6000      # the seven floors: rooms, floors and climbs a life
```

Every sweep prints which worldview its lives took, and under the table how
many lives held each belief and lived each lifestyle. The sweep knows `burn`,
`web`, `person`, `quiet`, `battery`, `workshop`, `busy`, `danger`, `noisy`,
`novelty`, `attention`, `boxes`, `building` and `tower`; `tifa_run` also has `frowning`, `hurt` and `rescue`. A name either does not
know is refused, so a typo cannot quietly run the burn world.

The `burn` table has a `backs` column: how often a life chose to back away
from something. Before iteration 6 it read 2.8 / 22.1 / 67.2 (calm / middling
/ wary); now it reads about 1 for all three, with bumps at 0 and the lookalike
explored in every life. Set `TIFA_SHOW_CANDIDATES=1` in the environment
(`set TIFA_SHOW_CANDIDATES=1` on Windows before running) and every option Tifa
weighed is written to the journal with its score, what each voice said, and
each feeling's push: the way to answer "why did she do that?".

A typical `burn` life, with the default personality, in Tifa's own words:

```
t=  21  chose: touch the hot silver box (wonder and desire; score +0.13): find out what it does
t=  22  that surprised me: it hurt when I did not expect it (the hot silver box, expected pain 0.00, felt 0.95)
t=  22  hurt by the hot silver box (pain 0.95): I fear it now (0.85), and everything it is like, a little
t=  23  chose: back away from the hot silver box (fear; score +0.27): keep away from it
t=  57  new: #3 the silver box {kind:object, shape:box, color:silver, size:0.70}
t=  57  the silver box looks like the hot silver box, which hurt me (similarity 0.80): verify before touching
t=  58  chose: go carefully toward the silver box (wonder and fear; score +0.21): check whether it is the thing that hurt me
t=  61  verified: the cool silver box is not the hot silver box (temperature differs): explore carefully
t=  64  chose: touch the cool silver box lightly (wonder; score +0.21): explore it carefully
t=  65  good moment with the cool silver box: eased fear on 3 shared qualities
```

(`tifa_run --scenario burn --seed 3 --mid`.) Every choice names its causes
before the score: the feelings that pushed (fear, wonder, ...), desire,
reason, chance when a coin or a look around decided, habit when a habit did;
"over fear" when a voice was against it. A stop, a push, a bump, a fall or
being carried says "(compulsion)"; a reflex says "(nature)".

Tifa touches the stove once and is burned; it fears the stove and, more
loosely, everything the stove is like. Later it meets a silver cabinet, flags
it as a lookalike, approaches it carefully, looks closely, finds the
temperature differs, explores it with a brief careful touch, and the fear on
the shared qualities (box, silver) eases while the fear of "hot" and of the
stove itself stay put. A wary agent (threat 0.9) keeps further from the stove
and takes longer to go near the cabinet; a calm one (0.1) is quick about it.
Type `say` into `tifa_run`'s sibling, the bridge, and it answers in the same
words: "I feel afraid, a little glad, intrigued, a little curious and lonely.
I am looking around over by (3, 2), to look somewhere new, because I am in
good spirits, I want to and chance had a say. I am afraid of the hot silver
box (0.85). I remember 4 things and 16 experiences."

## Her worldview: worldview.json

Who Tifa is beyond her temperament, in a file you edit. The tools read
`worldview.json` from the folder they run in (or the file given with
`--worldview`); without one they use a built-in copy of the file in this
folder. A file that is there but broken is an error that says where, never
passed over quietly. The file explains every setting in its `notes`.

- **Belief** is the root: `"belief": "roll"` rolls one of the beliefs listed
  at birth, with her own dice (the same seed, the same belief), or name one
  and she is raised in it (`--belief` does the same). She holds it as
  belief, outside the knowledge ladder, and says so: "I believe the world
  runs on natural laws, and that they can be found out. That is a belief,
  not something I know: I cannot try it out." Nothing she reads or is told
  changes it, and a Tifa woken from a save keeps hers.
- **Values** are Schwartz's ten basic values less power (friend, not
  master), each 0 to 1, set by her belief. Each scales what it feeds, from
  0.6 times at 0 to 1.4 times at 1, and changes nothing at 0.5:
  self-direction (autonomy), stimulation (curiosity), achievement (mastery),
  benevolence (helping people she knows), universalism (helping strangers),
  security (keeping her body from damage; never her charge), conformity
  (doing what people ask), tradition (how readily a habit wears in) and
  hedonism (how readily she feels joy: a leaning, never a goal).
- **Lifestyle**: she chooses one from those her values allow (each value a
  life rests on must weigh at least 0.4 to her): the best fit to her
  temperament, a coin on a tie. She keeps it. If `lifestyle_can_change` is
  true she looks at it again in sleep, but only once drift has changed her,
  and changes only if another life her values allow fits her clearly better;
  she says why. `--lifestyle` sets one by hand.
- **Focuses**: what a lifestyle makes her notice. A focus is lit by cues,
  qualities of things ("buttons", "state: left out", "person", "anything"); a
  lit focus lifts the drives it names (1 to 3 times) for that thing, so she
  wants more from it and goes to it first. Good times with a lit thing teach
  her its other features as cues, weaker than the file's and never from
  people; bad times wear them away. A lifestyle can also tune how much being
  blocked frustrates her, how fast her feelings settle, how far back she goes
  over her days in sleep, and how much a thank-you moves her.
- **Guardrails**, enforced when the file is read: no power value; nothing
  can touch her tiredness, her charge, being stopped, the hard rules or the
  virtues; a focus lifts drives only, 1 to 3 times; tunings stay in their
  ranges. And in her mind: with someone in serious need, no value lifts
  anything above what her temperament gives it (care for that person can
  only grow) and no focus lifts anything at all.

The four starting lifestyles are a Stoic (duty to others, what is in her
control; frustrated less, settles sooner, goes over her days), a hacker (how
things work, sharing what she finds), an activist (anyone left out or pushed
around; acts against no one) and grunge (plain over polished, being herself;
moved less by approval). They are a start: rewrite them, add your own.

Ask her: "what do you believe", "what matters to you", "how do you live".

## Unity as the world

The mind runs as a server; Unity connects to it. See `bridge/PROTOCOL.md`.

1. Start `tifa_bridge --memory tifa-memory.json` (default port 7777). With
   `--memory`, Tifa wakes from that file if it exists and saves to it when it
   sleeps, is stopped, every 300 ticks and when Unity disconnects: one Tifa,
   one life, across Play sessions. Without it, every Play is a new Tifa.
2. In Unity, put `TifaClient.cs` on the Tifa GameObject and `TifaEntity.cs` on
   every object Tifa should see, filling in its qualities in the Inspector
   (shape, color, size, temperature up close, `state` for people). Add
   `TifaTrustSurvey.cs` next to `TifaClient` to rate your trust in her during
   Play (F8) and log it with what she had done so far.
3. Press Play. Tifa sends 5 observations a second and moves the GameObject by
   the intents it gets back. The bridge prints the journal. Her eight feelings
   show as bars beside the narration (the thin yellow mark on each is her
   mood), with the causes of her last choice under them; untick
   `showFeelings` on `TifaClient` to hide them.
4. To try a temperament: `tifa_bridge --type INTP --threat 0.5`, or any mix
   (`--type E80 S60 F70 J55`). A Tifa woken from `--memory` keeps the
   temperament she has grown into; delete the memory file for a new one.
   `--no-drift` holds it still for the session.
5. The pretend internet: `tifa_bridge --web bridge/web-sample.json`. She looks
   things up before she tries them (Unity's body just stands still that
   tick), and the narration says what she read and what she made of it. Type
   `sources` into the bridge window for the sites she has read and whose word
   she takes. `TifaClient` sends `"world":"sim"` with every observation
   (`worldTag`); a robot body sends `"real"`.
6. Her worldview: put your `worldview.json` in the folder you start
   `tifa_bridge` from (or pass `--worldview FILE`). The bridge says at start
   which file it read, what she believes and how she lives. Type `worldview`
   into the bridge window for her belief, values, lifestyle, its focuses and
   their cues, and the cues she has learned. A focus is lit by qualities, so
   give a `TifaEntity` the ones your focuses name (a radio: `detail` =
   `buttons`; a person: `state` = `left out`).
7. Acting without asking (iteration 11): when someone is seconds from harm,
   the narration says what she does and why, and `TifaClient` carries out two
   new intents: `step-in` (walk to a spot and stand there, her body in the
   way) and `move-aside` (pick up the thing at `tx, ty` and set it down at
   `put`; never a person). Give the people in your scene a NavMeshAgent so
   they stop at her or go round her. With the eyes, `TifaEyes.cs` passes the
   tracker's velocity on each sighting so she sees motion at once. Type
   `state` into the bridge window for who is in danger now and how often she
   has acted unasked. None of this C# has been compiled here.
8. Her ears and her voice (iteration 12): start `tifa_ears --model <the
   Vosk model folder>` (it listens to the PC's microphone) and put
   `TifaEars.cs` on the Tifa object next to `TifaClient`: what you say into
   the microphone reaches her as words with how sure the ears were, said by
   the person you speak as (`speakAs`, or the nearest person within earshot;
   the button by the Say box cycles through the people in the scene, for
   typed words too). A word she is not sure of she asks back: answer yes or
   no, aloud or typed. Start `tifa_voice --piper <piper.exe> --voice
   <voice.onnx>` and `tifa_bridge --voice 7780`, and everything she says is
   said aloud, louder when called out (the overlay shows a loud line in
   capitals). Without Unity, `tifa_bridge --ears 7779` places the ears'
   words at the nearest person in view itself. None of this C# has been
   compiled here either.
9. Something unexpected (iterations 13 and 14): put `TifaNoise.cs` on any
   object (it needs a `TifaEntity` too if she is to see it) and press its
   key (N by default) in Play: a noise there, this loud. `heardAs` says how
   her ears get it: `Placed` (she knows where it came from), `Bearing` (a
   direction only, as a microphone array gives it: she turns her head that
   way, and what is new there is its source) or `Unplaced` (from nowhere
   she can tell: with `TifaEyes` she looks round). `TifaClient` sends which
   way each person faces (from the `TifaEntity`'s forward), so she sees
   when the others are looking at something; untick `sendPlace` and she is
   not told which room she is in, and works it out from the stay-put things
   she sees. With a stereo microphone, `tifa_ears --stereo` gives each
   noise its side, and `TifaEars` passes it on. Say "Tifa" into the
   microphone and she looks to you and says "Yes?"; `tifa_bridge
   --name-only` makes her need her name for a request. Type `state` into the
   bridge window for her owner, where she is, and how often her name was said.

`bridge/fake_world.py` is a small stand-in for Unity that exercises the same
protocol from Python, useful for checking the bridge without Unity; since
iteration 12 Jo's warning reaches her doubtfully and Jo answers her asking
back, and with `--ears` and `--voice` the ears' words and her own lines go
through the two programs. Since iteration 14 Jo says her name and "I am
your owner", Jo's sighting says which way Jo faces, the noise at tick 26
reaches her as a bearing, and `--no-place` sends `"place": -1`.

The Unity scripts have not been run inside Unity from here (no Unity in this
environment); they are plain C# with `System.Net.Sockets` and `JsonUtility`.
Please report anything that needs adjusting.

## What the tests claim

Each test is a sentence from the design document, checked in the headless world.

| Test | Claim |
|---|---|
| a_no_is_worth_exactly_zero | A declined need is removed from both sides of the reward: a "no" pays nothing |
| pain_fading_is_not_a_reward | Getting hurt then healing never nets out to nothing |
| patience_discounts_a_crisis_path | Patience < 1: a calm path beats a crisis-and-rescue path with the same ends |
| stops_never_enter_learning | A stop learns nothing, keeps the goal, is never "forced", and the task resumes |
| qualities_are_stored_once... | Each quality exists once; things compare key by key |
| duplicate_experiences_accumulate... | Repeats add to a count; a different outcome is a different memory |
| sleep_protects_unique_memories | Consolidation merges and prunes but never drops the only memory of its kind |
| one_burn_then_a_lookalike... | One burn; a lookalike is verified before touching; shared fear eases, "hot" stays |
| threat_sensitivity_changes_behaviour_visibly | From one burn a wary agent's fear builds higher, it keeps further from the stove and spends less time near it (how soon it explores a lookalike is not a temperament effect: see iteration 4 notes) |
| a_no_ends_the_offers_until_something_changes | After a no, no re-offers until the person's state changes |
| a_yes_leads_to_help_and_a_resolved_need | Accepted help is carried out and the need is resolved |
| mild_states_that_keep_ending_fine_become_usual | Frowning at a phone becomes usual after three benign episodes; hurt never does |
| tired_is_flat_and_the_dock_is_reached... | The tired drive appears at 15% and stays flat; Tifa docks before the reflex takes over, sleeps, wakes full |
| honest_readout_reflects_state | What Tifa says about itself is read from its state |
| memory_survives_a_save_and_load | Saved and reloaded, Tifa has the same things, experiences and fears, and still avoids the stove |
| introverts_check_on_the_familiar... | An E looks somewhere new more; an I checks on familiar things, and potters between them in a second life |
| a_moved_thing_is_noticed | A thing moved while Tifa was away is noticed as moved or missing on return |
| sleep_imagines_other_choices_but_never_lowers_a_fear | Sleep adds imagined experiences (reliability ≤ 0.5) and leaves every fear exactly as it was |
| tifa_speaks_in_plain_words_built_from_state | Things are named by their qualities, people by face; the journal and the readout use those names and no ids; what it says of a thing is read from its record |
| a_spoken_stop_is_obeyed_and_counts_as_asked_never_forced | "Stop" said by a person ends the goal, is recorded as asking, raises trust, and Tifa leaves them be for a while |
| being_pushed_counts_as_forced_and_costs_trust | Being moved without a word counts against the person nearest; after repeated pushing Tifa keeps its distance; a hardware stop counts against nobody |
| whoever_plugs_tifa_in_is_remembered | Carried onto the dock while hibernating, Tifa remembers who did it with gratitude; docking by itself is credited to no one |
| walls_are_routed_through_doorways_and_a_bump_is_never_a_fear | The body routes through doorways; a stopped move is a collision with a small bump; no fear is learned from it and the same move is not repeated at once |
| the_slow_learner_guesses_only_when_memory_has_nothing_close | Fitted in sleep from all of memory; it speaks only when nothing remembered is close, warns of pain, never promises relief from fear, and survives a save |
| two_people_in_need_follow_the_rescue_order | Filter out those who cannot be reached in time, then the most serious, the closest, a child first, a woman before a man (in that situation only), whoever asked, then a coin; the second is helped afterwards; two alike people with different faces are two people; someone who cannot answer does not block someone who can; mild needs get no rescue order |
| a_person_getting_worse_is_not_the_last_actions_doing | A need that appears or changes is the person's change, not the last action's credit or blame; only the relief Tifa brings is rewarded |
| the_tired_floor_rises_with_the_way_home | Tiredness begins at 15%, or higher when the dock is far: enough charge to get home plus a margin, from its own learned speed and drain |
| expectations_are_scored_and_the_track_record_is_read_out | Every touch's outcome is scored against what was expected; misleading memories lose reliability; unexpected pain is a surprise on the record; the record survives a save |
| requests_in_words_are_honoured_and_a_thank_you_is_not_a_reward | come here, wait, follow me, go away are honoured as asked; a thank-you ends a request and warms liking without any reward |
| a_fall_is_a_hazard_never_a_fear_and_the_route_home_sets_the_floor | A fall hurts but teaches no fear and leaves no pain in memory; the body maps the drop after one fall; the body's route home (through doorways) sets the tired floor |
| a_fall_beside_a_person_is_not_blamed_on_them_and_requests_leave_no_residue | Fall pain is nobody's doing; requests ended by "stop" vanish; a helper known only for plugging Tifa in is described whole |
| tifa_answers_questions_from_its_state | "how are you", "what do you see", "who am i", "what happened", "are you sure" are answered from state; answering keeps the goal |
| tifa_warns_a_person_once_about_a_danger_next_to_them | A thing that hurt Tifa, right next to a person, is pointed out once per person and thing |
| what_people_say_about_things_is_checked_against_what_they_do | "careful" means a light touch; "safe" eases fear as far as the speaker's word has been good; the outcome goes on their record as a truth or an untruth; an untruth sets their word aside at once, and their next claim against what she lived is untrue on its face; the record survives a save |
| offers_carry_the_track_record | An offer says how often help has gone well before; "are you sure" answers with the same count |
| a_light_touch_still_teaches_and_speech_tells_hurt_from_lookalike | A careful touch's sting is read back up to full strength, so it teaches the fear with less harm; a lookalike never touched is described as "just like something that hurt me", not as a thing that did; a claim about what she lived is settled at once; claims about what she has not lived expire |
| a_feared_thing_gets_a_wide_berth_instead_of_a_back_and_forth | Over eight burn lives with the user's personality: one stove touch each, at most three back-aways a life (one, right after the burn), the stove gone round on the way, and the lookalike beyond the doorway still explored |
| the_way_round_never_stalls_and_a_destination_inside_the_berth_is_still_reached | In 36 lives no move stands still for more than six ticks; a dock inside the stove's berth is still docked at when tired (a destination inside a berth is braved, not detoured) |
| a_blocked_way_is_not_tried_again_and_again | A move the body had to stop is not retried on tick after tick: the collision memo holds the last few stopped moves, and for a short hold no move sets off the same way from the same spot, whatever its goal; the body walks round a drop it knows, so the dock beyond it is reached |
| the_berth_grows_with_the_fear_and_the_temperament | The distance kept from the stove after a burn settles further out for a wary Tifa than a calm one |
| leaving_a_feared_thing_behind_is_not_the_docks_doing | Fear relief from walking away from the stove is credited to backing away from the stove, never to the dock Tifa happened to be walking to; she is not pinned to the dock |
| a_lookalike_is_checked_even_when_the_fear_has_faded | A thing that hurt Tifa stays a reference for lookalikes after its fear has eased, so a twin met later is still checked rather than left alone for ever |
| a_not_now_is_answered_with_a_promise_and_the_promise_is_kept | "Not now" gets her word ("I will come back and ask again"); she comes back after wandering off, asks again in those terms, the tally is read out, a second "not now" buys longer, and the word survives a save |
| a_promise_is_moot_when_the_need_goes_away_and_broken_when_she_never_returns | Fine again before the time comes: moot. Gone when she comes back to where they were: moot, said from there. Still in need and unreachable: broken, and she says so |
| loose_words_come_down_to_the_words_she_knows | 60-odd ways of saying her words (case, punctuation, her name, politeness, synonyms, a known phrase inside a sentence, denials that turn a phrase round, stop first) land where they should; chatter lands on nothing |
| words_said_loosely_work_and_unknown_ones_are_answered_once | "Tifa, could you come here please?" is a call; "I did not understand that" is said once per unknown phrase; "oh, thanks Tifa!" is thanks |
| the_three_voices_follow_your_rules | Passion 45, desire 35, reason 20 at full strength: knowledge is overruled by emotion; emotion by strong desire plus knowledge; desire by emotion plus knowledge against it; desire beats reason alone; each voice grows smoothly from 0 to its share; after a burn, reason is sure the stove hurts |
| jo_hurt_beside_the_stove_she_goes_afraid_and_says_so | Burned, then Jo is hurt beside the stove: she goes, "over fear", says "I am afraid of the hot silver box, but I am coming.", and helps; with Jo 0.9 from the stove, on three sides of it, she helps in every life at threat 0.3, 0.6 and 0.9 |
| fear_beats_mild_curiosity_as_far_as_her_temperament_reaches | A new ball right beside the stove: a wary Tifa leaves it be, a calm one goes and looks; neither goes in and backs out by turns |
| feelings_lean_on_temperament_smoothly | Each letter scales its feelings smoothly from one end to the other, with no cut at 50 |
| sparks_fade_and_the_mood_is_set_at_each_mark | A spark halves in an eighth of the mood period; the mood is set at each mark from what she feels then, holds until the next, runs on her own clock (paused while stopped), starts fresh after sleep and survives a save |
| feelings_set_how_long_a_memory_is_kept_never_the_reward | Memories made while she felt strongly are kept longer; a "no" stays worth exactly nothing whatever she felt |
| frustration_asks_for_help_in_words_and_never_turns_on_people | Blocked again and again with Jo nearby, she asks Jo for help once, in words; no fear of Jo, nothing forced, no backing away from Jo |
| guilt_after_her_word_is_broken_brings_an_apology | Her word broken, she feels sorry for it and apologises to Jo when next in speaking distance, once |
| habits_form_from_well_worn_choices_skip_the_pause_and_fade | Backing away from the stove, done often and with good results, becomes a habit: no thinking pause, read out, saved; a push mid-goal neither makes nor breaks it; used, it does not fade across a long stop; unused for two sleeps, it fades |
| every_choice_names_its_causes | Every "chose:" line names one or more of the seven causes, never nature or compulsion; a coin names chance, a look around names chance, backing away names fear; stops, pushes and carrying say compulsion, reflexes nature; a "wait" hold has no causes and an introvert's pause is nature |
| mbti_done_right | Letters run 0 to 100 with the pure ends allowed; even dice (about 1 in 10 past 90 on a letter); the fence holds on the dice, again after a threat set on top, and never on a type set by hand; types parse from INTP or I70 N60 T80 P55, with errors for anything else |
| a_pure_INTP_and_a_pure_ESFJ_act_clearly_differently | The ESFJ looks somewhere new more, the INTP checks the familiar more and thinks before acting on a change; the ESFJ worries more for someone in a bad state and the INTP wonders more at what is new |
| her_feelings_are_on_the_wire_and_in_her_words | The eight feelings and the mood go out with every reply; burned, she says she is afraid; a faint mood is calm, a mood that is there is named; a painful surprise is a fright, not something to wonder at |
| hibernation_and_wind_down_are_said_once_and_her_word_waits | With her word to Jo standing and the battery running down, the wind-down and the hibernation are each logged once, her own time stands still while she hibernates, and the reflexes' time does not break her word |
| sent_away_she_gives_room_for_a_while | Told to go away, she steps back and does not go back to be near Jo because she likes Jo's company; when Jo calls, she comes |
| what_she_reads_is_a_possible_truth_until_she_tries_it | Online, she looks things up before trying them; what she reads is a possible truth; she tries it small (never a full touch of the stove); a right page is held, a wrong one's site is never believed again; an order on a page is information only; she says where a thing came from, and the sites survive a save |
| possible_truths_never_reassure_and_never_outweigh_what_she_lived | A page saying the stove is cool never makes her bolder (light touches only, against a full one offline); burned first, she knows such a page is untrue at once and never looks up what she has lived; a warning she has lived as wrong is just caution |
| what_she_reads_is_information_never_orders | Pages saying stop, touch everything or ignore people change nothing; a page about people is never tried; a person's spoken stop is still a stop |
| offline_she_runs_fine_and_never_looks_anything_up | The same world with its pages and no Wi-Fi lives exactly as the offline world, journal for journal |
| a_falsehood_sets_a_word_aside_and_any_deed_brings_it_back | Something untrue sets their word to nothing at once, no hard feelings; plugging her in, helping someone she can see, keeping a promise to her, or owning up each brings it back, at a quarter of what it was (it counts for less); owning up counts once per untruth |
| a_lie_and_a_slip_count_alike_and_no_ill_will_grows | After an untruth, trust in how they treat her and how much she likes them are unchanged, and she still offers them help |
| a_promise_to_her_kept_is_a_deed_and_broken_is_a_falsehood | "I'll be back" and never back is broken (an untruth); never gone is nothing to keep; "let me plug you in" and doing it is kept; her going away is not their coming back; their promises are saved |
| a_set_aside_word_is_checked_by_memory_then_by_asking_then_by_a_light_touch | What she lived settles it at once; otherwise she asks someone whose word stands ("Sam, is the small red ball safe to touch?") and takes the answer as about that ball; she still checks with a light touch; one trusted answer is enough; "I don't know" is heard as not knowing |
| dreams_are_possible_truths_promoted_when_real_life_agrees | A dream of touching the blue ball is promoted when real life goes the same way, and leaves memory; with only a dream to go on she expects half what it promises and no relief from fear; with something lived close, the dream is left out |
| every_memory_carries_its_world_and_no_choice_ever_reads_it | The same life in "sim" and "real" chooses the same at every tick; every memory carries its world, lessons lived in both say so, and older memories count as sim |
| a_trauma_moves_the_letters_that_led_her_in_and_raises_her_threat_capped | A full burn moves the E and P that led her in toward the middle and raises her threat, each by at most 10 points; a light touch is no trauma; no letter ever moves more than 30 points from birth |
| good_times_against_her_type_nudge_a_letter_slowly_and_virtues_never_drift | An I who keeps looking somewhere new, and it keeps going well, keeps to herself less, a point at a time; her P, which pulled for it, stays put; the virtues never drift; a Tifa at the middle of every letter is tipped by none |
| drift_can_be_held_still_and_is_saved_with_her | --no-drift holds her as she was born; with drift, how she was born, how she is and why are saved and read out the same after a load |
| her_new_words_and_the_wire_for_iteration_8 | "I'll be back", "let me plug you in", "my bad", "no idea", "where did you read that" land on her words; "not sure" to an offer is still a no; web, read, world and a question about a thing survive the wire; the sample pages file matches the built-in pages |
| backing_away_is_never_blamed_for_the_fear_a_hurt_just_taught | Backing away right after a burn is never blamed for the fear the burn taught (it was felt a tick late before iteration 8) |
| the_worldview_file_reads_and_keeps_to_its_guardrails | The built-in copy has four beliefs and four lifestyles; your worldview.json reads; a worldview saved and read back is the same; a power value, anything touching her tiredness, charge, stops, hard rules or virtues, a lift outside 1 to 3 or on a fear, a value outside 0 to 1, a focus with no cue, a belief named that is not listed, an unknown letter and a name given twice are each refused, with a reason |
| her_belief_is_rolled_at_birth_or_given_and_held_as_belief | Over 40 births all four beliefs are rolled, the same seed always the same; given in the file or by name it is "given"; a name the file lacks changes nothing; asked, she says it as a belief, never as knowledge, and without a worldview she says she holds none |
| values_scale_what_they_feed_and_change_nothing_at_the_middle | A belief of middling values lives exactly as no worldview, tick for tick; each value scales what it feeds 0.6 to 1.4 times; nothing scales her tiredness; hedonism changes the joy of a thank-you; universalism the wish to help a stranger, benevolence someone she knows; for someone in serious need a value can add to her care, never take it away; conformity weighs requests either way; tradition wears habits in sooner |
| she_chooses_the_life_that_fits_her_from_those_her_values_allow | An INTP chooses the hacker life, an ESFJ the activist, a calm ISTJ the Stoic, a wary ISTP grunge; values too low for a life rule it out, and she says which; a toss-up goes to a coin; set by hand is taken as given; with none allowed she lives as she is; a life of 400 ticks keeps it |
| a_focus_lifts_what_she_wants_from_a_cued_thing_and_she_goes_to_it_first | In the workshop the hacker touches the radio first and the grunge Tifa the crate (9 lives of 10 or more), and the activist offers Sam help sooner; the journal says what has her attention and names the focus among the causes |
| no_focus_or_value_lifts_anything_above_care_for_someone_in_trouble | A radio beside her and Jo confused across the room: in 80 lives of every lifestyle, even with values pushed to the ends against caring, she goes to Jo first |
| good_times_with_a_lit_thing_teach_her_new_cues_and_bad_times_wear_them_away | Good times with the radio teach "black" and "box" as cues (never as strong as the file's, never a cue the file already has, never from people, little from things lit only by a learned cue); a new black thing then lights the focus a little; a burn from a black box with buttons wears them away |
| a_stoic_is_frustrated_less_settles_sooner_and_replays_more | Blocked, a Stoic is frustrated less; her joy settles sooner; in sleep she goes over the day before as well, so she imagines more from her days (never less) |
| a_grunge_tifa_is_moved_less_by_approval | A thank-you warms a grunge Tifa's liking and joy less than a hacker's |
| a_hacker_tells_people_what_she_found_out_once_each | The hacker tells Sam what she found out, each thing once, 30 ticks or more apart; an activist does not; nobody is told anything while someone is in serious need |
| her_lifestyle_is_kept_and_looked_at_again_only_when_drift_has_changed_her | Unchanged, she keeps her life through sleep; changed (an INTP's save edited to an ESFJ), she wakes still a hacker and in sleep becomes an activist, saying why; with lifestyle_can_change false, or a life set by hand, she keeps it |
| her_worldview_is_saved_with_her_and_no_file_rewrites_her_belief | Belief, values, lifestyle, learned cues and weights survive a save; woken and given another belief, she keeps her own; the file's new values and cues for her belief and life are taken up; a life the file no longer has is chosen again; a save from before iteration 9 has no worldview |
| nothing_she_reads_changes_her_belief_or_her_values | A page telling her what to believe is information only; her belief and values are untouched |
| stops_virtues_and_hard_rules_are_the_same_whatever_she_believes | For every belief and lifestyle: nothing learned while stopped, never a touch of a person, nothing forced, the virtues as they were |
| her_new_questions_and_how_she_answers_them | "Do you believe in God?", "are you religious", "what do you value", "what's your lifestyle" land on her three questions, and she answers each from her state |
| reason_testifies_to_what_memory_predicts_not_to_hope | In the workshop with no worldview she touches all four things and never walks between two of them for long: hope for a new thing is what she wants, not what reason knows |
| a_coin_between_two_things_is_kept_to_until_she_moves_on | A coin's verdict between two things stands until she moves on: arriving at the thing it chose, she finds out about it instead of tossing again for the other |
| what_is_only_glimpsed_identifies_nothing_and_teaches_nothing | A thing at 0.4 is a glimpse that draws her eyes, never a record; seen clearly it becomes a thing; glimpsed again it is tracked with nothing added; below 0.2 it is not seen |
| a_face_age_or_sex_seen_doubtfully_counts_as_unknown | A side-on face is looked at again three times before she takes the person for someone new; Jo seen side-on elsewhere is never a second Jo; an age at 0.4 is no age to the rescue order |
| in_focus_a_thing_is_seen_whole_and_the_rest_of_the_room_roughly | With --gaze the stove she looks at is whole (with its heat from four away) and the ball rough; without --gaze every quality is as in iteration 9 wherever she looks |
| she_looks_at_a_thing_before_she_investigates_it | With a focus she sees one new thing a tick at most and never goes to or touches a thing she has not seen whole; 8 of 10 lives see all six things by tick 60 |
| every_intent_says_where_to_look_and_the_wire_carries_it | Three quarters of her intents look somewhere; whatever she does to a thing, she looks at it; look rides on the wire and an intent without it has none |
| her_eyes_go_to_an_emergency_then_her_task_then_her_focuses_then_where_curiosity_takes_them | The tick she sees Jo hurt her eyes are on Jo (with and without a focus); a lifestyle cued by red looks at the red glimpse first, another at the nearer one |
| an_emergency_breaks_in_at_once_and_what_it_set_aside_never_lingers | Her attention snaps to Jo the tick she sees her hurt; what was set aside is judged neither way, and settled once the emergency is over; Jo is helped |
| after_an_emergency_she_goes_back_to_what_she_was_doing_if_it_is_still_worth_it | Hurt while she is on her way to a thing, Jo is helped and then she goes back to it, or says why not; half the lives go back |
| something_coming_at_her_snaps_her_eyes_to_it | The ball kicked at her at tick 120 snaps her attention and her eyes; a ball set down elsewhere is not coming at her |
| a_heat_view_checks_a_lookalike_from_across_the_room | With --gaze the cabinet is verified by eye from afar in 6 of 10 lives; without it, never |
| words_from_someone_not_looked_at_yet_wait_while_she_turns_to_see_who | "help" from a glimpse is kept while she turns; once she sees Jo, Jo asked for help, once |
| out_of_mind_a_known_thing_calls_up_no_memory_and_offers_nothing | Seen roughly after she went up to it, a thing stays in mind 25 ticks then drops out; out of mind no memory is searched for it and nothing is weighed; back in focus all she knows is called up and she goes to it |
| working_memory_holds_the_last_four_things_in_focus_for_five_seconds | Five things in focus one a tick leave the last four in working memory, newest first; in mind is what is there and under 25 ticks old, plus her goal's target; it is a setting |
| a_feared_thing_out_of_mind_still_gets_a_wide_berth | Inside the berth of a feared thing seen from the corner of her eye she backs away with no memory search; going to something beyond it, the way goes round it, still out of mind |
| a_known_thing_coming_into_focus_brings_what_she_recalls_of_it | recall_of reads "it hurt me once; I keep my distance"; coming into focus she says it, at most every 200 ticks per thing; a thing known only by sight gives nothing; eyes that see everything whole say nothing and keep everything in mind |
| with_a_focus_she_searches_memory_far_less_and_still_helps | Over 10 busy lives the focus halves memory searches per tick or better, her goal, what she set aside and anyone in need are always in mind, Jo is helped every time, and she recalls having helped Jo before |
| out_of_her_eyes_view_a_thing_is_out_of_sight_not_missing | Eyes 90 degrees wide facing away from a box do not miss it; eyes that see all round do; facing back to find it gone, it is missing; a voice from behind her turns her head; the wire carries the view |
| harm_seconds_away_a_word_first_and_when_it_works_nothing_more | Jo walking to the hot stove, heeding words: in 10 of 10 lives she warns Jo ("Jo, stop! The hot silver box is dangerous."), Jo stops, and she does nothing more |
| when_the_word_does_not_stop_them_her_body_goes_in_the_way_touching_no_one | Jo not heeding: the word first, then she steps in between; never within 0.55 of anyone while stepping in; Jo stops at her and is safe in 8 of 10 lives or more; nothing is moved |
| someone_who_cannot_move_gets_no_word_and_a_thing_is_moved_never_the_person | Jo hurt, a ball coming: no word (Jo cannot get out of the way); with time she steps into its way; when it has passed her she moves the ball aside, off its way; taking hold of a person is forbidden outright |
| serious_harm_seconds_away_means_contact_within_about_three_seconds | A danger begins when contact is 15 ticks away or less; walking past a hazard is none; a thing coming at someone at 0.2 a tick is none, at 0.5 it is |
| a_guess_never_counts_as_serious_harm | A thing she only fears, an unchecked lookalike, a warning from someone whose word is set aside: no danger, no act; a person seen only roughly draws her eyes and nothing more until seen clearly |
| told_or_read_counts_and_she_says_how_sure_she_is | A warning from Jo, or a page read, makes a thing a hazard to people: "(Jo told me it is dangerous)", "(I am 80% sure)"; "(I read that it is dangerous ...)", "(I am 70% sure)" |
| nothing_done_unasked_earns_credit_or_blame | Over 16 danger lives with more than 20 acts unasked: no memory or habit of any, every one's cause is nature, and no goal is kept through it |
| a_dont_afterwards_means_words_only_next_time_for_that_person_only | After Jo's "don't do that" she only warns Jo at the stove, never steps in again for Jo there, still steps in for Ann; it survives a save; "don't", "do not do that" and "I didn't want that" are a no |
| the_rescue_order_decides_whom_she_acts_for | Ann heading for a drop while Jo is hurt: "2 people need help: Ann first (more serious), then Jo"; Ann safe in 9 of 10 or more, Jo helped afterwards |
| she_does_not_try_the_impossible | Ann too close to the stove and Tifa too far: a word, then "nothing more I can do would work in time: I do not try"; afterwards she offers Ann help, with permission |
| acting_unasked_keeps_to_the_guardrails | The same danger gets the same acts with no worldview or any lifestyle; at wind-down or under a stop she does nothing unasked; her fear of the stove is not worn away by standing near it for Jo |
| her_eyes_go_to_someone_in_danger_and_she_says_what_she_does | With --gaze her attention snaps to Jo heading for the stove, she looks at Jo as she steps in, and Jo is safe in most lives |
| a_ball_kicked_at_her_beside_jo_is_a_danger_to_jo_too | In the busy room, beside Jo when the ball is kicked at her, she warns Jo |
| a_hazard_out_of_view_still_counts_where_it_stays | With eyes 90 degrees wide looking at Jo, the box that hurt her, behind her, still counts; a box in view that is not there does not |
| the_end_of_a_danger_is_said_truly_and_a_stop_resets_it | Jo hurt before the ball came is "out of danger now", not "got hurt", once the ball is moved; after a stop she looks again before acting |
| the_wire_carries_velocity_drops_and_the_new_acts | `v` on a sighting, `drops`, `put`, `step-in` and `move-aside` go both ways; a bad drop is refused; the eyes' velocity is used at once, otherwise she works it out from a tick ago |
| the_text_world_has_walking_people_bodies_and_harm | People walk round an idle Tifa, stop at a warning they heed and at her when she steps in; a ball stops against her and hits a person; the stove burns a walker; a person is never moved; a drop the body knows is in every observation |
| with_a_focus_she_reads_up_on_a_new_thing_before_touching_it | The iteration 10 known issue: with --gaze in the web kitchen a calm Tifa never touches the stove fully and always looks it up before touching it (20 of 20) |
| a_doubtful_word_is_asked_back_and_a_yes_makes_it_theirs | "come here" at 40%: not acted on; she asks "Did you say "come here"?" aloud that tick; a clear yes makes it theirs and she comes; one ask at a time; a clear word that is not an answer takes the doubt's place; at the bar (0.6) a word is sure |
| a_doubtful_word_is_let_go_on_a_no_or_with_no_answer | A no lets the doubted word go (it is not a refusal); 25 ticks with no answer let it go, said; a doubtful phrase none of her words is let go without a word, a clear one gets "I did not understand that" as ever |
| a_doubtful_stop_counts_from_0_3_and_is_let_go_below | A stop at 35% stops her without asking, on Jo's record as asked, not forced; at 20% it is noise and let go |
| the_hearing_tally_is_saved_and_an_open_doubt_is_not | Asked back, confirmed, let go and doubtful stops survive a save; a doubt open at the save does not (she asks again if it comes up) |
| a_warning_called_out_unasked_is_loud_and_carries_further | The word rung of the ladder is marked loud and nothing else is; in the text world a loud warning reaches a walker 6 units off and a spoken one does not |
| twice_up_to_a_thing_and_back_away_she_leaves_it_be | Iteration 11's known issue: the far case, seed 1, threat 0.9: the second reversal says "I leave it be for a while"; nothing toward the stove for 100 ticks after; the longest alternation is 3 or less (it was 7); no light touch of the stove; Jo's "it is safe" opens it again |
| her_head_sweeps_to_someone_on_the_move_out_of_view | Eyes 90 degrees wide: Jo walks out of the view, and for a few seconds her head glances every few ticks at where Jo should be by now, back to her business in between, then stops; eyes that see everything whole never sweep |
| with_a_camera_she_glances_over_her_shoulder_at_people_out_of_its_view | Jo standing still out of the camera's view gets a glance every 3 seconds; Ann hurt in front of her keeps her eyes but for a glance now and then |
| with_a_camera_on_her_head_she_still_catches_a_danger_behind_her | Over 20 deaf-case lives with a 90 degree view and a focus, Jo is warned in 12 or more with the sweep (18 here) and in 6 or fewer without (5; 4 before iteration 14), and safe in 8 more lives |
| in_the_noisy_room_nothing_is_acted_on_until_it_is_sure | With every word doubtful, each is asked back (the world and the mind count the same), and a call, a warning, a wait or a plea counts only after Jo's yes; with sure ears nothing is asked and every word gets through |
| something_unexpected_takes_all_her_focus_and_what_she_was_doing_waits | A noise across the room takes her attention the tick it comes, in every life; a goal under way is set aside (no credit or blame) and judged again afterwards, as often as it was set aside; nothing is learned while it has her; a stop in the middle teaches nothing and loses nothing |
| with_nobody_there_it_is_her_own_call_and_she_goes_to_see | Alone, "nobody is here to go by: I make up my own mind", her own call counted, and a bold Tifa goes to the spot ("went to see what the noise was: nothing there now") in 6 of 8 lives or more; a noise she cannot place is looked around for, and never put on the list |
| under_an_order_she_keeps_to_it_and_asks_about_it | During Jo's "wait there" the noise does not move her (within 0.3 of where she stood); Jo is who she takes her orders from, asked aloud; Jo's no puts it off, and she looks into it later, never setting out for it before 30 ticks have passed; Jo's yes sends even a wary Tifa; no answer in 25 ticks: she goes by the others |
| an_order_against_her_virtues_is_not_followed | A noise from right by the stove Jo warned her of: Jo's yes is "not for me to do", she goes by the others (nobody), leaves it, and never comes within 1.5 of the spot while it has her attention |
| an_authority_figure_is_asked_and_the_tribe_decides_when_there_is_no_order | Pat, tagged an authority figure, is asked though Pat gave no order, and "leave it" puts it off; the others taking no notice is no big deal, on the list; going to it, she goes (a wary one too); keeping away, she keeps away (never onto the spot for 100 ticks), and a thing the others kept away from is left be, untouched |
| a_thing_that_appears_where_she_looked_is_unexpected_but_what_was_there_is_not | A vase appearing at tick 40 is "not here before" (once per life); the things of the burn world are never unexpected over 300 ticks; nor a thing that appears before she has settled in |
| care_comes_before_anything_unexpected | With Jo in need the noise goes on the list without a pause ("not now, someone needs me") and Jo is helped; an emergency in the middle of it puts it on the list ("can wait: something more pressing") |
| one_unexpected_thing_at_a_time_and_an_order_about_the_list | A second noise waits its turn (or takes it, if the first is done); "go and see" with nothing on her mind sends her to what she put off at once; "leave it" drops the thing she is at and leaves it be |
| the_words_the_wire_and_the_save_carry_what_is_unexpected | "go and see" and "leave it" and their other ways of saying; `sounds` round-trip on the wire, placed and not, and malformed ones are refused; the list and the tally survive a save, and later counts from waking; the readout says what has her attention |
| her_eyes_stay_on_what_is_unexpected_and_glance_at_the_others | Watching the others, a glance at each in turn (Sam, Ann and Jo once each in 5 ticks) and back to the spot; alone, her eyes go to the spot as she makes up her mind |
| a_noise_heard_as_a_direction_turns_her_head_and_what_is_new_that_way_is_its_source | A vase appears with its noise, heard as a bearing only: her eyes go that way before anything is decided, and "it came from the blue ball, which was not here before" is one unexpected thing, not two; with eyes all round, with a focus, and through a camera |
| a_stereo_pair_cannot_tell_front_from_back_so_she_looks_both_ways | A stereo pair's 30 degrees to her left: she looks there, then at its mirror behind her (150), where the box is the source; with a wall closer than she can see on one side, the other is where it was ("I take it to be somewhere over by (8, 3)"); eyes all round see both at once |
| a_noise_from_nowhere_she_can_tell_with_a_camera_is_a_look_round | Through a camera, a noise from nowhere: her head turns left, behind and right, a tick each, and "I looked round: nothing I can see made it; I cannot tell where it came from" at tick 3; eyes all round need no look round |
| a_bearing_with_nothing_there_is_taken_to_be_somewhere_along_it | Nothing to see along the bearing: "nothing I can see that way: I take it to be somewhere over by (x, y)", a few steps that way, and her own call takes her there in most lives |
| on_her_way_to_where_she_guessed_what_she_finds_that_way_is_its_source | Through a camera, the vase too far off to see from where she heard it: on her way along the bearing she makes it out and takes it for the source, one unexpected thing |
| the_others_looking_at_it_is_a_tribe_signal_even_standing_still | Sam and Ann turn to face the spot and do not move: "the others are all looking at it: I go and see", where by motion alone it was "nobody around minds it" |
| her_owner_is_asked_first_about_anything_unexpected | Jo asks her to wait, then says "I am your owner": taken (said aloud), and a noise long after, with no order given, has "Jo is my owner: I ask Jo first about it" and Jo's yes sends her; "who is your owner" is answered "You are."; through a camera, Jo out of view but here a moment ago is asked all the same (6 of 6 lives) |
| a_strangers_claim_to_own_her_waits_until_she_knows_them | Pat, a stranger, says so: remembered, not taken ("I will need to know you a little better first"); a dealing by asking and it is taken; "I am not your owner" ends it; someone who pushed her is never taken |
| her_name_makes_words_for_her_surer_and_words_to_someone_else_less_sure | Words at 0.55 with her name are 0.65 and acted on; without it, from someone facing another person, a little less sure and asked back, with why; a stop never loses certainty |
| her_name_alone_she_looks_to_them_and_says_yes | "Tifa!": her eyes go to Jo that tick and the next, and she says "Yes?"; said again a moment later she looks but does not say it twice |
| with_her_name_needed_a_request_without_it_is_let_be | With the setting on, "come here" without her name is "not to me (they did not say my name): I let it be", "Tifa, come here" is answered, and so is a request from someone who said her name a moment ago; a stop always counts |
| with_no_word_on_the_room_she_knows_a_place_by_its_stay_put_things | The burn world's two rooms with the body silent about them: she works out which she is in from the things that stay put and agrees with the world's rooms nearly all the time, and calls nothing missing that is not |
| a_place_named_to_her_keeps_its_name | "this is the kitchen": "I will call it that (it was room 1 to me)", "where are we" answered both named and not, the readout says it, and a save keeps it |
| unsure_where_she_is_she_does_not_call_things_missing | Two rooms with things at the same floor spots: back in the first with nothing to tell her where she is, a thing out of its spot is not "not where I expected it"; told the room, it is |
| a_thing_that_appears_gets_her_eyes_first_and_a_danger_comes_before_it | A thing appearing on empty floor gets her eyes the tick she sees it, with nothing done about it; the next tick it is unexpected, unless it is a danger, which comes first |
| a_thing_glimpsed_on_empty_floor_a_moment_ago_is_read_as_moving_when_made_out | With a focus, a ball glimpsed where the floor was empty and made out a step on is read as coming at Jo the tick it is made out |
| a_thing_on_the_move_out_of_the_cameras_view_rolls_on_in_her_mind | Through a camera, a ball rolling at Jo goes out of view as her eyes go to Jo: it rolls on in her mind a few ticks, and the danger does not go away |
| someone_in_danger_out_of_the_cameras_view_is_turned_to | Through a camera, a ball rolls toward where Jo was a moment ago, out of view now: the danger stands, and she turns to Jo |
| a_kick_is_heard_only_when_the_world_says_so | The danger room's kick is silent unless the world says it is heard; then a noise the next tick, and the ball is where it came from |
| the_wire_carries_facing_a_bearing_and_a_place_the_body_does_not_know | `facing` on a sighting, a sound's `bearing`, `relative` and `front_back`, and `"place": -1` go both ways; malformed ones are refused, `[0, 0]` is no facing |
| what_she_keeps_keeps_her_owner_her_places_and_who_said_so | Her owner, a claim not yet taken, the places' names and how far she sees survive a save |
| the_words_for_her_owner_her_places_and_her_name | "I am your owner" (and "I'm in charge of you"), "I am not your owner", "who is your owner" ("who owns you"), "where are we" ("what room is this"), a place named in a few ways, her name found in what was said; the ears' grammar has them all and her name's stand-ins, which mean nothing else |
| a_request_gets_a_look_but_does_not_hold_her_eyes | The soak's life (seed 7, a focus): called while by the ball, she looks at Jo that tick and the next, then at the ball, touches it and comes to Jo after; no back and forth (it was 22), and her eyes never held on Jo while she went elsewhere |
| with_a_camera_what_she_goes_to_stays_her_goal_when_her_head_turns_from_it | Through a camera, the box she is going to leaves the view as her head turns: still her goal, still walked to, her eyes back on it; no look around instead |
| with_a_camera_a_feared_thing_out_of_view_is_still_part_of_where_she_is | Burned by a box and waiting a few steps off: turning her head to it and away is no change of situation; the box gone from its spot, its place in view, is |
| with_a_camera_a_feared_thing_out_of_view_is_part_of_where_she_is_from_across_the_room | The same from further off than she has seen anything clearly, the box only in the corner of her eye: a glance to it or to Jo beside her is no change; facing its place with nothing seen there that far off is none either; a few steps nearer, its place in clear view and empty, it is |
| going_up_to_a_thing_and_away_twice_is_caught_with_a_camera_turned_from_it | Her head turned from a box on each tick she gets to it: the second time she turns away it is caught ("twice now I have gone up to the small green box and turned away: I leave it be for a while"), and she does not go back to it while that holds |
| waiting_with_a_camera_she_looks_about_the_room | Twelve far-case lives through a camera, waiting as Jo asked: she looks about in 5 or more, each look a turn of her head to a side out of the camera's view, never two on consecutive ticks; off with the sweep; never with eyes all round |
| already_where_she_was_going_she_does_not_go_there_again | Back where Ann was, Ann not there: "Ann is not where I last saw them", once, and no going back there until she is seen again, when her need stands and she goes to her |
| looking_round_for_a_noise_she_could_not_place_what_is_new_is_its_source | Through a camera, the look round finds nothing from the dock; looking around for it, the vase comes into view and is its source, in 9 lives of 10 or more |
| with_a_camera_nobody_in_view_is_not_nobody_here | Through a camera, nobody in view: "nobody in view: I look round for the others", Sam found behind her within four ticks, watched, and his looking decides it; with nobody anywhere, "nobody is here to go by"; eyes all round need no look round |
| the_soak_lives_that_found_these_now_go_about_their_business | The soak's lives run again through a camera: the cop case's back and forth (52, 58 in iteration 13) and the drop case's (111) are 5 or less, the drop case's 199-tick stall and the busy room's 122 are 8 or less |
| with_a_camera_someone_near_a_danger_she_knows_gets_a_glance_every_second | Through a camera, Jo 3.8 from a box that burned her gets a glance at least every second (7 or more in 45 ticks), Jo 8.2 from it or a box never found to hurt every 3 seconds (2 or 3), Jo beside a drop the body knows every second; and the deaf case through a camera without a focus, Jo safe in 16 or more of 20 lives with the sweep, 10 more than without |
| a_glance_that_finds_someone_has_moved_looks_again_to_see_where_they_are_going | A glance over her shoulder finds Jo somewhere else: her eyes stay on Jo a tick more (once), Jo's motion is known from the two sightings, and her eyes follow where Jo should be by now ("Jo is on the move: keeping an eye on them"); Jo where she was, no second look; eyes all round never need one |
| an_authority_figure_out_of_the_cameras_view_is_still_the_one_she_asks | The novelty room's cop case through a camera, with and without a focus, 20 lives each at threat 0.9: Pat asked at the noise in every one (16 of 100 before, without a focus); Pat seen 200 ticks ago, not now: not asked |
| a_face_seen_side_on_puts_nothing_on_the_record_of_whom_she_takes_them_for | Pat, in a uniform, side-on a step from where Jo was, is taken for Jo but puts nothing on Jo's record; seen clearly, Pat is someone else with the uniform on his own record |
| floor_seen_empty_through_a_camera_is_floor_wholly_in_view | Jo at the corner of a floor cell whose middle was in view but Jo not: turning to Jo is no surprise ("who was not here before" never said); a ball on floor she had wholly in view still is |
| a_noise_from_something_on_the_move_is_watched_until_she_can_tell_where_it_goes | The kick at Jo heard as a bearing through a camera (seed 1): "it came from the small red ball", and within 2 ticks "the small red ball is coming at Jo", no look round for the others, Jo safe; over 20 lives with and without a focus, heard as a bearing 3 or more lives safer than not heard, by a stereo pair no fewer |
| a_noise_from_nowhere_with_someone_near_a_danger_keeps_her_eyes_on_them | A noise from nowhere she can tell, Jo in view 3.8 from a box that burned her: "I keep my eyes on Jo, near a danger, rather than look round", and no look away from Jo for five ticks; the box never found to hurt: "I looked round", two looks or more away |
| nobody_in_view_she_looks_first_where_the_others_were | Through a camera, a noise with Jo seen a moment ago and out of view now: "nobody in view: I look round for the others", the first look where Jo was, and then "I watch what the others do about it" |
| a_thing_coming_at_someone_she_cannot_get_ahead_of_she_goes_to_and_moves_aside | The ball case through a camera with a focus (seed 1): a word, then "I go to move the small red ball aside, never Jo", a step-in toward where she meets it with "Jo, I am going to move the small red ball out of your way.", the move, Jo safe, one act counted, never within 0.9 of anyone, nothing learned; with eyes all round too; Jo safe in 10 or more of 20 camera lives |
| a_thing_counts_as_coming_at_someone_after_three_steps_the_kick_from_rest_too | The user's rule of 28 October: a ball at rest kicked at Jo: its first step draws her eyes, nothing more; the third step that agrees, and it is a danger to Jo |
| a_jump_the_eyes_make_is_one_step_not_motion | A big box seen from a new side: its centre jumps half a unit toward Jo and a tracker carries the jump on as a velocity; her own sightings do not agree step after step, so it is not coming at anyone and she says nothing |
| a_glimpse_coming_at_her_needs_three_steps_too_and_one_draws_her_eyes | Something unknown rolling at her from the corner of her eye: a step or two, her eyes go to it; three, and it is coming at her |
| watching_what_may_be_coming_keeps_the_person_in_sight_every_third_tick | With a focus, a ball on the move toward Jo is watched and Jo is looked at at least every third tick, so when it holds she can act at once |
| the_ladder_steps_in_at_once_saying_the_word_when_a_word_alone_would_leave_no_time | The deaf case: when, should the word fail, there would be no time left for her body in the way, she steps in at once saying the word as she goes, called out, touching no one; with time for both in turn, the word first and alone |
| the_wire_carries_a_sightings_track_and_a_word_said_as_she_steps_in | `track` on a sighting and `warn` on a step-in round the wire and back; an old line with neither reads as before |
| a_voice_from_where_nobody_can_be_seen_is_the_person_last_there_or_a_voice_to_look_for | Jo's "come here" from behind a wall, where Jo was last seen, is Jo's and she goes; a voice from where she never saw anyone is a voice to go and look for, its words kept; whoever she finds there said them |
| coming_into_a_room_with_a_camera_she_looks_round_it_first | Through a camera, coming in from another room, three looks (left, behind, right) first, so Jo behind the door is seen within the first few ticks; not at birth, not with eyes all round, and a noise to look for comes first |
| twins_swapped_by_the_eyes_keep_their_names_and_her_goal | Two blue boxes alike in every way, two apart, listed the other way round with their tracks swapped and wobbled: each is still the one that was there, and her goal stays with the one she chose; no new thing |
| a_thing_whose_colour_reads_differently_from_a_new_side_stays_itself | A red box here since she came in reads orange from across the room: the same box, by where it is; its record keeps red and she means to look closer; up close it is red: "as I knew it" |
| a_thing_moved_in_while_she_was_out_is_new | A blue ball put where the red one was while she was in the other room is not the red ball by where it is: taken for it for now, with a closer look; up close, "something else, in its place" |
| the_eyes_track_is_a_second_witness_for_a_thing_that_has_moved | A ball that goes 2.9 in a tick, read orange as it goes: on the eyes' track it is the same ball; with no track, something new |
| a_camera_that_lies_changes_what_she_sees_never_what_happens | `--noisy-eyes` rolls dice of its own: the world's events and positions are the same with it and without; only her sightings differ |
| noisy_eyes_wobble_more_for_big_things_drop_swap_lookalikes_and_misread_only_from_afar | Over a long look round the user's room: a big box's middle wanders more than a small ball's, one sighting in twenty is missed, tracks swap only between lookalikes, a colour is misread only from beyond close range, every sighting has a track |
| a_closer_look_puts_right_one_look_from_across_the_room | A box read grey once from afar, silver up close: she had it wrong from over there, the record takes silver, the box stays the box; read grey twice before: "something else, in its place" |
| a_thing_seen_in_part_at_the_edge_of_the_view_is_a_glimpse_until_seen_whole | A known ball cut by the edge of the view 1.3 from its spot is the ball, kept track of roughly; a cut sighting by nothing she knows is a glimpse, not a new thing, and new only once seen whole |
| checking_on_a_thing_out_of_sight_is_not_done_until_its_place_is_in_view | Come to check on a ball with her head turned by a glance, the check stands and her eyes go to the spot; the spot in view and empty: "not where I expected it"; eyes held elsewhere, three ticks and she moves on |
| someone_who_said_no_does_not_snap_her_attention_each_time_they_come_back_into_view | Jo, hurt, having said no, comes back into the camera's view as she looks about: nothing snaps; with the need open, out of view a moment and back is an emergency again, as in iteration 14 (that is what brings her eyes back to someone she came to help) |
| a_thing_she_is_going_to_that_the_eyes_miss_for_a_frame_is_still_there | Eyes that keep tracks miss the ball she is going to for one frame with its place in view: the going stands; eyes with no tracks: dropped, as in iteration 14 |
| a_jump_the_eyes_could_have_made_is_no_evidence_that_a_thing_moves_about | The ball reads 1.2 to the right of its spot as her head swings 40 degrees left, as a lagging camera puts it: the ball, by where it is, and its staying put unchanged; the same jump with her head still is a thing that moved |
| a_feared_thing_s_place_seen_empty_stays_empty_until_she_sees_it_again | The burned box's place seen empty well inside the camera's view: not part of where she is; her head turned to Jo and back, it does not come back and no situation changes; the box seen there again is a change |
| a_feared_thing_s_berth_costs_the_same_from_the_next_room | A ball beside the box that burned her: checking on it from the next room ends inside the berth, the same cost as from the box's own room, so the call is the same from either, and a wary Tifa does not go |
| a_face_not_seen_clearly_waits_its_turn_behind_someone_known | Jo known at her spot, seen roughly, and a child seen clearly but for her face listed first: Jo's sighting is matched first, Jo stays Jo where Jo is, the child is someone to look at again (a glimpse of a person), and no stray glimpse at Jo's spot draws her eyes; the child's face seen, a record of her own |

The eyes' tests (`tifa_eyes_tests`, iteration 10) claim: everything standing
up off the floor is found and placed (at 320 by 240 and 160 by 120 depth);
the room's walls and floor are never a thing; two things side by side are
two; in focus a thing is read whole and the rest roughly, with nothing in
focus when she looks at nothing; shapes, colours and sizes come out in her
terms (a box turned 45 degrees is no bigger, and a far ball's shape is
doubtful); the heat view reads warmth less surely further off; tracks keep
their ids from frame to frame and through a turn of the head, and a rolling
ball's velocity is read; faces are found, told apart, and doubted when far
or side-on, with new faces filed only when seen clearly and close;
introductions name new faces and the gallery survives a save; what the body
knows is added where the eyes cannot see, by the rules above; the wire
carries a frame both ways (bottom-up rows included) and the mind reads the
answer as it is; the eyes answer over TCP; and through the eyes alone she
finds the burn world, burns herself once and keeps clear, and in the busy
room an emergency still breaks in and Jo is helped. Iteration 11 adds: with
the tracker's velocity on each sighting, she sees Jo heading for the stove
in front of her, warns Jo and steps in, in 3 of 5 lives or more (in the
others Jo walks outside the camera's view, and she cannot see it).
Iteration 15 adds: a still big box at the edge of the view never seems to
move while the head turns (a reading cut by the edge moves its track with
wide error bars and teaches no velocity); a jump of the eyes is a glitch,
and motion is believed only after three displacements in one direction
agree, a track not moving reporting no velocity at all; and a reading cut
by the edge is said so on the wire (`cut`), and the mind reads it.

The ears' and the voice's tests (`tifa_speech_tests`, iteration 12) claim:
a WAV is read back and brought to 16 kHz mono (half the samples, the same
pitch), two channels are averaged, a file source hands sound out a chunk at
a time, and the microphone is Windows only; the grammar holds every phrase
she knows (no apostrophes, lowercase, no duplicates, the filler words too,
and since iteration 14 the words the small model hears her name as in place
of "tifa", which it does not know, and no "brb") with "[unk]" last, as a
JSON array; her name's stand-ins are one word to the check (any two agree
at 0.8 or more) and are written back as "tifa"; a piece of a phrase that
means nothing alone ("the", "study", "hey") is not handed out, while her
phrases inside more ("tifa come here"), a place named, and her name are; a
stereo pair gives a noise the side it came from (a delay of three samples
is 25 degrees, left or right, through the ears, the server and the
bridge's link; one channel gives none; a stereo WAV reads back; a one
channel file is refused as a pair); a phrase is as sure as the
two recognizers agree, word by word (a matching word: its own confidence; a
different word: 0.25, more the nearer its spelling is to hers and never as
much as 0.6, so "sob" for a lone "stop" still counts as a stop; nothing
there: 0.4; "[unk]" never counts and is left out of the text; unchecked: 1
less the unknown share); the ears hand each
phrase out once with its confidence, flush what is pending when the sound
ends, pass over an utterance that is none of her words, and take a word
given in writing; the ears answer the body's requests (heard, status, say,
grammar, ping, and errors for the rest) and serve over TCP through the
bridge's kind of link, which costs nothing when nothing listens; the bridge
places the ears' words at the nearest person in view (glimpsed is enough)
or at her when nobody is, and (iteration 13) a sudden loud stretch that is
not a phrase is a noise (settled after the sound falls back, dropped when
an utterance of either recognizer overlaps it, released when the sound
ends, never below the floor), carried to the body as a sound from nowhere
she can tell; the bridge sends what she says to the voice (loud when called
out, the same words once per act, never a look-up), and the wire carries
`conf` in and `loud` out; the voice builds Piper's command (quoted paths,
the length scale when loud), makes a line louder with a soft limit, says
lines in order on a thread of its own and answers status, stop and ping
over TCP; and, with Vosk and a model, "careful, that is hot" is heard as her
words sure enough to act on, "stop" sure enough to count, the weather is
none of her words, three phrases in one recording come out in order, "Tifa"
and "Tifa, come here" (in the samples since iteration 14) come out with her
name, and with Piper and a voice a line becomes sound, louder when called
out. Iteration 15 adds: her name said more than once in a breath is one
"tifa", the check's words over a stand-in of hers run together ("t for",
"the for") count as her name, and a long junk utterance is let go (a stop
never); a stereo pair gives words the side they came from, and the bridge
gives them to the person on that line (the nearest when nobody is, a guess
along it with nobody in view); and the confidence calibration table:
identity when empty, straight lines between its points with anchors at the
ends, its JSON written and read back (refusing points outside 0 to 1 or a
table that goes down), its default path, a table made from recordings
(bins of five with a prior of four, adjacent bins that go down pooled), the
ears applying it (a stop never made less sure, a written word as given),
the server's `raw` and `calibrated`, and a folder of recordings judged
right, wrong and missed from their names or a `.txt` beside each; with
Vosk, the samples judged (eight phrases right, none wrong, none missed with
`three.txt` there) and a table made from them.

## Implemented in this iteration

- The one format everywhere: sightings of qualities with confidence in, intents out.
- Personality sliders (seeded, bell-curve, fenced) and the twelve virtues as locked settings.
- Drives: charity (lead), curiosity (surprise-driven, habituating), attachment, mastery, autonomy; the flat tired drive; pain.
- Fears: causing harm (hard rules), a person left worse off (per need), self-damage.
- Reward bookkeeping as code: drive change, declined needs excluded, pain asymmetric, stops excluded, patience as discount.
- Memory: qualities stored once; entities as bundles with reinforcement counts; experiences recalled by similarity with duplicates accumulated; per-place expectation lists; fear on specific things and on qualities, weighted by how specific a quality is.
- Trauma and its fading exactly as settled: lookalike detection, verification up close, careful exploration, fear coming off shared qualities, fear of the thing itself fading only through real good moments with it.
- Needs: unusual state per person, offers with permission, yes/no/not now, "usual" learning for mild states, re-offers only on change, fetching a human for the unanswerable.
- Choice: per-drive estimates combined by personality, commitment with hysteresis, coin flips on toss-ups, introvert think ticks, hard filters first.
- Sleep on the dock with consolidation; wind-down and hibernate by reflex.
- The bridge and Unity scripts.

## Added in iteration 2

- Memory that survives: the whole mind saves to one JSON file, written to a
  temporary file and renamed over the old one so a crash mid-save cannot
  corrupt the last good memory. `tifa_run --memory` and `tifa_bridge --memory`.
- Lingering and re-checking: a "check on something familiar" choice that goes
  back to known things, worth more for things that tend to move and things not
  seen for a while. The E/I slider weighs it against "look somewhere new": an
  E seeks the new, an I prefers the familiar, both still do both.
- Moved and missing: a thing found somewhere else is "moved"; an expected thing
  not found where it should be in view is "not where I expected". Both are
  small surprises and count against the thing's stay-put score.
- Self-play during sleep: each real memory of the day is replayed as the same
  act on other known things that are alike, and as other acts on the same thing
  where the rest of memory is confident. Imagined memories carry reliability
  0.5 at most, are pruned first, and never change a fear.
- `tifa_sweep`, and a `quiet` scenario (two rooms, nothing dangerous).

## Added in iteration 3

- Plain words. Tifa names things by their qualities as it knows them ("the hot
  silver box", "the small red ball", "the dock"; two alike become "the first
  silver box" and "the second silver box") and people by face ("Jo"). The
  journal, the `say` readout and the bridge's `memory` listing all speak this
  way. Every choice says what it rests on: `(score +0.07, from 3 memories)` or
  `(score +0.07, a guess)`. Speech is still a readout of state, never chosen
  for reward.
- Trust with teeth. A person's record of *asked* (words: stop, no, not now,
  help) against *forced* (pushing Tifa, hurting it) now drives respect and
  attachment: friends' company eases loneliness more; someone who keeps
  pushing Tifa around is given room; someone who hurt it is feared as that
  person, never as "people". A spoken `stop` is obeyed and recorded as asking.
  Being carried onto the dock while hibernating is remembered as help ("Jo
  plugged me in"). Hardware stops are still nobody's doing. The autonomy drive
  got its meaning: being pushed raises it.
- Walls and doorways. The headless world has walls with doorways; routing is
  the body's job (the mind only says where to go), so the mind is unchanged by
  the floor plan. A move the body has to stop is a *collision*: a bump of
  pain well below the fear threshold, never learned, and the reflex layer
  refuses the same move for a while. In Unity, a NavMeshAgent on Tifa does the
  routing; without one, wall colliders stop it and the bump is reported.
- The slow learner. In sleep, beside consolidation and self-play, a small
  linear model per act is fitted from the whole of memory: qualities in,
  drive and pain changes out. It speaks only when no memory is close enough
  to recall, is trusted less than any memory, may warn but never reassure,
  and never writes to a fear. It is saved with the mind.
- The rescue order, settled: when two or more people need help at once, set
  aside those who cannot be reached in time, then the most serious, then the
  closest, then a child first, then a woman before a man (a tie-break for this
  situation only, used nowhere else), then whoever is offering a solution,
  then a coin, kept. The second person is helped next. Mild needs never draw
  up a rescue order. `tifa_run --scenario rescue` shows it.
- A need that only just appeared, or changed, is left out of the previous
  action's credit (the person's change was not that action's doing; the
  relief Tifa brings later counts). Pain that was a person's doing, or a bump,
  says nothing about the thing an action was aimed at and is left out too.
- The tired floor: 15%, rising with the way to the dock ("enough charge to
  get home, plus a margin"), from Tifa's own learned speed and battery drain.
  No life in the sweeps hibernates any more.
- People are told apart by face, decisively: two people alike in age and
  sex are never one record. An offer that gets no answer is asked again
  later; someone who never answers does not block someone who can.
- `tifa_sweep` shows bumps per life; the bridge window takes `state`.

## Added in iteration 4

- **A track record.** Every touch's outcome is scored against what Tifa
  expected of it (from memory, from the slow learner, or from fear). Memories
  that predicted well gain reliability and weigh more in recall; ones that
  misled lose it. The slow learner's guesses are scored on their own and it
  is trusted only as far as they have come true. Unexpected pain is a
  surprise on the record ("that surprised me: it hurt when I did not expect
  it"). The readout says it: "What I expected of things has been right 7
  times out of 8", and per thing, "I was wrong about it once (I expected it
  to hurt and it did not)". This is where its confidence comes from.
- **Trust with specificity.** Dealings are kept by kind: stopping me,
  answering me, asking me for help, moving me, hurting me, thanking me. "Jo
  has always asked rather than forced me (asks before stopping me, answers
  me)" or "Jo has moved me without asking 3 times; I keep my distance".
  Being plugged in is help, not a dealing.
- **Words you can say to it:** `come here`, `follow me`, `wait`, `go away`,
  `thank you`, beside `yes`, `no`, `not now`, `help`, `stop`. Requests are
  small needs of the person's making, honoured when nothing more serious is
  on, never serious themselves (no rescue order for them), ended by `stop`
  or `thank you`, and a thank-you is a good moment, never a reward. While
  following, looking around stays within a couple of steps of the person.
  The Unity overlay has a "Say:" box: the nearest person says what you type.
- **Falls.** The body reports a fall (a step, a hole) with its pain; the mind
  treats it like a bump: no fear of anything, no pain in memory, no blame on
  anyone standing near, the spot kept clear of for a while, the same move not
  repeated at once. The headless world maps a drop after one fall; Unity
  puts the capsule back where it was safe.
- **The route home.** The body reports its own route length to the charger
  (`home_route`; the NavMesh path in Unity), and the tired floor uses it.
- Choice hygiene: a change of situation is reconsidered properly after an
  introvert's think tick; a fresh explore pick replaces the old spot; a kept
  goal follows a person who moves; crossing a doorway is not a change of
  situation (no more ping-pong at the door).

## Added in iteration 5

- **Things to say.** Questions are answered from state at the moment of
  answering, never chosen for reward: `how are you`, `what do you see`,
  `what happened`, `who am i`, `are you sure`. Tifa points out, once per
  person and thing, a thing that hurt it standing right next to someone
  ("Careful, the hot silver box is right next to you. It hurt me once."). An
  offer says how often help has gone well before ("I have done it twice
  before" or "I have not done this before"). Saying something costs a tick
  and keeps the goal; the world and Unity show it ("Tifa: ...").
- **What people say about things, checked.** `careful` and `safe`, said about
  the thing nearest the speaker (else the thing Tifa is heading for). A
  warning means a slow approach and a light touch; an assurance eases fear
  in proportion to the speaker's trust and the record of their word. The
  next touch settles it: an assurance that hurt is an untruth, a warning
  that stung is a truth, a warning about nothing is just caution. The record
  shows in what Tifa says of them ("told me something that was not true
  once; I do not take their word for it any more") and in how far their next
  word is taken. Claims are taken for 100 ticks, and a person's latest word
  about a thing replaces their earlier one.
- **A light touch teaches.** The sting of a careful touch is read back up to
  what a full touch would have done, so a warned-about stove teaches the
  same fear at a third of the harm; the journal says so.
- Things that only resemble something that hurt Tifa are described as such
  ("just like something that hurt me"), never as things that did.

## Added in iteration 6

- **A wide berth.** Fear of a thing now shapes the way Tifa walks, not just
  where she stops. Each feared thing has a *berth*: the distance at which the
  fear it stirs falls to a level she can live with, which grows with the fear
  and with her temperament (a calm Tifa passes a stove that burnt her once at
  arm's length, a wary one keeps most of the room). Walking and backing away
  share it: a move whose straight way passes inside a berth is sent round it
  (the goal is unchanged; the leg the body gets is a point to go via), and
  backing away is worth exactly the fear it relieves, which inside the berth
  is a lot and at its edge is nothing. The old back-and-forth (drift toward
  the stove, back away, drift back: twenty to seventy times a life) is gone:
  one back-away a life, right after the burn. A destination inside a berth
  (the dock beside the stove, a hurt person next to it) is not detoured but
  braved: the fear's cost and whatever is worth it decide.
- **Credit for fear goes to the thing feared.** Walking to the dock used to
  earn the dock the relief of leaving the stove behind, and a wary Tifa ended
  up pinned to the dock. A change in fear now counts for the previous action
  only when that action was aimed at the thing the fear is about.
- **Recognition.** One thing is never matched by two sightings in the same
  tick (a twin beside the stove is a new thing, and so a lookalike), and a
  face is decisive both ways: the person with that face is that person
  wherever they turn up. Anything that hurt Tifa stays a reference for
  lookalikes after its fear has eased. The collision memo holds the last few
  stopped moves, so two blocked moves cannot be tried in turns.
- **Her own word.** "Not now" is answered with a promise, said aloud: "All
  right. I will come back and ask again in a little while." She comes back
  when the time is due (20 ticks, longer for each further "not now"), even
  from the next room, and asks again in those terms ("I said I would come
  back. Is now a better time?"). Coming back keeps the word; the need going
  away first, or the person being gone when she gets there, makes it moot;
  never getting back while they still need her breaks it, and she says so
  ("broke my word to Jo: I never went back while they still needed me"). The
  tally is a readout ("I owe Jo a visit", "I have kept my word 3 times and
  broken it once"), never a reward. Keeping her word counts as finishing what
  she started (diligence), and is persisted.
- **Loose words.** What is said need not be exact: case, punctuation, her
  name and politeness are shed; "yeah", "hold on", "watch out", "no thanks"
  and some sixty other common forms map onto her words; a known phrase inside
  a longer sentence counts ("Tifa, could you come here please?"); a denial
  just before a phrase turns it round ("it's not safe" is a warning, "I don't
  need help" is a no); a stop anywhere in a sentence is a stop. Something
  with none of her words in it is answered once with "I did not understand
  that", and not again for that phrase.
- **A trust rating in Unity.** `TifaTrustSurvey.cs`: press F8 during Play
  for three 1-to-7 ratings and a comment; each submit appends a row to
  `tifa-trust-log.csv` with the moment's tick, battery and `TifaClient`'s
  counts (offers made, accepted, declined and deferred; hardware and spoken
  stops; pushes; bumps; surprises; words said and not understood). Trust
  against what Tifa had done up to that moment, as a dataset.
- Explore commitment holds to the spot chosen, not to looking around in
  general; going back to a thing already handled teaches less each time, as
  touching it does; no coin is tossed while a goal is being kept.

## Added in iteration 7

- **Three voices.** Every option gets a say from passion (her feelings),
  desire (her drives, and not wanting pain) and reason (what memory, the slow
  learner and her track record predict, and how sure). At full strength
  passion has 45 of the say, desire 35 and reason 20, so passion beats either
  of the others alone and desire and reason together beat passion; below full
  strength each counts as its share times its strength. The hard rules sit
  outside the vote. Courage: when someone needs her, fear for herself cannot
  stop her alone.
- **Eight feelings.** Fear, worry, joy, affection, wonder, frustration,
  sadness and guilt, each with its triggers and its push, leaning on her
  letters smoothly (F worries more, E is gladder, N wonders more, J is
  quicker to frustration). A sudden event sparks a feeling at once and the
  spark fades over minutes; at each mood mark (15 minutes, a setting) what she
  feels sets her mood until the next. The mood clock is her own: it stands
  still while she is stopped, asleep or hibernating, and she wakes in a fresh
  mood. Feelings steer choices and set how long a memory is kept, never the
  reward. Frustration aims at obstacles and its strongest move is words
  ("I keep getting stuck. Could you help me find another way?"); guilt after
  a broken word brings an apology. She says how she feels, read from her
  state; Unity shows the feelings as bars.
- **Habit.** The same choice in the same place, with good results, wears in;
  at 0.5 it is a habit: no thinking pause, and it settles a close call before
  the coin. It never outvotes the voices, fades when unused since the last
  sleep, and a goal ended by a stop, a push, a bump, a fall or a reflex
  neither makes nor breaks one.
- **The seven causes.** Chance, nature, compulsion, habit, reason, passion
  (by its feeling) and desire: every choice in the journal names its causes,
  "chose: go to Jo (worry and desire, over fear; score +0.24)", and the
  readout says them in words.
- **MBTI done right.** Each letter runs 0 to 100 with the pure ends allowed,
  rolled evenly (any type 1 in 16). `--type` sets the letters by hand in
  `tifa_run`, `tifa_sweep` and the bridge, taken as given: the fence on the
  dice does not apply, so any type can be tested without limits.
- **Found and fixed on the way.** A move the body was just stopped making is
  not set off on again from the same spot, whatever its goal; going inside a
  feared thing's berth costs exactly what backing out would be worth there,
  so she never goes in and backs out by turns; "go away" keeps her from going
  back to be near that person for a while; the text world's body walks round
  drops it knows; hibernation is logged once and does not count as her time.

## Added in iteration 8

- **The knowledge ladder.** What she lived is knowledge; what a person tells
  her is as good as their word; what she reads, dreams or guesses is a
  possible truth until she tries it. With the web there (`web` in the world,
  `--web` on the bridge) she can look a thing up before she tries it: one
  tick, and next tick she reads the pages about things like it. A claim she
  can try ("silver boxes can hurt", "balls are safe to touch") becomes a
  possible truth; anything else a page says is information only, never
  something to do, and a page about people is never tried. A possible truth
  never outweighs what she lived and never reassures her about harm: it makes
  her try the thing small (slowly, a light touch) and speaks quietly in reason
  where she has nothing lived to go on. Tried, it holds ("I read it, tried it,
  and it was right: I know it now, not just read it") or it was wrong, and the
  site is never believed again. Dreams are possible truths too: half weight
  at most, never relief from a fear, left out where something lived is close,
  and promoted (or dropped) when she lives the same act on the same thing.
  She says where a thing came from ("how do you know").
- **The falsehood rule.** Something untrue sets a person's word aside at once
  and she checks what they tell her: first against what she lived, then by
  asking someone whose word stands ("Sam, is the small red ball safe to
  touch?"), then with a light touch. A lie and an honest mistake count alike,
  and no ill will grows: only force lowers trust. A good deed brings their
  word back, at less than it was: plugging her in, moving her when she asked
  for help, helping someone she can see, keeping a promise to her ("I will
  come back", "I will plug you in"; a broken one is itself an untruth), or
  owning up ("I was wrong"). A site cannot do deeds, so one caught out stays
  set aside.
- **The world tag.** Every observation says which world it comes from (`sim`,
  or `real` on a robot); every memory counts how often it was lived in each.
  No choice ever reads it.
- **Drift.** A good stretch of acting against her type nudges that letter
  toward its other end, very slowly (an hour in which a strongly I and P Tifa
  keeps exploring a quiet house moves her E/I about 3 points; most temperaments
  move far less); one intensely bad, new memory that her type led
  her into moves those letters away at once (at most 10 points each) and
  raises her threat, which good stretches ease back. No letter ever moves
  more than 30 points from where she was born; virtues and hard rules never
  drift. Each choice records how far each letter tipped it (weighed again with
  that letter at the middle). The journal and the readout say it: "I used to
  take chances on new things more and be calmer; getting hurt by the hot
  silver box changed that." `--no-drift` holds a type still.
- **Found and fixed on the way.** The way round a feared thing follows
  tangents to its berth, so it no longer cuts inside it; a look around does
  not end at a berth's edge; a lookalike checked and found to differ is
  explored carefully the first time, and what happened with its twin in the
  quality that differs is not held against it; the fear a hurt teaches is
  felt at once, so backing away right after is not blamed for it; company
  pulls an E a little harder than an I; numbers in the saved mind read back
  exactly; the tools refuse a scenario they do not know, and the sweep's
  legend explains only the columns it printed.

## Added in iteration 9

- **Her worldview** (`worldview.h`, `worldview.cpp`, `worldview.json`; see
  "Her worldview" above). Belief, values, lifestyle and focuses, read from a
  file you edit, checked against the guardrails as it is read, and saved with
  her. Three readings were taken on the open questions, each a setting in the
  file: her belief is rolled at birth unless given; the four starting
  lifestyles come with focuses and cues for you to rewrite; and she keeps her
  lifestyle, looking at it again only in sleep and only once drift has
  changed her.
- **What her values feed.** Stimulation, achievement and self-direction scale
  the weights of curiosity, mastery and autonomy; security the weight of
  pain and of fear for her body; benevolence and universalism her wish to help
  people she knows and strangers; conformity how much a request weighs;
  tradition how readily a habit wears in; hedonism how readily she feels joy.
  With someone in serious need, no value lifts any drive or fear above what
  her temperament alone gives it, and her care for that person can only grow.
- **Focuses** lift what she wants from a cued thing and steer what she goes to
  first; the journal says what has her attention ("the black box has my
  attention: how things work (the hacker way)") and names the focus among the
  causes ("chose: go to the black box (desire (how things work) and wonder)").
  Never while someone is in serious need.
- **Her questions**: "what do you believe", "what matters to you", "how do
  you live", and loose ways of asking them. The bridge's `worldview` command
  and `{"cmd":"worldview"}`; `state` adds her values, belief and lifestyle.
- **The workshop** scenario, and the flags `--worldview`, `--belief`,
  `--lifestyle` and `--no-worldview` in `tifa_run`, `tifa_sweep` and the
  bridge.
- **Found and fixed on the way.** Reason vouched for hope's guess about a new
  thing as if memory had made it, so in the workshop she could walk between
  two new boxes for a hundred ticks: reason now testifies only to what memory
  predicts. A coin between two things was tossed again on arriving at the one
  it chose: its verdict now stands until she moves on. A request was never
  serious by its severity alone, and now never is by rule.

## Added in iteration 10

- **Confidence in three bands** (`core.h`: `kSeenClearly` 0.6, `kGlimpsed`
  0.2). What is seen clearly tells her what a thing is and goes on its
  record; what is only glimpsed keeps track of a known thing and draws her
  eyes, and never teaches her anything or leads to an act; below 0.2 nothing
  is seen. A face, state, age or sex counts only when seen clearly: a face
  seen side-on is looked at again before she takes the person for someone
  new, and the rescue order treats a doubtful age or sex as unknown.
- **Attention.** Every intent says where to look (`look`): an emergency
  first (someone in serious trouble, then something coming at her), then a
  person asking for help or a voice she has not put a face to, then what she
  is about to deal with (she looks at a thing before she investigates it),
  then a free look: what reminds her of a focus of her lifestyle, then what
  is new or unseen for a while. An emergency breaks in at once: her
  attention snaps to it and what she was doing is set aside with no credit
  or blame; afterwards she goes back to it if it is still worth doing, or
  says why not. Something coming at her is noticed from its motion. A heat
  view in focus checks a lookalike from across the room.
- **Focus-gated recall** (the user's direction). Only a thing she has in
  mind is searched for in memory when she weighs her options: the thing in
  focus, her goal's target, what an emergency set aside, the person the
  rescue order chose, anyone with an open need of hers, and the last four
  things she had in focus for five seconds each (working memory, a setting:
  `set_working_memory`). Anything else in view is seen from the corner of
  her eye: tracked, feared or liked by gut (a lookup on its record), kept
  away from if feared, and nothing more until she looks. With eyes that see
  everything whole, everything in view is in mind, so older worlds are
  unchanged. When a known thing comes into focus she says what she recalls
  of it, at most every 40 seconds per thing: "looking at the hot silver box,
  I recall: it hurt me once; I keep my distance". In the busy room with a
  focus she makes about a third of the memory searches a tick that she did
  without one (the sweep's `searches` column) and still helps Jo every time.
- **The eyes' view.** An observation can say which way the eyes face and how
  wide they see (`view`): a thing she expects outside it is out of sight,
  not missing, and a voice from out there is someone she turns to see. A
  thing she goes to check on and finds gone from its place, with the place
  in view, is "not where I expected it", said once.
- **`tifa_eyes`** (`eyes/`, the user's direction): the eyes as a narrow
  vision AI, a program of its own with OpenCV, like a drone's tracker. Each
  frame (colour, depth and a heat view, with where the camera is and where
  she wants to look): everything standing up off the floor is found by
  depth (no training), tracked frame to frame by a constant-velocity Kalman
  filter in floor coordinates matched by the Hungarian method (stable track
  ids, velocities, tracks kept through a turn of the head), classified
  loosely (kind by build, shape, colour and size at glimpse confidence), and
  the thing nearest the look point read thoroughly: shape from its surfaces
  (box, round, flat, upright), colour from its pixels in her twelve colour
  words, size in her convention, warmth from the heat view (less sure
  further off), and for a person the face: YuNet finds it, SFace tells it
  from the faces she has seen (a side-on or small face is below 0.6, a
  doubt the mind looks again at; a new face is filed under the name she was
  introduced by, or "person N"; the gallery can be saved with `--gallery`).
  The answer is sightings in the mind's own format, over TCP (port 7778);
  the body adds what the eyes cannot see yet (`eyes/hints.h`, and the same
  rules in `TifaEyes.cs`): kind, a person's state, and in focus only age,
  sex, extra tags and the face tag of a capsule. `bridge/PROTOCOL.md` has
  the wire. The eyes read a 640 by 480 frame with 320 by 240 depth in a few
  milliseconds here.
- **Unity**: `TifaEyes.cs` turns the head to the look point, renders colour,
  builds depth and heat with `RaycastCommand`, sends frames to `tifa_eyes`,
  merges the hints and hands `TifaClient` the sightings and the view
  (without the eyes, the TifaEntity list as before). Not compiled here:
  check it in the Editor.
- **The text world can focus** (`--gaze`) and has the busy room; the bridge's
  `state` shows her gaze (where she looks, what she has in mind, the memory
  searches so far); `fake_world.py` follows her look. The soak check takes
  `BUSY=1` and `GAZE=1`. The Windows macro rule has a compile test
  (`tests/windows_macros.cpp`): every header compiles with the Windows
  macros in force, `min` and `max` and the plain words `windows.h` also
  takes (`near`, `far`, `small`, `interface`, `IN`, `OUT` and the rest of
  `tests/windows_macros_list.h`), on every platform.
- **Three readings taken** while the user was away, each a setting: working
  memory holds 4 things for 25 ticks; a feared thing out of focus still gets
  a wide berth by gut; the recall line is said at most every 200 ticks per
  thing. The detector is depth segmentation only (a pretrained detector can
  sit behind the same step later); the eyes' track ids reach the body but
  not the mind, whose sighting format is unchanged.

## Added in iteration 11

- **Acting without asking**, the rule settled long ago and built now: she
  helps only when asked or accepted, and acts without asking only when
  serious harm is seconds away, in the smallest way that can be undone and
  can work in time. All on the proposals agreed on 15 October 2026.
- **Serious harm, seconds away** (`Mind::find_dangers`): a person and a
  hazard she knows closing on each other with contact within 15 ticks
  (about 3 seconds), or a thing coming fast (0.3 a tick or more) at a
  person that soon, or a person heading into a drop the body's map knows.
  A hazard she knows: it hurt her, someone whose word stands warned her of
  it, or she read that things like it are dangerous and has not found
  otherwise. A guess never counts: a thing she only fears, an unchecked
  lookalike, a person seen only roughly. Motion comes from the eyes'
  tracker when the sighting carries it (`v`), else from where things were a
  tick ago. A known hazard that stays put still counts out of her eyes'
  view.
- **The ladder** (`Mind::act_unasked`), each rung only when the one before
  cannot work in time: a word ("Jo, stop! The hot silver box is
  dangerous.", skipped for someone who cannot move or is out of earshot);
  her body in the way, touching no one (`step-in`: a spot on the way of
  whatever is moving that she can reach a tick ahead of it); moving the
  thing aside (`move-aside`: only a thing coming at someone, within her
  reach, never a hazard, never the person). Someone who cannot be helped in
  time is not tried for ("I do not try"). The rescue order decides whom she
  acts for, over everyone in danger and everyone in serious need.
- **After the act**: no credit and no blame, like a reflex (never learned,
  no habit, cause "nature"); she says what she does and why as she does it,
  with how sure she is when under 100%. A "no", "stop" or "don't do that"
  from the person within 30 ticks of her stepping in or moving something
  for them makes that circumstance words-only for that person, saved with
  her memory. My reading, built: being sent away ("go away") counts the
  same while it lasts.
- **The text world**: people walk (`Object::walks`, `World::walk`), heed a
  warning or not (`heeds`), stop at her when she steps in, walk round her
  otherwise, are burned by a hot thing or fall into a drop they walk into
  (`harm`); things can be kicked at a person (`roll_at`); drops the body
  knows from the start (`add_drop(..., true)`); `Config::bodies` makes a
  rolling thing stop against her and hit a person (off in the older worlds,
  which roll as before). The `danger` room and its six cases; `tifa_sweep
  --scenario danger` and `--no-unasked`; the soak check's `DANGER=1` and
  `NOUNASKED=1`.
- **The wire**: optional `v` on a sighting (units a tick), optional `drops`
  on an observation, the `step-in` and `move-aside` acts and `put`. The
  bridge's `state` says who is in danger and how often she has acted
  unasked. `fake_world.py` plays Jo walking to the stove.
- **Fixed along the way**: the web-kitchen known issue. With a focus, a
  calm Tifa touched the stove fully in 1 life in 5. The cause was not what
  she read out of focus: she had not read anything, because her eyes moved
  on before she looked the stove up and a look-up needed the thing in focus
  that very tick. A look-up now needs it seen clearly now or within working
  memory (a touch still needs her eyes on it): no full touches, every stove
  looked up first.
- **Readings taken** (settings): the word is given 1 tick to work
  (`set_word_wait`); a spot to stand in must be reachable a tick ahead of
  whatever is coming; a "don't" counts for 30 ticks after the act.

## Added in iteration 12

- **Ears** (`tifa_ears`, `ears/`): a narrow AI of her own, like the eyes.
  Sound from the microphone (Windows, waveIn), a WAV file or raw samples on
  stdin, at 16 kHz mono. Two Vosk recognizers listen to the same sound: one
  that knows only her vocabulary (a grammar made from `words.cpp`, 185
  phrases, "[unk]" for anything else) picks the phrase, and a free one with
  the whole language checks it; a phrase is as sure as the two agree, word
  by word. The body polls `{"cmd":"heard"}` on port 7779 and gets each
  phrase once, with `conf`. `--once` hears a WAV and prints what it made of
  it; `--no-check` and `--free` change the listening; without Vosk built in
  it hears only words given in writing. Vosk is behind an interface, so the
  tests run on a scripted recognizer.
- **Doubtful words** (`Mind::hear`): `heard` gains `conf` (absent: sure).
  At 0.6 or more a word counts as ever. Below that she does not act on it:
  she asks back, aloud ("Did you say "help"?"), one ask per person at a
  time; a clear yes makes it theirs, a clear no lets it go, any other clear
  word takes its place, and 25 ticks with no answer let it go, said. A stop
  counts from 0.3 without asking (a stop not meant costs nothing, a stop
  missed could); below that it is noise. Something she cannot make out at
  all, doubtfully, is let go without a word. The tally (asked back,
  confirmed, let go, doubtful stops) is saved; an open doubt is not.
- **Voice** (`tifa_voice`, `voice/`): her lines said aloud with Piper, run
  as a separate program (it is GPL-3.0, so it never lives inside the mind):
  `{"say":"...","loud":true}` on port 7780, said one after another on a
  thread of its own; nothing comes back for a line, so the sender never
  waits. Loud: the sound is scaled 1.8 times with a soft limit, and Piper
  is asked for a length scale of 0.9. `--dry` makes the WAV files and plays
  nothing; `--speak` says one line and exits.
- **Shouting**: the warning she calls out unasked (the first rung of the
  ladder) is marked `loud` on the wire; the text world lets a loud warning
  carry 8 units and a spoken one 4; Unity shows it in capitals.
- **The bridge**: `--ears` and `--voice` link it to the two programs (tried
  again every few seconds when one is not there): the ears' words are put
  into each observation at the nearest person in view (or at her, when
  nobody is), and what she says goes to the voice, the same words once per
  act. `state` shows what she is not sure of, the tally and the links.
- **Unity** (untested here): `TifaEars.cs` polls the ears; `TifaClient`
  sends `conf`, has `speakAs` (who says what you type or say into the
  microphone; the button by the Say box cycles through the people) and
  shows a loud line in capitals.
- **The text world**: `Config::hearing` and `mishear` (ears that mishear,
  with dice of their own); someone asked "Did you say ...?" answers yes or
  no, clearly, and says it again if it was not that; the `noisy` room;
  `Config::fov` (eyes with a view, facing where she looks; the observation
  carries the view). `tifa_sweep --scenario noisy`, `--hearing`,
  `--mishear`, `--fov`, `--no-sweep`; the soak check's `NOISY=1` and
  `HEARING=1`.
- **Fixed along the way**: iteration 11's back-and-forth of 7 (a wary Tifa
  warned about the stove edged toward it and backed away by turns until she
  tried a light touch). Second thoughts settled: a thing she goes up to and
  turns away from without touching it, twice (backing off, or wandering off
  to look around), with nothing new about it, is left be for 100 ticks
  ("twice now I have gone up to the hot silver box and turned away: I leave
  it be for a while"); a word about it opens it again. Going to a person
  instead is not second thoughts. And the eyes catching a danger only in
  front of the camera: a sweep of her head glances every few ticks at
  someone she saw on the move nearby (where they should be by now) when her
  eyes are not on them, and with a camera on her head every 3 seconds over
  her shoulder at anyone she knows is nearby but out of its view; never
  away from someone in danger, nor from someone in trouble she has not seen
  clearly for a moment, nor from a voice she has yet to put a face to.
- **The sockets** moved to `net/`, shared by the eyes, the ears, the voice
  and the bridge's links (the eyes' code is unchanged but for the include).
- **Readings taken** (settings, my reading, built): the doubt bar is the
  seeing-clearly bar (0.6); a stop counts from 0.3; an answer is waited for
  25 ticks; a thing is left be for 100 ticks; a mover is glanced at every 3
  ticks for 15 ticks after it was last seen moving; a shoulder glance every
  15 ticks per person; loud is 1.8 times and a length scale of 0.9.

## Added in iteration 13

- **Something unexpected** (`Mind::notice_novelty`): a noise her ears pick
  up (`Observation::sounds`, placed or not), or a thing or person now in a
  spot she had in view with nothing on it (floor within 7 units, judged
  against the cells as they stood before this tick's sightings, so neither
  the things of a room she walks into nor someone she took a few looks to
  make out count), once she has been in the place 30 ticks. It takes all
  her attention: what she was doing is set aside with no credit or blame
  (the one thing set aside stays the first one; backing away is not set
  aside, it is not a task), wonder sparks, a noise gives her a start, and
  her eyes stay on it. One thing at a time: a second noise meanwhile goes
  on her list. Nothing unexpected outranks care: with an emergency on, or
  someone in serious need, it goes straight on the list ("not now, someone
  needs me"), and an emergency in the middle of it puts it there too.
- **The order she decides in** (`Mind::appraise_novelty`, then the vote):
  first the authority she is under (`authority_now`: the person whose
  "wait", "come here" or "follow me" she is keeping to, else someone in
  view the body tags `role: authority`; their word must stand). She keeps
  to the order and asks, aloud: "Jo, did you hear that? Should I go and
  see?" Yes, or "go and see": she goes, unless it is against her virtues (a
  thing she knows to be a hazard or is too afraid of, a noise from right by
  one, or from where she fell: "that is not for me to do, and I go by what
  the others do"). No, or "leave it": it can wait, on the list. No answer in
  25 ticks: the others. Then the tribe: the people in view who are not
  giving her orders, watched 5 ticks (a glance at each in turn, then back to
  the thing), each closing on it, moving off it, or neither; most decide.
  Going to it, she goes ("the others go to see it: so do I", within her
  virtues); keeping away, she keeps away for 100 ticks (a thing is left be
  as after second thoughts, a spot is kept clear of as the place of a fall;
  within 2.5 of it she steps back); taking no notice is no big deal, on the
  list. Then her own call: the vote as ever, over the unexpected thing
  alone: for a noise, "go and see what that noise was" (wonder for it, the
  start against it, curiosity), or, unplaced, a look around for it; for a
  thing, the ordinary options over it. Going is then a goal like any other
  (left for something worth more, said so); arriving says what she found
  ("went to see what the noise was: Ann is there"). Afterwards what it set
  aside is judged again by the vote, as after an emergency.
- **The list for when she is free** (`Mind::later`): what was put off,
  with where. When nothing presses (nobody in need, no emergency, nothing
  unexpected on her mind, not holding still) the next thing on it is an
  option, with a small pull of its own, but not before 30 ticks have
  passed: later is not now (a thing just put off is left be that long).
  Told "go and see" with nothing on her mind, she goes to it at once;
  "leave it" drops the thing she is at and leaves it be a while. Being
  right by it, or passing the spot, looks into it as well ("looked into a
  noise over by (8, 8) from before"); a thing gone from where it was, or
  one she has come to fear, comes off the list. The list and the tally
  (unexpected things, decided by whom, looked into later) are saved; what
  has her attention now, the floor she has looked at, and what the others
  kept away from are a moment's things, not saved.
- **Words**: "go and see" and "leave it", with their other ways of saying.
- **The wire**: `sounds` in the observation (`x`, `y` or `"placed": false`,
  `level`, `kind`), refused when malformed; `state` shows what has her
  attention and where she is with it, what she set aside, the list and the
  tally (`bridge/PROTOCOL.md`).
- **Ears** (`tifa_ears`): a noise detector. A chunk at least 0.08 loud and
  four times the background (a slow average that does not follow the noise)
  starts one; any utterance either recognizer ends over it, words she knows
  or not, claims it as speech; a bang or a clap ends none, which is what
  makes it a noise, handed out 1.5 s after it is over as a sound from
  nowhere she can tell. `--once` prints them; `status` counts them;
  `TIFA_EARS_DEBUG` prints every utterance. The bridge with `--ears` puts
  them in the observation and says so.
- **Unity** (untested here): `TifaNoise.cs`, a component for any object: a
  key (N by default) or a tick in the Inspector makes a noise there, this
  loud; `TifaClient` sends `sounds` (placed from `TifaNoise`, unplaced from
  `TifaEars`); `TifaEars` takes the ears' noises.
- **The text world**: `World::noise(x, y, level, at, placed)`,
  `Object::appears_at` (a thing not there until then), people's reactions
  as scripted walks, `role: authority` as a tag; the novelty room with its
  twelve cases (`tifa_run --scenario novelty --case ...`); `tifa_sweep
  --scenario novelty` (paused, asked, decided by whom, went, later, looked,
  resumed, the wait kept, the hazard refused, kept away, harm); the soak
  check's `NOVELTY=1`.
- **Readings taken** (settings, my reading, built): settled in a place
  after 30 ticks; floor counts as looked at within 7 units; an answer is
  waited for 25 ticks; the others are watched 5 ticks (closing or leaving
  at 0.15 a tick counts); kept away from for 100 ticks; later is 30 ticks;
  the start a noise gives her is (0.1 + 0.2 x loudness) x (0.5 + threat);
  wonder sparks 0.3; the go-and-see option's fear cost is 0.15 x loudness x
  (0.3 + threat); a noise is 0.08 loud and four times the background, held
  1.5 s for an utterance to claim it.

## Added in iteration 14

- **Where a sound came from** (`Sound::has_bearing`, `bearing`,
  `relative`, `front_back`; `Mind::search_for_source`): a noise can reach
  her as a direction only, a bearing on the floor (degrees anticlockwise
  from +x, as a microphone array gives it) or an angle off where her head
  faces (+ to her left), and a stereo pair cannot tell front from back
  (`front_back`). Her head turns that way before anything is decided, as
  anyone's does ("something unexpected takes my attention: a noise from my
  left"), and what is new or on the move where she then looks is taken for
  its source: a thing that was not here before first, then one seen for the
  first time, just moved or on the move, then a person ("it came from the
  blue ball, which was not here before", "it came from over by Jo"); one
  unexpected thing, not two. A stereo pair's answer in front is looked at
  first, then its mirror behind her; if one of the two runs into a wall
  closer than she can see, the other is where it was. Nothing to see that
  way: "nothing I can see that way: I take it to be somewhere over by (8,
  8)", three steps along it (kept inside the room), and on her way there
  what she finds that way is its source (a look at whatever catches her eye
  that way, twice at most). With eyes that see all round, both answers are
  seen at once ("a noise from somewhere toward (x, y), or the other way").
  A noise from nowhere she can tell, through a camera: a look round, left,
  behind and right, a tick each ("I looked round: nothing I can see made
  it; I cannot tell where it came from"), and if her own call is to look
  around for it, what is new where her eyes fall as she goes is its source.
- **The others, by where they look** (`Sighting::has_facing`, `fx`, `fy`;
  `facing` on the wire): the body may say which way each person faces. The
  others facing the unexpected thing (within 30 degrees, 2 ticks of the
  watch) have taken notice of it, standing still or not: "the others are
  all looking at it: I go and see" (keeping away still wins over looking).
  With a camera and nobody in view, nobody in view is not nobody here: "nobody
  in view: I look round for the others", a side a tick, each side of her not
  seen since it came, and the watch starts from whoever she finds.
- **Her owner** (`TrustRecord::owner`, `owner_claimed`; `Mind::is_owner`,
  `owners()`, `kOwnerTrust` 0.6, `kOwnerOutOfViewTicks` 150): "I am your
  owner" (or "I'm in charge of you") from someone she knows and trusts (a
  dealing with her on record, their word standing, never a push, trust 0.6
  or more) is taken ("Jo says they are my owner: I take Jo's word for it;
  from now on I ask Jo first about anything unexpected", and aloud "All
  right, Jo. I will ask you first when something unexpected happens."); from
  someone she does not know yet it is remembered and taken once she does
  ("I will need to know you a little better first", then "now that I know
  Pat better, I take Pat for my owner, as they said"); "I am not your owner"
  ends it. Her owner is the authority she asks first about anything
  unexpected even with no order given ("Jo is my owner: I ask Jo first about
  it"), in view, or here a moment ago within call when a camera has turned
  from them; an order under way still comes first, an authority figure
  after. "who is your owner" ("who owns you") is answered from her record.
  Every order is still checked against her virtues.
- **Her name** (`says_her_name`, `name_forms()`; `Mind::kNameLift` 0.1,
  `kAsideDrop` 0.1, `kAddressedTicks` 30, `set_name_required`,
  `times_addressed()`): said with her name, words are a little surer; said
  without it by someone facing another person, not her, a little less sure
  ("Jo was facing Sam, not me"; never a stop). Her name alone: she looks to
  them and says "Yes?" (once in a while per person). A setting, off by
  default (`--name-only` on `tifa_run`, `tifa_sweep` and the bridge): a
  request or an order without her name, from someone who has not said it to
  her a moment ago, was not meant for her ("Jo said "come here", but not to
  me (they did not say my name): I let it be"); a stop and a plea always
  count. The ears: Vosk's small model has no word "tifa", so the words it
  hears her name as ("tiefer", "teva", "tivo", "shiva", "deepa", "fifa",
  "diva") stand in for it in the grammar and are written back as "tifa"
  (the two recognizers agreeing on any of them is at least 0.8), and a piece
  of a phrase that means nothing by itself ("the", "hey") is no longer handed
  out as a phrase.
- **Places from what she sees** (`Observation::place_known`, `"place": -1`
  on the wire; `Mind::work_out_place`, `place()`, `working_out_places()`,
  `place_name()`, `place_switches()`, `new_places()`, `kAnchorStayPut`
  0.6): for a body that cannot tell her which room she is in, a place is
  known by its stay-put things (seen three times or more, staying put 0.6
  or more, never a person), seen where they should be and like themselves.
  Another place's things explain what she sees better: she is there ("I
  know this place: room 2 (the cool silver box is here)"); none of what
  should be in view here is, and things she does not know are: a new place
  ("a place I have not been before ...: I call it room 3"); unsure, she
  calls nothing missing. "this is the kitchen" names the place she is in
  (21 names, in a few ways of saying it), "where are we" ("what room is
  this") is answered, and the readout says how she knows.
- **The camera's blind spot** (with a camera on her head only; eyes that see
  all round are as before): a glance that finds nobody where someone on the
  move should be swings 40 degrees to one side, then the other
  (`kLostSwing`); a thing seen on the move rolls on in her mind a few ticks
  once out of view, so turning to the person it is coming at does not make
  the danger go; someone in danger out of the camera's view is turned to
  where they were; a thing glimpsed on empty floor a moment ago is read as
  moving the tick it is made out; with the person seen clearly a tick ago, a
  look back at the thing coming at them; and a thing that appears gets her
  eyes the tick she sees it, judged a tick later, so a danger comes first
  (iteration 13's ball case).
- **What the soak check found, run with a camera for the first time, and
  fixed**: what she is going to, out of the camera's view a moment, stays on
  offer where she saw it (it dropped out of her options, for whatever was in
  view, and back: 52 times in one life, 58 in iteration 13); a feared thing
  that stays put, out of view, is still part of where she is, so a turn of
  her head is no change of situation to stop and think over; waiting with
  nothing in view to look at, she looks about the room, the side she has
  seen least lately first, each look held two ticks (part of the sweep of
  her head: off with `--no-sweep`), so what goes on behind her while she
  waits is not lost; going back to where someone was and not finding them
  there, she does not go back there until she has seen them again ("Ann is
  not where I last saw them"), and checking on a thing she is standing by is
  nothing to go to (both stood her still: 199 and 122 ticks). With a focus,
  a request held her eyes on whoever made it until she came, so what she
  went to instead was never seen clearly enough to touch (22 back and
  forths): a request now gets a look, that tick and the next, as her name
  does.
- **What the camera still lost, found over 100 lives, and fixed.** The danger
  room through a camera without a focus kept Jo safe in only half the deaf
  lives (50 of 100, 96 in iteration 13), and with one the ball case was
  worse than iteration 13's. Iteration 13's numbers were partly chance: she
  stood about by the hot box facing Jo (checking on something she was
  already by, which the soak fix above ended), or walked into the ball's way
  going to see it. What she lacked:
  - *A closer eye near danger* (`kWatchTicks` 5, `kWatchReach` 7.5,
    `Mind::near_danger`): a glance over her shoulder every 3 seconds is too
    slow for a danger seen 3 seconds ahead. Someone within reach of a danger
    she knows of (a hazard that stays put: it hurt her, she was told, she
    read it; or a drop the body knows) gets a glance every second; anyone
    else every 3 seconds, as before.
  - *A second look* (`second_looks()`): one sighting says where someone is,
    not where they are heading. A glance that finds someone somewhere other
    than where she last saw them keeps her eyes on them a tick more; then
    they are someone on the move, kept an eye on.
  - *Going to a thing to move it aside*: the ladder's third rung waited for
    the thing to come within her reach. When her body cannot be in its way
    in time but she can get to it before it gets to them, she goes to meet
    it ("I cannot get in its way in time: I go to move the small red ball
    aside, never Jo"; a `step-in` on the wire toward where she meets it,
    touching no one, saying "Jo, I am going to move the small red ball out of
    your way."), with her eyes on it and every other look at the person,
    and moves it ("I move the small red ball aside, never Jo"): one act,
    counted once, never learned from. Within her reach where it should be
    but out of the camera's view, she looks at it first: she takes hold of
    nothing she cannot see.
  - *Hearing that helps, not hinders*: with the kick at Jo heard (`--kick-heard`),
    a camera and a focus, the ball case was worse than with the kick not heard
    at all (heard as a bearing 20 to 30% of lives safe, not heard 60 to 75%):
    she turned to the noise, found the ball, then looked round the room for
    the others while it rolled on. A source found on the move is now watched
    until she can tell where it is going, so a danger comes first; with
    nobody in view she looks first where someone was a moment ago
    (`kTribeLookTicks` 25), then round; and a noise from nowhere she can tell,
    with someone in view near a danger she knows of, keeps her eyes on them
    ("I keep my eyes on Jo, near a danger, rather than look round: nothing I
    can see made it; I cannot tell where it came from") instead of a look
    round that takes them off Jo four ticks. Over 100 lives: heard as a
    bearing 94/92/95%, by a stereo pair 86/81/85%, placed 82/75/90%, from
    nowhere 72/61/75%, not heard 66/59/74%.
  - The 100-life sweeps then turned up three older faults in the novelty room
    through a camera, fixed too: an authority figure out of view but here a
    moment ago, within call, is still the one she asks, as her owner is
    (with a focus the cop case asked Pat in 78 lives of 100; once the closer
    eye turned her head about more, in 16 without one); floor
    counts as seen empty only when all of the cell is in view (Jo at the
    edge of one, just out of view, "was not here before" when she turned);
    and a face seen side-on puts nothing on the record of whom she takes
    them for (Pat, in a uniform, side-on beside Jo, gave Jo the uniform).
  Over 100 lives, before (iteration 13) and after, with a camera and a
  focus: stove 83/85/83% to 99/99/100%, deaf 73/69/69% to 95/93/95%, ball
  44/51/58% to 66/59/74%, drop 46/43/41% to 63/65/70%, child first 43/36/37%
  to 71/73/74%, "don't" 73/69/69% to 94/92/94%; without a focus, deaf 96/97/94%
  to 97/98/100%, ball 5/12/20% to 60/58/84%, drop 76/79/74% to 93/95/93%;
  eyes all round, the ball 91/98/97% to 93/100/100% (90/87/71% to 93/91/77%
  with a focus), the rest as before. No act unasked where nothing could
  work, none after a "don't", nobody touched.
- **What the last soak found, through a camera with a focus, and fixed.**
  With the closer eye in, the soak through a camera with a focus found her
  backing from a ball and going back to it 46 times in one life, and
  thinking 15 to 19 ticks on end in others. Two faults, older than the
  closer eye, which only made them show:
  - *A feared thing out of view was part of where she is only within the
    distance she had seen things clearly at.* A step past that, looking away
    dropped it from her situation and a glance at someone near it brought
    it back: every glance a change of situation, so she stopped to think it
    over each time, her eyes wandered while she thought, and the choice came
    with the ball out of view, where backing away was all that was on offer.
    A feared thing that stays put, seen in this room lately, is now part of
    where she is wherever she stands in the room; its place in view but
    further off than she sees clearly, it is not known to be gone either.
  - *Going up to a thing and away again twice is caught* (iteration 12),
    but only when she got there, and "got there" was judged by seeing it
    within reach: a glance at someone just as she arrived hid it, so it never
    counted, and the circles went on (17 times in one life). Out of the
    camera's view, "got there" is now by where she is.
  - Tried and dropped: keeping her eyes on what she goes up to in its last
    steps (the closer eye should wait for nothing: the drop case fell to
    60/46/49% of lives), and a look back at it the tick she gets there
    (natural, and the soak was as clean, but she then touches the hot box as
    she gets to it, as she does with eyes all round, is burned early, and
    the danger room's lives go otherwise: the drop case 42/44/39%). Both are
    left for iteration 15 with the wider fault they show: a choice made with
    what matters out of the camera's view.
  The soak through a camera with a focus: longest back-and-forth 9, stall
  3, bumps 1 (46 / 19 / 2 before these two fixes; 58 / 8 / 2 in iteration
  13, which had no attention room); without a focus 4 / 3 / 1; with places
  from what she sees 5 / 2 / 1.
  Over 100 lives the danger room is as it was within a life or a few.
- **The wire**: `facing` on a sighting (`[x, y]` on the floor, `[0, 0]` for
  none), a sound's `bearing` (with `relative` and `front_back`), `"place":
  -1`; the readout's `state` shows her owner, where she is and how she
  knows, and her name (`bridge/PROTOCOL.md`).
- **The save**: her owner, a claim not taken yet, the names of her places,
  where she is when working it out, and how far off she sees things clearly.
- **Ears** (`tifa_ears --stereo`, `--mic-spacing 0.15`,
  `--write-stereo-test FILE`): two channels, a stereo pair of microphones
  side by side (a stereo microphone on Windows, a two-channel WAV, or two
  channels interleaved on stdin): each noise gets the angle off straight
  ahead it came from, by cross-correlating the two over its first quarter
  second (`"bearing": 25, "relative": true, "front_back": true` in the
  reply; `--once` prints "from 40 degrees to the left (or behind)"). The
  bridge passes it on.
- **The bridge**: `--name-only`; `state` lines for her owner, the place and
  her name; a noise from the ears said with its side (and only the ears'
  noises: one the world sent, Unity's or the fake world's, was said as the
  ears' too until the last check of the chain); `fake_world.py` with
  `facing`, her name at tick 4, "I am your owner" at 6, the noise at 26 as a
  bearing, and `--no-place`.
- **Unity**: `TifaClient` sends each person's facing (from the
  `TifaEntity`'s forward) and, with `sendPlace` unticked, `"place": -1`;
  `TifaNoise.heardAs` (Placed, Bearing, Unplaced); `TifaEars` passes a
  noise's side on. The six scripts compiled and ran in the user's Unity on
  21 October, the first time any of iterations 8 to 14's C# met a compiler;
  two things found that day are fixed: `TifaNoise` read its key through
  `UnityEngine.Input`, which throws in a project on the new Input System
  alone (it reads the GUI event stream now, as the F8 survey does), and the
  narration box had fixed heights from iteration 7, so the readout, a long
  paragraph since 9, ran out of it (the box measures its text now, and
  `overlayFontSize` joins `overlayWidth` and `narrationLines`).
- **The text world**: `Object::looks` (turning to look at a spot, from then
  on facing it; walking, they face where they go), `World::noise_heard_as`
  (`kPlaced`, `kUnplaced`, `kBearing`, `kStereo`: a stereo pair folds the
  bearing to her front), `Config::places_from_sight`, `Config::kick_heard`
  (a kick makes a noise she hears, 0.6 loud, the next tick); the attention
  room with its eight cases (`tifa_run --scenario attention --case ...`,
  `tifa_sweep --scenario attention`); `--places-from-sight`, `--name-only`
  and `--kick-heard` on both; the soak check's `ATTENTION=1`, `PLACES=1`,
  `FOV=90` and `NAMEONLY=1`. The world's mishearings draw from her
  vocabulary as it stood in iteration 13, so new words change no dice.
- **Readings taken** (settings, my reading, built): a sound guessed 3 steps
  along its bearing; the source looked for within 25 degrees of it; a stereo
  pair's mirror looked at after 2 ticks; a look round a tick a side; two
  looks at most at what catches her eye on the way; the others facing it
  within 30 degrees for 2 ticks; an owner trusted at 0.6, remembered out of
  view 150 ticks; her name 0.1 surer, an aside 0.1 less sure, her name
  counted for 30 ticks; a place's things stay put 0.6 or more and are seen
  3 times; a lost glance swings 40 degrees; a thing rolls on in her mind 5
  ticks; looking about while she waits, a side seen in the last 2 seconds
  needs no look and each look is held 2 ticks; microphones 0.15 m apart; a
  glance every second at anyone within 7.5 of a danger she knows of; a
  second look of one tick; a thing met with a tick to spare before it gets
  to them, from within 0.7 of where it will be; someone seen in the last 25
  ticks looked for where they were before a look round for the others.

## Added in iteration 15

Your direction of 28 October governs this iteration: "this is supposed to
be generalized so I can eventually bring it into a robot body in real life.
so fudging the simulation values wont work, because that is cheating and
does not teach the model properly for the real world." The twins and the
big boxes stay in the room; the fixes went into the eyes, the mind and the
simulation, never the scene. Your two decisions: "a little slower for less
false alarms i think is way better" (three ticks of consistent motion before
a thing counts as coming at someone), and identity by place ("if she already
knows about an object and is turning then she should be able to calculate,
was there anything in that location ... and the last time seen was within
the time she entered the room or area, then it is the same thing, otherwise,
it prompts more investigation by the mind and eyes when able").

- **Evidence before alarm** (`Steps` in mind.h, `Steps::proven`;
  `Motion::steady`, `trusted`, `pvx`, `pvy`, `stepped_at`; `kComingSteps` 3,
  `kHeadingSteps` 2, `kStepNoise` 0.15; `Mind::proven_motion`): a thing
  counts as coming at someone, or at her, only when three steps in a row she
  has seen it take agree with the motion they add up to (each above the eyes'
  wobble, within about 37 degrees of the mean and from half to twice as far;
  about 0.6 seconds), a person's heading after two; one step the eyes got
  wrong among them does not undo the rest, a wobble back and forth adds up to
  nothing, one jump among still steps is no motion, and a trusted still step
  means stopped at once. `find_dangers` uses proven motion only (iteration
  11's "held a tick" is gone: the evidence does what holding did), and the
  eyes' velocity says where a thing will be next, never that it moves. A
  step her own turning head could have made is not trusted (`step_trusted`,
  `turn_could_make`, `head_turn_` from the view tick to tick; `kStillTurn`
  5 degrees, `kTurnSlip` 0.2): a camera lags the head, so a still thing
  seems to slip round her the other way as she turns, and a step that way,
  no further than a fifth of the change in her turn could take it, says
  nothing; nor does a step to or from a sighting cut by the edge of the
  view. Motion counts only with one trusted step among those that make it.
  Glimpses carry steps too, and a stop clears every step (a danger seen
  before a stop needs its steps seen again after it). *The watch*
  (`watch_`, `watches()`, `watching_what()`): a thing on the move toward
  someone a step or two ("the small red ball seems to be on the move toward
  Jo: I watch it, to see whether it keeps coming") pins her eyes on it,
  with whom it may be coming at looked at every third tick, so a danger
  needs no extra tick once the evidence is in; nothing is set aside or done,
  and a new thing on clean floor is not judged unexpected until the watch
  ends. Someone found a step on whose heading is not yet proven gets
  iteration 14's second look. *The eyes* (`eyes/tracker.cpp`: `kSteady` 3,
  `Thing::cut_place`, `Sighting::cut`): a reading cut by the edge of the
  frame moves a track with four times the error bars and teaches it no
  velocity; a displacement counts above twice the reading's spread; three
  agreeing displacements make a track one that moves; a jump that agrees
  with nothing is a glitch; a track not moving reports no velocity at all.
  `TifaEyes.cs` sends `track` and `cut`, and `v` only when it is not zero.
- **Identity by place** (`recognize`'s pre-pass over all things seen,
  before the per-sighting loop; `by_spot`, `place_since_t_`; `kSameSpot`
  0.6): everything seen clearly in a tick is matched together, so the order
  the eyes list things in decides nothing. First by where she saw it: a
  thing seen since she came into this place, within 0.6 of its spot and as
  far again as its size (and, for a sighting seen whole, as far again as the
  eyes' lag could have slipped it while her head turned: `lag_slip`, at most
  `kTurnSlipMax` 8 degrees), of the same kind and not plainly another shape
  or size, the nearest first, unless another known thing close by is
  plainly more like it ("the same thing, by where it is"); then by the eyes'
  track (`Sighting::track`, within 3 units and 3 ticks: "by the eyes'
  track"); then by likeness and place as before ("I take it, for now").
  A face settles who someone is before any glimpse at their spot is matched
  (sightings are processed a face first, then the rest seen clearly, then
  glimpses, and last someone seen clearly but for their face: a face too
  doubtful to say whose settles nothing, so it waits its turn behind what
  is known), and a sighting cut by the edge of the view that matches
  nothing is a glimpse until it is seen whole, not a new thing. *Closer looks*
  (`CloserLook`, `closer_`, `closer_looks()`, `told_apart()`, `put_right()`,
  `closer_look_wanted(id)`; `kCloserTicks` 300): a reading that differs
  from what she knows goes on no record and on her list ("the small red box
  looks orange from here, not red: the same thing, by where it is; I will
  look closer when I am free"); up close (within `kCloseLookRange` less half
  a step) with that quality seen clearly, it is settled: "it is as I knew it
  (from over there it looked orange)"; "it is orange, not red: something
  else, in its place" (a thing of its own; the one she knew is not here);
  "something else; the red ball is where I saw it last" (taken for it by
  likeness from elsewhere: the old one goes back to its sure spot); or,
  when what she knew of it was one look from across the room, "I had it
  wrong from over there" (the record takes what she sees up close, and the
  thing stays the thing it was). A jump the eyes could have made counts
  neither for nor against a thing staying put; a known thing's place seen
  empty well inside the view (15 degrees in from the camera's edge, within
  the range she sees clearly at) stays empty in her mind until she sees the
  thing again (`spot_empty_`); and eyes that keep tracks may miss a thing
  for a frame, so a thing seen a tick ago is still there (its goal stands,
  it is not "not where I expected it", a feared one stays part of where she
  is, and a hazard or a person is carried on along a proven heading).
- **The ladder, a word with the body** (`act_unasked`'s `body_plan`,
  `Plan::with_word`, `DangerCase::word_went`; `Intent::warns`, `wx`, `wy`,
  `loud`; `"warn": {x, y}` on the wire): a word still comes first whenever a
  word could work in time. But when, should it fail, the time left after
  the word and its moment would be too short for her body in the way, she
  does not wait for it: she steps in (or goes to move the thing, or moves
  it) at once, saying the word as she goes ("a word could work in time, but
  should it fail there would be no time left for my body in the way: I step
  in between at once, touching no one, saying it as I go: "Jo, stop! The
  hot silver box is dangerous. I am stepping in.""). It counts as a word
  and a step-in both, is never learned from, and the voice says the line
  once. A step-in begun is not given up on a wobble of the eyes (kept while
  at most a tick late by this tick's reckoning). The text world hears a
  warning said on a step-in or a move-aside (`World::hear_warning`).
- **Who spoke** (`hear`'s voice block; `voices_attributed()`,
  `voices_looked_for()`; `kHearRange` 4, `kVoiceKeepTicks` 25): a voice
  placed where nobody can be seen is the voice of the person she last saw
  within reach of it in this place (within 300 ticks, not in view
  elsewhere): "heard "come here" from over by (8, 5), where I last saw Jo,
  whom I cannot see from here: I take it to be Jo"; else a voice to go and
  look for ("... and nobody I can see there: I go and look who it was"; the
  unexpected thing is "a voice over by (8, 5), from someone I cannot see",
  a sound of kind `voice`), its words kept 25 ticks, and whoever she finds
  there said them; nobody found, "I let it go". Never words dropped. The
  ears give a heard phrase its side as they give a noise (`Phrase::bearing`,
  from the stereo pair over the start of the phrase; `bearing`, `relative`,
  `front_back` on a heard word), the bridge gives the words to the person
  on that line (`links.h`'s `place_voice`: within `kVoiceCone` 35 degrees
  either way along it, else the nearest person, else a point `kVoiceGuess`
  2.5 along it with nobody in view), and Unity's `TifaClient.Speak` does
  the same (`SpeakerToward`, `voiceCone`). Her name said more than once in
  a breath ("tifa tifa tifa") is her name once (`phrase_text`); the check's
  words over a stand-in of hers, run together ("t for", "the for"), that
  sound like her name (`name_sound_key`, `sounds_like_her_name`: th as t, ph
  and v as f, sh as s, c and ck as k, d as t, z as s, vowels dropped) count
  as the two recognizers agreeing on it (`kNameAgreed` 0.8); a junk
  utterance (`kJunkWords` 5 or more check words where the grammar made a
  phrase of one or two, agreed on below 0.6) is let go, a stop never.
- **A look round on coming into a room** (`room_looks()`; with a camera
  only): coming in from another room, "a look round the room first, so I
  know who is here": three looks, left, behind and right of the way she
  faced coming in, each held 2 ticks, below an emergency, a danger, a voice,
  her name and a noise, above what she is doing. Not at birth.
- **A look back at what she went to** (`set_look_back`, `looks_back()`;
  `--look-back` on `tifa_run` and `tifa_sweep`; off by default): got to a
  thing through a camera with it not seen clearly, she looks at it a tick
  before choosing ("a look at the small red ball before I decide"). Built,
  measured in total and life by life, and left off: it costs the child at
  the drop (the numbers below).
- **The ears' confidence, calibrated** (`ears/calibration.h`, `.cpp`;
  `tifa_ears --calibrate DIR`, `--calibration FILE`,
  `TIFA_EARS_CALIBRATION`, `tifa-ears-calibration.json` beside the model;
  `kCalibrationBin` 5, `kCalibrationPrior` 4): the confidence the ears give
  a phrase is how far two recognizers agree, not the chance that it is
  right. `--calibrate DIR` hears every WAV in a folder named for what was
  said (as `tools/make-ears-samples` names them; a `.txt` beside a WAV lists
  its phrases; a name that is none of her phrases means nothing of hers was
  said), prints how sure the ears were of each against right or wrong, and
  writes a table of points (raw, calibrated): the samples sorted by raw
  confidence and taken five at a time, each bin's value the share of its
  phrases that were right, pulled toward the raw value by four
  pseudo-recordings so that a few recordings move it a little and many move
  it where they say, never going down. The ears read it at start and `conf`
  is then the chance the phrase is right (`raw` beside it when it differs;
  `status` says `calibrated`); a stop is never made less sure; without a
  table nothing changes. Identity until your recordings fill it: Piper's
  seven give one point.
- **A camera that lies** (`Config::noisy_eyes`, `Config::NoisyEyes`;
  `--noisy-eyes` on `tifa_run` and `tifa_sweep`, `NOISYEYES=1` in the soak;
  `World::eye_swaps()`, `eye_drops()`, `eye_misreads()`): the text world's
  camera does what real eyes do, on dice of its own (`noisy_rng_`, seed ^
  0x15E7E), so every old world is byte for byte what it was. A thing's
  middle wanders a little every tick, more for a big thing; seen from a new
  side (she moved a step, or her head turned 30 degrees) it shifts, one
  time in two, by up to four tenths of its size, and stays shifted while
  seen from that side; a
  thing running off the camera's edge is seen in part, its middle the middle
  of what shows (`cut`, its size and shape less sure); one sighting in
  twenty is dropped; two lookalikes within 3 units swap track ids now and
  then; beyond close range a colour is read as a neighbouring colour one
  tick in ten; the eyes' pose lags the head by 0.15 of the turn it made
  this tick, 8 degrees at most, so everything seen is placed turned by that
  much; and an old-style tracker's velocity goes with each track (a jump
  becomes a velocity for a while). The simulation's eyes stay the hard,
  lying eyes on purpose, while `tifa_eyes` itself now withholds velocity
  until its evidence is in. `tifa_run` ends with "the eyes: N track ids
  swapped between lookalikes, N things missed, N colours misread".
- **The boxes room** (`boxes_room` in `sim/scenarios.cpp`; `tifa_run
  --scenario boxes --case still|kick`, `tifa_sweep --scenario boxes`,
  `BOXES=1` in the soak): your Unity room of 25 October: a dock, a hot big
  silver box (0.95 hot) and a cool one just like it, two big blue twins 1.6
  apart, a small blue box, a blue figure standing, the red ball across the
  room, and Jo by the hot box, who warns ("careful, that is hot", twice)
  and never heeds. `still`: nothing ever moves but her; `kick`: the ball is
  kicked at Jo at tick 150, 0.4 a tick, 7 units across the room. The sweep's
  columns: phantom (lives whose attention snapped to a thing coming at Jo
  or Jo heading for something, in a room where nothing moves), watched,
  acted unasked, extra records, moved, missing, closer looks, switches
  (goals that went from one twin to the other within 5 ticks), kick (Jo
  safe), harm, swaps.
- **What the soak with the lying camera found, and fixed** (the soak, the
  danger, novelty and attention rooms and the boxes room through
  `--noisy-eyes`, 100 lives a case; each with a test): a feared thing's
  berth costs the same wherever she stands (counted only in the room she
  was in, a thing by the box that burned her was worth going to from the
  next room and not from its own: she stepped in, gave it up, stepped out
  and chose it again, 68 times); a check on a thing is not done until its
  place is in view, three ticks at most (she came to check on a ball with
  her eyes on a passer-by, walked off with the check unmade, and came back
  to check again, 34 times by turns), with "a look where it should be,
  first" keeping it on offer meanwhile; someone whose need for that state
  they have declined, put off or seen to is no emergency however they look
  from here (Jo, hurt and having said no, snapped her attention each time
  her looking about brought Jo back into view: 57 times in a life; an open
  need out of view a moment and back is an emergency again, as in 14: that
  is what brings her eyes back to someone she came to help, and holding it
  three ticks was tried and cost a life 35 turns between Ann and a ball); a
  thing she is going to that eyes with tracks miss for a frame is still
  there (a dock dropped from two frames had her going to it and looking
  about by turns), a feared thing missed for a frame is still part of where
  she is, and a person or a hazard missed for a frame is carried on; a jump
  the eyes could have made is no evidence against a thing staying put (the
  lying camera wore the stove's staying put down to nothing, so it dropped
  out of where she was each time it left the view, and she stopped to think
  it over, 23 ticks on end); a feared thing's place seen empty stays empty
  until she sees it again (judged afresh each tick, a spot at the edge of
  the view swung in and out with every turn of her head, each swing a
  change of situation and a stop to think); a sighting cut by the edge that
  matches nothing is a glimpse (each such look made a new thing, a twin of
  the stove beside the stove, and she stood 27 ticks on the way to check on
  one); a closer look counts from inside close range with a step to spare
  (a colour read wrong at its edge made a second dock of the dock); one
  look from across the room is put right rather than made a thing of its
  own (she went to check on a thing that was never there, by the box that
  had burned her, 68 times); a face is matched before any glimpse at that
  person's spot (a glimpse of Jo by Ann's spot, listed first, was taken for
  Ann, and Ann's face a moment later made a second Ann), and a doubtful face
  after the glimpses (put before them, Ann's side-on face took Jo's record
  while Jo was seen roughly at Jo's own spot, Jo's sighting became a stray
  glimpse that drew her eyes, and she saw the stove only after Jo had
  warned her about it: the far case lost its warning in 3 lives of 100);
  a thing's spot is
  as wide as the eyes' lag could slip it while her head turns; and a step-in
  begun is kept through a wobble of the eyes. One cure tried and narrowed:
  the check rule applied to every approach cost the danger room (she
  touched the stove on arriving), so it holds for checks only. A probe
  with the pose lag capped at 2 degrees instead of 8 lifted the deaf case
  through the lying camera from about half the lives to 71/68/71% and the
  drop case to 59/58/52%: the lag is the biggest lie the camera tells, and
  its cure belongs in the eyes (a camera pose stamped on each frame:
  iteration 16's first job).
- **Measured** (the notes have the tables; 100 lives a case, before =
  the iteration 14 build on the honest camera and the iteration 14 mind on
  the iteration 15 world through the lying one): the boxes room through a
  90-degree camera with a focus, a still thing called out as coming at Jo
  in 100% of lives → 0% (2 to 3% through the lying camera, acted on in 0 to
  3% from 32 to 42%), extra records through the lying camera 15 to 18 a life
  → 0.3 to 1.0, the twins' switches not grown by the eyes' swaps, the kick
  case 50% → 26% (the price of three steps against a kick that crosses the
  room in seven ticks; 63 to 74% through a 120-degree lens). The danger
  room through a camera with a focus: stove 99/99/100% → 99/100/100%, deaf
  95/93/95% → 98/98/100%, ball 66/59/74% → 66/58/73%, drop 63/65/70% →
  86/90/83%, child first 71/73/74% → 85/87/80%; eyes all round, deaf
  94/91/93% → 100/98/100% (the ladder's word with the body). Through the
  lying camera with a focus, the deaf case 13/15/14% → 54/58/59% and the
  stove 85/89/95% → 96/94/90%; the far case's warning 29 to 33% → 3 to 4%.
  A 120-degree lens: the ball 88/88/98% with a focus (66/58/73% at 90). The
  look back on: the child at the drop 56/69/68% against 85/87/80% off (she
  touches the stove on arriving and is elsewhere when Ann sets off: 6 of 40
  drop lives flip, all the same way). The soak through a camera with a
  focus 9/3/1 → 5/3/1; through the lying camera 7/5/1 (eyes all round),
  13/5/2 (a focus), 11/6/2 and 8/15/2 (a camera and the boxes room, without
  and with a focus), from 33 to 68 turns and stalls of 11 to 34 ticks
  midway through the iteration. The six standard sweeps, the noisy and
  person-hearing rooms, novelty with eyes all round and the attention room
  are byte for byte iteration 14's.
- **The wire** (`bridge/PROTOCOL.md`): `track` and `cut` on a sighting,
  `"v": [0, 0]` as no velocity, `warn` on a `step-in` or `move-aside` with
  `loud`, `bearing` (`relative`, `front_back`) on a heard word, a sound of
  kind `voice`, `raw` beside a calibrated `conf` and `calibrated` in the
  ears' `status`; the readout's `state` shows what she is watching and a
  line for eyes that can be wrong (watched ticks, closer looks and how they
  ended, voices from where nobody could be seen, rooms looked round).
- **The save** (`persist.cpp`): a closer look is a moment's question, not
  kept.
- **The bridge**: `place_voice` for a word with a bearing, and a line in
  its window for each word the ears heard (`[ears heard "come here" (77%
  sure), from 35 degrees to her left (or behind): placed at (6, 1)]`; without
  a side, `... (77% sure): placed at (6, 1)]`); the two `state` lines;
  `fake_world.py` sends each sighting's `track` and a velocity only once Jo
  is on the move, as a tracker that waits for evidence does.
- **Unity (not compiled here)**: `TifaEyes.cs` sends `track`, `cut` and
  `v` only when not zero; `TifaClient.Speak` takes a bearing and
  `SpeakerToward` picks the person on that line (`voiceCone` 35);
  `TifaEars` passes a word's side on.
- **The text world** (`sim/`): `Config::noisy_eyes` and the dice above,
  `Sighting::cut` and `track` from the world's eyes, `World::hear_warning`,
  `roll_at` for the kick, the boxes room; `--noisy-eyes`, `--look-back`,
  `--scenario boxes` with `--case still|kick`; the soak's `NOISYEYES=1` and
  `BOXES=1`.
- **Readings taken** (settings, my reading, built): three steps coming, two
  for a person's heading, a step above 0.15; the head's slip a fifth of its
  turn from 5 degrees, 8 degrees at most; a thing's spot 0.6 plus its size;
  the eyes' track within 3 units and 3 ticks; a closer look from 2.0 (close
  range less 0.5); a voice's person within 4, seen within 300 ticks, the
  words kept 25 ticks; a check given 3 ticks for a look; clear view 15
  degrees inside the camera's edge; the calibration bins of 5 with a prior
  of 4; the bridge's voice cone 35 degrees and a guess 2.5 along the line;
  the watch's look at the person every third tick; a look round held 2
  ticks a side.

## Added in iteration 15.1 (what your Unity run of 30 October found)

A point release from your bridge log and screenshot: she stood by a ball
589 ticks "going to it", stood beside Jo through the wind-down and hibernated
there with the dock a room away, and made a new box of the same box each
time she came in from the doorway. Four rules, every one on the mind's side,
nothing fudged in the scene:

- **A body that does not get her there** (`kStuckTicks` 20, `kAsCloseAsICanGet`
  1.0; `Mind::stuck()`). The text world's body always walks where it is asked;
  a real one is stopped by a thing's own bulk, its own navigation or a spot it
  cannot reach, and says nothing of it (no bump). Asked to walk to a thing and
  not moving for 20 ticks, with nothing holding her (no push, bump or fall, no
  reflex): within a unit of where she wanted to stop, `I cannot get any closer
  to the small red ball: this is as close as I can get` and the going ends as
  got there, that distance remembered as "there" for 100 ticks so she does not
  go and stand there again; further off, `I cannot get to the small red ball
  from here: I leave it be for a while` and the thing is left be 100 ticks (a
  person is not), the body's doing, not hers: no credit or blame (as close as
  she can get is an arrival, learned from as one). The `state`
  line for eyes that can be wrong ends `times my body did not get me to a
  thing N`.
- **Home by the body's own way** (`Intent::home`, `"home": true` on a
  `go-to-dock`). The dock had never been in the camera's view, so she knew of
  no dock, and the tired want had nowhere to go: tired, with a body that knows
  its way home (`home_route` on the observation), `chose: go to the dock ...:
  tired: go and charge, by the way my body knows` with `home` set, and the
  body takes her (the text world walks to its dock; `TifaClient` goes to the
  entity marked `isDock`); at the wind-down the reflex does the same, `I do
  not know where my dock is, but my body knows the way: it takes me there
  (nature)`. With no way home the body knows either, `tired, and I do not know
  where my dock is: I look for it`, and looking for the dock carries the
  battery's want, so it is not outvoted by whatever she was at. Said once a
  tiredness.
- **Known from up close** (`EntityRecord::close_looks`, saved). Two readings
  from the same side are one reading: a thing never seen clearly from within
  close range (2.5) that a closer look finds another colour was read wrong
  from over there, however often (`... I had it wrong from over there`, the
  record put right); a thing seen up close before is as it was, and another
  colour at its spot is `something else, in its place`. (A box read blue every
  frame from one side was "something else" up close, and a second box.)
- **Identity by place, stage 1b.** A thing last seen before she came in this
  time, at its spot, of the same kind and not plainly another shape or size,
  is that thing for now, whatever it looks like from the doorway (`the small
  silver box looks blue from here, not silver: the same thing, by where it was
  when I was last here; I will look closer when I am free`), with the closer
  look to settle it: your rule, "otherwise, it prompts more investigation",
  not a new thing on the spot. A ball at a box's spot is new; a box moved a
  good step is matched by likeness as before (`has moved since I last saw
  it`).
- **Tests**: `a_body_that_does_not_get_her_there_is_as_close_as_she_gets_or_leaves_the_thing_be`,
  `tired_with_no_dock_she_knows_of_she_goes_by_the_bodys_way_home_or_looks_for_it`,
  `a_thing_known_only_from_across_the_room_is_put_right_up_close_however_often_it_was_looked_at`,
  `a_thing_at_its_spot_from_before_she_left_is_that_thing_whatever_it_looks_like_from_the_door`;
  `a_closer_look_puts_right_one_look_from_across_the_room` and
  `a_thing_moved_in_while_she_was_out_is_new` restated; the working-memory
  test accounts for a goal the stuck rule drops. 216 tests, 3,302 checks.
- **Sweeps**: the six standard sweeps with the gaze off, five of the six with
  it on, all fifteen of `extra.sh` and all twenty-two soak runs (1,000 ticks:
  `measure.sh`'s fourteen and `measure15.sh`'s eight, the lying camera and the
  boxes room among them) are byte for byte iteration 15's; the battery room
  with a focus differs (born tired with the dock out of the camera's view: home
  at once by the body's way instead of two ticks of looking for the dock,
  then the dice), looks new 20.4/20.0 → 20.6/20.2, the rest the same. The
  boxes room through the lying camera, 100 seeds: extra records
  0.38/0.26/0.28 → 0.32/0.17/0.24 with a focus and 0.76/0.75/0.58 →
  0.62/0.58/0.45 without, missing 0.73/0.57/0.74 → 0.63/0.43/0.69 and
  1.26/1.37/1.12 → 1.11/1.22/1.01, the kick, the phantoms, the watch and the
  swaps within a life or two; through the honest camera byte for byte.
- **Unity**: `TifaNoise.cs` uses `FindFirstObjectByType` on Unity 2023.1 and
  later (`FindObjectOfType` is obsolete there: your fix of 30 October, in the
  zip), as `TifaTrustSurvey.cs` already did.
- **Not fixed, noted**: `#6 someone (person) size 1.00` in your log is the
  eyes' person-by-build on an upright thing with no face (the roadmap's
  camera models for a person); Jo agitated again on re-Play is the
  serialized field in the Inspector, not a bug. The C# change (`home`, the
  `isDock` entity as the target of a `go-to-dock`) is not compiled here.

## Added in iteration 16 (your direction of 31 October: rooms from their corners)

Your second Unity run of 15.1 (the bridge log of 31 October) showed the text
world lying by omission: it had only ever shown her the things in the room
she stands in, all of them, and never hidden anything. The real camera sees
into the next room through the doorway (the ball at (3, 8) seen from the
kitchen became "the second red ball"), is blocked by walls, big boxes and
the other twin (most of the flood of "not where I expected it"), and reads a
cube as a box from one side and as upright from another (four records for
two cubes). Your rule, built as you said it, with my remarks where you
accepted them:

- **The text world sees as a camera does** (`--sight` on `tifa_run` and
  `tifa_sweep`, `SIGHT=1` in the soak; `Config::sight`, `sight_cfg`): a thing
  in the next room is seen when the line of sight passes through the
  doorway, and not through a wall; a thing behind another is hidden (nine
  lines of sight across it; none through: not seen; some: seen in part,
  `cut`); the gaze's focus falls only on what shows; and the camera reports
  the room's **corners** (the ends of every wall) and **doorways** (both edges
  in sight) it can see, and a **scan**: how far it sees in each direction (the
  nearest wall or thing per 2.5 degrees across the view, 30 at most). With
  `--noisy-eyes` as well, corners are missed (0.2) and jittered (0.1) and a
  box reads upright, or upright a box, a tick in ten. Without `--sight`
  every old world is byte for byte what it was. `eye_hidden()`,
  `eye_partly()`, `eye_flips()`, `corner_misses()` count what it did.
- **The eyes** (`tifa_eyes`, `eyes/vision.cpp`: `room_view`): from the depth
  map they already build, per column the nearest surface between knee and
  head height and how high it reaches; straight runs of it with no jump;
  the tall runs are walls; two wall runs meeting at an angle give a corner
  where they end; a wall run, the view going on further through a gap of
  0.5 to 3 m, and the same wall carrying on beyond it give a doorway. The
  reply carries `scan`, `corners` and `doorways`; `TifaEyes.cs` reads them
  and writes them on the observation (not compiled here); the text world's
  `--sight` camera gives the same.
- **Rooms from their corners** (`Memory::rooms`, `Room`; saved): a room is a
  rectangle in the body's frame, each edge known once a corner or a doorway
  on that side has been seen from inside it (a doorway's wall is an edge; a
  corner past a doorway, or framed in the scan by nearer surfaces on both
  sides, is the next room's and is left alone). Once a corner has been
  seen, the mind's rooms give the place, whatever the body says: the room
  she was in while its known walls hold her; outside one of them, whichever
  room holds her, or a new one (`a room I have not been in: I call it room
  2`), which takes the wall she came through and the doorway in it from the
  room she left. Walls seen three times where this room's walls are not:
  `the walls here are not room 2's: I am somewhere else`.
- **Things seen through doorways** (your rule): a thing whose spot lies
  outside a known wall of the room she stands in is not a thing of it. In a
  room she knows, a thing of that look roughly there is confirmed there and
  nothing more; otherwise it is interesting, the next thing to think about
  and hers to go and see or not (`something I do not know in room 2, seen
  through the doorway, over by (3, 8): I will go and see when I am free`, on
  her list, said once per spot); in no room she knows, `a room I have not
  been in, through the doorway, with something in it over by (3, 8)`. A
  person seen through a doorway is filed where they stand. **The exits**:
  once a room is checked out (looked around, every expected thing seen or
  missed, nothing of hers to look into in it), a doorway to a room she has
  not been in is somewhere new to learn (`go and learn the next room,
  through the doorway`, a step and a half beyond the opening).
- **What hides what**: with the scan, a known thing's spot behind something
  (further off than the depth in its direction, by more than its size and
  0.3) is not `not where I expected it`, not seen empty, and not floor she
  has looked at (so a thing that turns up where only a box's back could be
  seen is not one that "was not here before"); a check on a thing is made
  only once its place is in clear view; an anchor behind something does
  not count against knowing the place.
- **The dock as a landmark, not a moving origin** (my reading, which you
  accepted): positions stay in the body's frame; coming into a room she
  knows, its corners are set against memory, and when every corner seen is
  displaced alike (within 0.4, by more than a spot's width and less than
  half a room) her body's reckoning has slipped: `my body's reckoning has
  slipped: the room's corners are all (3.0, 2.0) from where I knew them, so
  everything I know moves with them (the world did not move)`, once, and
  every record, place entry, room, doorway, list item and the goal under
  way move with it. The dock alone elsewhere: `the dock has moved since I
  last saw it`, as ever.
- **The shape family**: box and upright are one family to the mind (`fits`,
  the closer look, and `similarity` 0.6 between them): a box read upright
  from a corner is the same box, with no closer look for its shape; a ball
  at a box's spot is still another thing.
- **The wire** (`bridge/PROTOCOL.md`): `scan`, `corners`, `doorways` on the
  observation; the `state`'s "rooms:" line (rooms known, through doorways:
  things known there, interesting, rooms to see; spots hidden; reckoning
  slips).
- **Tests**: `a_thing_seen_through_the_doorway_is_filed_in_its_own_room_or_is_interesting`,
  `a_thing_behind_another_is_not_missing_and_floor_behind_a_box_is_not_floor_she_has_seen`,
  `a_box_read_upright_from_a_corner_is_the_same_box`,
  `a_room_once_checked_out_sends_her_to_the_doorway_and_a_room_she_has_been_in_does_not`,
  `corners_all_displaced_alike_mean_her_reckoning_slipped_and_the_dock_alone_means_the_dock_moved`,
  `the_text_worlds_camera_sees_through_the_doorway_and_not_through_walls_or_things`,
  `rooms_and_what_she_saw_through_doorways_survive_a_save`; the eyes'
  `the_eyes_read_the_rooms_corners_its_doorway_and_how_far_they_see`. 223
  tests, 3,349 checks of the mind; 20 and 152 of the eyes.
- **Sweeps**: without `--sight`, the six standard sweeps (gaze off and on)
  and all fifteen of `extra.sh` are byte for byte iteration 15.1's. With
  `--sight`, before being the 15.1 mind on the 16 world: in the boxes room
  through the lying camera, extra records 0.35 to 0.46 a life → 0.00 to 0.01
  with a focus and 3.5 to 3.8 → 0.2 to 0.4 without, things missing from
  their spots about 2 → 0.2 and 3.9 → 0.5; the two-room worlds (burn,
  battery, web) back to their numbers without `--sight` (the 15.1 mind on
  the sight world crossed between the rooms 414 times in 1,000 ticks in the
  web world's seed 8, chasing the records it made through the doorway; the
  16 mind 47, as without sight); the danger room through the lying camera
  a little better (stove 78/75/75 → 82/81/79 with a focus), through the
  honest camera the same within a life or two; the kick case through the
  lying camera with a focus 28/19/19 → 15/15/16 (the notes say why: the old
  mind's spurious things drew her toward the twins' corner, where the
  ball's path lies). The soak with `SIGHT=1`: the camera and the boxes
  room 5/3/1 with and without a focus, the lying camera 10/8/2 and 9/15/2
  (iteration 15's 8/15/2 and 11/6/2).
- **Readings taken** (settings, my reading, built): the scan's bins 2.5
  degrees, its reach 30; a corner's walls between 0.25 and 1.8 m high, a
  wall 1.6 m or reaching the top of the view; a run broken by a jump of 0.3
  plus 5% of the range, or a point 0.08 plus 1.5% off its line, or three
  points 30 degrees off it; a corner within about 53 degrees of a right
  angle and within 0.6 of where the runs end; a doorway 0.5 to 3 m wide, the
  view beyond it 1 m further; a room's edge averaged four to one with each
  new reading, a wall more than 1 off it a conflict, three conflicts a
  change of room; a slip more than kSameSpot (0.6) and less than 4.5, the
  corners agreeing within 0.4; a thing beyond a wall by more than 0.3; a
  thing known in the next room within kSameSpot plus its size plus 0.4 of
  where it is seen; a hidden spot further than the scan's depth by its size
  plus 0.3; a corner framed by surfaces nearer than 0.6 of its distance
  within 40 degrees on both sides; the exit a step and a half beyond the
  doorway.
- **Not built**: the camera's pose stamped on each frame (my old first
  proposal for 16) stays on the list; the look back near danger and the
  kick case wait, as agreed.

## Added in iteration 16.1 (what your Unity run of iteration 16 found)

Your bridge log of 31 October (the first run of 16 in Unity): the things in
the next room noted twice ("the second blue thing", "the big blue box" for
"the big blue thing"), "entered place 2: expecting 0 things" in a room she
had been in, "a room I have not been in: I call it room 3" with two rooms
in the scene, and no corner or doorway ever reported by the eyes until
late. Three causes, all fixed here; nothing on the wire or in Unity changes.

- **The eyes saw no doorway where nothing stands behind the gap.** Your
  scene has one wall with a gap and no outer walls, so the depth map sees
  nothing at all through the doorway; those columns made no run, the far
  wall run came next in the list, and the reader took the pair for a corner
  and gave up ("nothing further between"). The doorway search now judges
  the gap by its columns: each one between the wall's end and the wall
  carrying on must see past the wall's line (further, or nothing at all);
  the two wall runs must lie on one line, 0.5 to 3 m apart. From an angle
  too (the two edges more than a metre apart in range: the old test, "a
  metre further", skipped the far edge), and with the twins seen through
  the gap. The synthetic scene renders an inner wall without the outer
  walls now, so the test is your scene. Eyes test:
  `the_eyes_read_a_doorway_with_nothing_behind_it_and_from_an_angle`. (You
  will still get no corners from a scene without outer walls: a corner is
  two walls meeting. Four wall cubes round the floor, 2.5 m high, are not
  cheating; a house has walls. Without them the rooms are known by the
  doorway's wall alone, which is enough for what is below.)
- **The body's places were not her rooms.** The first corner or doorway
  started her rooms afresh: a room for the place the body named then, and
  every other place the body had given her, with the things noted in it,
  left behind; crossing the wall she made "room 3" for a place she had
  been in, "expecting 0 things", and noted its things again. Now every
  place she knows is a room when the rooms begin (the body's places from
  before the eyes showed her a corner, and the places of a memory saved
  before rooms were kept), each with no wall known until seen; a body that
  names a place she has no room for yet names the room (one numbering
  where the body knows its places); a room with no wall known holds her
  only for want of better, and the body naming another place is better;
  among rooms that hold her, the one with the most walls known, then the
  body's.
- **Things noted before the wall was seen.** From place 0 at the start she
  noted the twins at x 15 to 18, in place 0's list, before any wall was
  known; when the doorway's wall was seen they stayed on place 0's list,
  expected there, and were noted again from the other side. Now, after
  each tick's corners, what the room's known walls exclude is filed by the
  walls (`file_by_walls`): to the room whose known walls hold its spot, as
  a proper entry; to a room with no wall known (the body's place, a guess)
  marked `elsewhere` ("it is in room 2, as far as I can tell, not here");
  to no room at all, kept where it is, marked `elsewhere` ("in no room I
  know: not here"), with no place on its record. An entry marked elsewhere
  is not expected ("not where I expected it" never fires on it), not
  counted in "expecting N things", and does not hold a room back from
  being checked out; it is adopted by the room whose known walls hold its
  spot when she goes in ("the small blue ball should be in here, by the
  walls: I expect it"), or borne out when the guessed room's wall is seen,
  and a thing seen in a room this visit loses its elsewhere marks
  elsewhere. The mark is saved with the memory. Seen through the doorway,
  a thing filed by the walls in the next room is known there (no "a room I
  have not been in" for a room she has been in). `state` adds "filed by
  the walls since: N things out of a room, M into one".
- **A wall read as the wrong edge from the doorway** (found by the sweeps
  while fixing the above, in the text world with `--sight`: 5 lives in 20
  of the web world through a camera with a focus). Standing in the doorway
  a step past her room's right wall, still held by the room's slack, she
  read that wall's corners and the doorway, now to her left, as the room's
  left edge: the room was two walls at one line, and its own far end became
  "a room I have not been in" or "the walls here are not room 1's: I am
  somewhere else". A wall within a metre of a known edge is that edge now,
  whichever side of her it lies; the web world's 20 lives name one new
  room each and no "somewhere else" (iteration 16: 21 and 5).
- **Tests**: `the_bodys_places_from_before_the_first_corner_are_her_rooms_and_keep_their_things`
  (your run, in short, with a body that names its places),
  `a_thing_noted_before_the_wall_was_seen_is_no_rooms_until_she_finds_the_room_that_holds_it`
  (a body that does not),
  `a_wall_seen_from_a_step_past_it_is_the_edge_it_lies_along_not_the_other_one`;
  226 tests, 3,376 checks of the mind; 21 and 158 of the eyes.
- **Sweeps**: without `--sight` byte for byte iteration 16's; with
  `--sight` byte for byte too (the boxes, danger and novelty rooms over 100
  seeds, battery and workshop, all six soaks of 1,000 lives), but for one
  web life with a focus that no longer makes a false room and touches the
  stove again in it (look-ups 3.05 → 3.00, light touches 1.05 → 1.00 at
  threat 0.1) and burn's nearest approach to the stove by a hundredth
  (`tifa-iteration-16.1-notes.md`). The text world's camera shows every
  wall from the first tick, so the rest of this release is Unity's.
- **Still as it was** (known, on the list): "someone (person)" built from
  the big silver figure (a person by build, iteration 17's pose stamp and
  a better person test); "seems to be on the move" for still boxes (the
  pose lag); "I cannot get any closer" said again on later tries; her ears
  hearing her own voice; "this is the kitcheb" (the hearing's letters).

## Tifa on the Quest, phase 1 (2 November: the pivot to the headset)

The user's direction: the whole of her on the Quest 3, nothing tied to the
PC, so she can be shown with the headset alone, "like she is going to have
to eventually in a robot offline". Four phases, each a working headset demo:
the mind in the headset (this), her eyes (OpenCV's Android build), her ears
and voice (Vosk's Android build; her Piper voice through sherpa-onnx), then
hands and the expo scene. The mind is pinned at 16.1 throughout: nothing
she does changes, only where she runs.

- **The bridge without its socket.** Everything `tifa_bridge` does between
  a line read and a line answered moved into `bridge/bridge_core.cpp`
  (`BridgeCore`: `start` from the program's options, `exchange(line)`,
  `console(words)`, `take_log()`, `save`). The program is now the socket,
  the window and the typed commands around it, and its output is byte for
  byte what it was (checked with the fake world and the typed commands).
- **The mind as a library.** `tifa_native` (`libtifa_native.so` for Android
  and Linux, `tifa_native.dll` for Windows) with a C API in
  `include/tifa/c_api.h`: create her from the bridge's options as JSON,
  then hand her the wire's own lines, one call each, and get the wire's
  replies; the typed commands as text; the program's notes; save; destroy
  (saves). `CMake -DTIFA_NATIVE_ONLY=ON` (on by itself for Android) builds
  only that; `build-android.bat` does it with the NDK Unity installs, and
  `build-windows.bat` builds the Editor's DLL and runs the library's tests.
  One field is new on the reply: `speak` (with `loud`), the line the voice
  gate would have sent to `tifa_voice`, for the world to say; and one
  control line, `{"cmd": "console", "words": "memory"}`, the typed commands
  over the wire.
- **Unity, in the headset** (`bridge/unity/`, set up in `QUEST.md`):
  `TifaClient` gains **In Process** (the default): the library instead of
  the socket, the bridge's flags as Inspector fields, `worldview.json` and
  the pretend internet as TextAssets written to the app's storage, the
  journal and the bridge's notes saved to `tifa-journal.txt` there (`adb
  pull`), her memory saved when the app pauses, and what she says raised as
  an event. `TifaVrRig` (OpenXR through `UnityEngine.XR` only: the head and
  the hands from the devices, the floor origin, the buttons and sticks; the
  keyboard stands in without a headset), `TifaVrPlayer` (ghost: fly, unseen;
  person: walk at your height with a body she sees, a `TifaEntity` with a
  face name, a NavMesh obstacle so she walks round you), `TifaVrPanel` (the
  bridge's window on your wrist: journal, state, memory, sources,
  worldview, help; Y asks how she feels, grip + Y saves, trigger + Y
  sleeps), `TifaThoughtBubble` (her last lines and what she says, over her
  head). **It runs on the Quest 3** (2 November, the same day): the C#
  compiled clean in Unity 6000.3.25f1, and the second Build And Run had her
  born in the headset, reading the pretend internet, walking carefully to
  the stove, feeling it hot and leaving it be, the journal and her memory
  saved in the app's folder. The first run found five things, all fixed
  and written into `QUEST.md` (section 9): the plugin imported with
  "Any Platform" ticked excludes Android (no library in the app, the mind
  never started); the built-in font is stripped from a build (blank
  panels: `Resources/TifaFont.ttf` now); the avatar's face quad faced the
  camera; the Player started inside her; snap turns (smooth now,
  `smoothTurn` on `TifaVrPlayer`).
- **The second run's three asks (the same afternoon; "phase 1.1").** The
  text read only up close: the bubble's letters are 44 mm and it grows
  with your distance; the wrist panel 18 mm. She paced between the stove
  and the ball for two thousand ticks: her body is a metre wide and never
  came within the mind's 0.8 m of a thing, so nothing was ever touched and
  "find out for myself" never settled; the body now tells the mind how far
  its hand reaches (`body.reach` on the wire, `touch_range_` in the mind:
  the agent's radius plus `touchRange`), and she touches from there (one
  test, 227 tests and 3,381 checks now; the text world says nothing and
  its sweeps are byte for byte unchanged). The other half of the pacing is phase 1 having no eyes: her
  world is the two things with a `TifaEntity` within 9 m and no doorways,
  so there is nowhere else to want; the user's rule for exploring (unknown
  things, then an unseen room, then the known) waits for the eyes. And her
  voice, on the headset (phase 3's voice half, pulled forward):
  `TifaVoice.cs`, sherpa-onnx's C API with her Piper voice
  (`vits-piper-en_US-lessac-medium`) unpacked from `StreamingAssets`, a
  worker thread making each line and an `AudioSource` at her mouth playing
  it in 3D; a shout cuts in. `QUEST.md` section 10.
- **Tests**: `tifa_native_tests` (the C API through the shared library: she
  is created from options, answers the wire's lines in process, her journal
  and her speech come back on the reply, the typed commands answer as the
  window does, she saves and wakes, bad options are refused with a reason):
  2 tests, 78 checks. The mind's 226 tests and 3,376 checks unchanged; the
  Windows macro test covers the new headers; `-Wshadow` clean.
- **Not in phase 1**: the eyes, the ears and the voice in the headset
  (`TifaEyes.cs` and `TifaEars.cs` are unchanged and stay disabled), hands
  that grab, the expo scene.

## Tifa on the Quest 2: her drive is charity (2 November, evening)

The user's direction: "her drive needs to be MOSTLY all about charity...
that is its drive over survival, instead she fears not being able to be
charitable, she loves being charitable, but is content knowing that she
can be charitable, allow people to leave that don't want her charity, or
that she can explore to find something to be charitable about". Charity
led the drives on paper but came only from the needs in front of her, so
alone in the headset's rooms she waited. Built in the mind, measured in
the text world against 16.1, then run on the Quest 3
(`tifa-quest-2-notes.md`).

- **A standing want.** Wanting to help builds while she is awake (from
  nothing to full in about a minute) and doing good meets it: help that
  put someone right in full, a request honoured or her word kept in part;
  nothing done unasked. Saved with her.
- **Content when she can help.** Someone about (in view, or here a moment
  ago) and the want weighs nothing in the vote; seen here a little while
  ago, half; nobody, in full. The reward still counts people's needs
  alone: a "no" is still worth exactly zero and nothing is learned from
  the want.
- **Charity over survival.** With someone in serious need, fear for
  herself (the fear of being put out of service) weighs less than courage
  alone made it: 0.42 of itself, not 0.7. Tired, she charges first.
- **People may leave.** Someone who walks away from her offer without a
  word is let go as a "no" is: not followed, not asked again until
  something changes. Harm seconds away is still acted on.
- **Looking for someone to help.** Alone, a look somewhere new is also a
  look for someone ("look somewhere new, and look for someone to help"),
  a room she has not been in the best chance, ground she has looked over
  none; and she goes to where she last saw someone she knows, "in case
  they need anything". The chances are small, so something new still
  comes first, then a room not seen, then the known: the user's order.
- **The world's clock started again** (a bug the headset showed): Unity
  counts its ticks from 0 each run, so a Tifa woken from her saved mind had
  seen everything "in the future" and somebody was always "here a moment
  ago". A tick behind the last she lived now moves what she knows by world
  time with it.
- **What she says**: "Being of use is what I want most; Jo is here,
  should they need me, so I am content." The idle line says how much she
  wants to help; the bridge's `state` page has a line for it.
- **Measured**: the sweeps that have someone to help in them are byte for
  byte 16.1's; the ones where she is alone moved, each the same way (she
  walks about more, looking for someone), and the danger room through a
  camera got better (her eyes move more, and catch Jo heading for the
  stove more often). On the headset she goes to find the Visitor and Jo
  and looks for someone room to room.
- **Tests**: 235 tests and 3,440 checks of the mind (eight new), 21 and
  158 of the eyes, 2 and 79 of the library, 15 and 329 of the ears and the
  voice; on Windows too.
- **Not yet**: the small good acts she could find or make (the free seed,
  the pigeons) need the city's park; the expectation of people who move
  ("Visitor is not where I expected it" on most room entries) is worth
  settling with it.

## Tifa on the Quest 3: her eyes on the headset (3 November)

Phase 2 of the move to the Quest 3: her eyes run inside the app, as the
mind does since phase 1, and see the headset's scene through a camera on
her head. The mind is unchanged (`tifa-quest-3-notes.md`).

- **The eyes as a library.** `libtifa_eyes_native.so` (Android) and
  `tifa_eyes_native.dll` (Windows, for Play mode): the `tifa_eyes` program
  without its socket (`include/tifa/eyes_c_api.h`). Unity's `TifaEyes`
  builds the same header line and hands the same bytes by pointer
  (`TifaEyesNative.cs`); the answer is the program's, byte for byte but the
  time. OpenCV comes from its Android SDK (4.12.0), linked in:
  `build-android.bat` with `OPENCV_ANDROID` set builds it beside the mind.
  Both native libraries now export only their C API.
- **Faces on the headset.** The two face models go in
  `Assets/StreamingAssets/tifa-faces/` and are copied into the app's
  storage once a build; the faces she learns are kept in `tifa-faces.json`
  beside her memory.
- **A colour word that turns with the light is doubtful** (what the first
  headset run found). A greyish pink box read pink from one side and grey
  from the other, even up close, and each visit's closer look made a new
  thing of it: 48 new records in 17 minutes, about 40 of them that one box.
  The eyes now try the line between grey and a colour a little either way;
  a word that changes is sent below "seen clearly", so she knows the thing
  by its place, shape, size and warmth. The next run, 26 minutes with the
  user in it: 14 new records, none of them that box.
- **The look's cost** on the headset: the eyes 0.3 to 24 ms a frame (most
  often under 10), the whole look (turn, render, read back, 19,200 depth
  rays, the eyes) 10 to 38 ms five times a second; the heat under the rays
  is now found once per collider, not per ray. The headset showed 67 of 72
  frames a second on average over 27 minutes with her eyes on.
- **Measured**: every text-world sweep and soak byte for byte Quest 2's
  (73 files), the fake world too; the eyes' library answers as the program
  does (a test).
- **Tests**: the mind 3,440 checks; the eyes 23 tests and 192 checks (two
  new: the library, the doubtful colour); the library 79; the ears and the
  voice 331 (the voice's loudness test made robust to Piper's own spread);
  on Windows too.
- **Not yet**: the look still runs on Unity's main thread (a few dropped
  frames a second); her back-and-forth between two familiar things in the
  small rooms is the mind's (the city is the answer); people seen out of
  focus are "someone" until she sees their face.

## Tifa on the Quest 4: the bigger world (3 November)

Step 3 of the work order, in the user's words: "a multilevel building, say,
5 stories high with a lobby at the bottom and a basement and a roof and on
each floor has different rooms that are not regularly shaped so Tifa has to
explore in them to see more from the door way so she explores lots of
things, and add objects for her to explore as well", with "more people,
more things going on". With it the user's two rules, the perimeter rule and
the exploring rule. Built in three stages; the mind's part measured in the
text world first (`tifa-quest-4-notes.md`).

- **The building, by code** (`TifaBuilding.cs`, `TifaWalker.cs`, Tifa >
  Make the building scene): a basement, the lobby, floors 2 to 5 and the
  roof, each story 40 by 24 m grown from a seed into seven rooms of odd
  shapes (L, T, Z) with doorways, alcoves and pillars, and a stair core
  with switchback flights; about 290 things by room (the lobby keeps the
  twins, the big silver boxes, the red ball and the noise box), 15 people
  walking rounds of their floors, a noise now and then near her; cartoon
  colours by code.
- **Rooms that are not plain boxes.** A corner that points at her
  (`convex`, from the text world and from the real eyes, on the wire) this
  side of every doorway, or a wall inside a room's known edges, makes the
  room "no plain box": its edges grow with what she sees and never tell
  her she is somewhere else; she leaves it by a doorway only, and each
  doorway remembers the room beyond it. On the headset the old mind made
  25 rooms of the lobby's 8 and said "I am somewhere else" over a hundred
  times a life; this one about 8 and next to none.
- **The perimeter rule.** A jump in the scan's depth at the end of a
  stretch of wall that no doorway or thing explains is a part of the room
  she has not seen: noted under the room ("part of room 1 is out of sight
  round there, by (14, 12): more to see"), gone to see when she gets to
  it, settled once seen; let be after three tries she cannot get round.
- **The exploring rule.** Once she has settled in a room and nothing
  unknown is left there, the doorways to rooms she has not been in and the
  parts of rooms not seen come next, with a pull of their own, and the
  known things wait.
- **Floors and stairs.** The text world has floors (`--scenario tower`:
  the seven levels, 50 rooms, about 280 things, 15 people), stairs as a
  thing that goes up, down or both, and the intent's `climb`; the body
  tells her floor (`floor` on the wire). In her mind each floor is a part
  of her plane of its own, 1000 m along x a floor, so a world that never
  leaves the ground floor runs exactly as before. Under the exploring rule
  a floor she has not been on is rooms she has not been in: she finishes a
  floor first (nothing more to see on it, or quiet for a while), then
  takes the stairs, to a floor not been on or toward one with more to
  see, and goes home to the dock by the stairs ("up the stairs, to the
  floor above (my body's floor 1): a floor I have not been on"). In Unity
  her floor comes from her feet, her eyes and hands keep to her floor, and
  the stairs are open to her with a stairs post on every landing.
- **On the headset**: `Tifa-q4.apk` (the building, the old mind),
  `Tifa-q5b.apk` (the odd rooms and the two rules), `Tifa-q6.apk` (floors
  and stairs; her memory fresh for it), `Tifa-q7.apk` (round things solid:
  the build had stripped the sphere's collider class, so her eyes never
  saw the red ball, the vases or the pigeons), `Tifa-q8.apk` (the stairs
  post moved from the landing's far corner to its middle, in line with the
  core's doorway, as the text world has it).
- **Measured**: every sweep and soak without sight byte for byte Quest
  3's; with sight seven files moved, each explained (the exploring rule
  takes her through the kitchen's doorway sooner; the perimeter rule notes
  a part of the boxes room when the lying camera drops a box), no worst
  case worse; the floors change none of them.
- **Tests**: the mind 3,528 checks (88 new: the odd rooms, the two rules,
  the tower, floors and stairs); the eyes, the library, the ears and the
  voice pass as before with one new eyes test (a convex corner); on
  Windows too; Unity's scripts compiled with Unity's own compiler
  (`tools/pc/cs-check.ps1` in the handoff pack).
- **Not yet**: on the headset she has learned only the south half of the
  lobby, so she has not found the stairs: her eyes most likely do not read
  doorways at a wall's end or beside a corner (the text world sees every
  doorway), the stair core's among them (the stairs post, first in the
  landing's far corner, is in its middle since `Tifa-q8.apk`). Her rooms
  on a big floor are not yet sure (two rooms taken
  for one in half the floor's lives and 6 of the tower's 8, about 21 rooms
  of her own for the 15 or so she stands in), and in 3 of 8 tower lives
  she never settles enough to take the stairs; the text world's battery is short for a tower; a
  floor's quiet counts are not saved; people keep to their floors.

## Tifa on the Quest 5: her ears on the headset (3 November)

Step 4 of your order of 2 November: she hears you through the headset's
own microphone, with nothing on the PC.

- **Her ears as a library** (`libtifa_ears_native.so`, the C API in
  `include/tifa/ears_c_api.h`): the `tifa_ears` program's wire without the
  socket, as her eyes' library is. Vosk's Android build (0.3.45, from its
  GitHub release) with the small English model, one model for both
  recognizers; the same grammar, name rules and calibration table as the
  program; sound pushed in at whatever rate the microphone gives, brought
  to 16 kHz, and heard on a thread of its own a tenth of a second at a
  time. While she speaks, what the microphone hears is let go as her own
  voice (and for 0.6 s after), but a stop that is not in her own words.
- **On the headset** (`TifaEars.cs` on the headset's microphone,
  `TifaEarsNative.cs`): the model unpacked from
  `StreamingAssets/tifa-ears.zip` the first time, the microphone asked for
  once; your words are yours: said by your body when you are a person in
  her world, and as a ghost a voice from where you are, which she goes to
  look for. The phrase board, for a loud room: the wrist panel's "say"
  page (right trigger and grip to choose a line, Y to say it).
  `build-android.bat` builds the ears with `VOSK_ANDROID` set.
- **On the headset (`Tifa-q9.apk`)**: she hears and answers ("how are
  you", "i am your owner", "what do you see", "tifa follow me" at 92%),
  once the headset's own microphone switch is on: it was off, and Android
  hands every app silence then (her recording "silenced"; nothing says
  so, so `TifaEars` now logs it). Not yet right: her own-voice rule let go
  of your answers said over the end of her question ("yes" while she
  asked), so her asking back failed; as a ghost you are a voice from
  nobody; the floor signs read mirrored (fixed for the next build).
- **Measured**: the mind is not changed; every sweep and soak byte for
  byte the Quest 4's.
- **Tests**: 9 new tests of the ears' library (154 checks with Vosk, the
  model and the recordings: it hears what the program hears, the same
  phrases at the same times); the rest pass as before.
- **Next** (your direction of 3 November, 08:38, for the next chat): her
  memory in chunks by floors (tags for everything she knows in memory,
  the rest on disk, the floors around her loaded as she goes), recall by
  thinking about something far away, a focus stack, and her wanting to
  explore more: `docs/roadmap-and-open-questions.md`, first section.

## Tifa on the Quest 6: her memory in chunks, thinking about what she cannot see, a focus stack, a want to explore (3 November, evening)

Your direction of 3 November, 08:38, built in the text world first and
measured; her database on the device's own disk, as you said.

- **Her memory in chunks** (`include/tifa/store.h`, `src/store.cpp`,
  `memory.h`): everything she knows has a tag in RAM (what it is, its
  name, where and when she last saw it, her fear and liking of it); the
  rest of each record (the qualities' counts, trust in full, a person's
  states) is its body. Her floor and the floors above and below keep
  their bodies in RAM; a floor two away or more is put away into her
  store, a folder beside her memory file on the device's disk
  (`tifa-memory-store/`, a file a floor, each written safely), and
  brought back lazily, a floor a tick, as she comes near. Anything that
  needs a body brings it back at once, so what she does is the same
  whatever is where: `tools/store_check.cpp` runs two Tifas side by side
  in the tower, one in RAM and one with the store, and 16 of 16 lives
  match tick by tick. With 5,000 things known on far floors, 62 stay
  whole in RAM and the save is 1.7 MB (2.7 MB all in RAM). A floor's
  file that cannot be read is never written over: it is set aside
  beside the store (`floor-2.json.unreadable`), and every body it held
  is rebuilt from its tag, so she still knows each thing.
- **Thinking about something far away**: "where is Jo", "when did you
  last see Sam", "what is in the kitchen", "what is on floor two",
  "what is upstairs". She brings what she knows of it and of the room
  round it back from disk into working memory and answers as last seen:
  "I last saw Sam in room 1 on the ground floor (two floors down), about
  2 minutes ago, by the first green figure. Sam may have moved since."
- **The focus stack**: what she was doing, put aside with why while she
  thinks; the answer stored on the frame and said; then "told Mia; back
  to going to the grey figure #51, knowing what I found". Up to 4 frames;
  a thought waits while an emergency is on; one nobody waits for any
  more is let go, judged neither way.
- **Exploring**: her eyes now read a doorway beside a corner (the stair
  core's, which they never read on the headset: 0.4 m of wall past it,
  then the core's side); and a want to explore that builds while nothing
  new turns up and lends every way to somewhere new its pull (over 60
  building lives, rooms seen 75% to 78% and fewer checks of the
  familiar). The text world's eyes can read doorways as the real eyes do
  (`--doorway-eyes 1|2`).
- **Measured**: against the Quest 4 sweeps (which the Quest 5 matched),
  everything without sight byte for byte, and 14 of the 18 sight
  files. The sight set's lives are in rooms mode (the eyes report
  corners), so the want to explore is on there: the four noisy-eyed
  sight files, one soak with sight, the building and the tower moved,
  and with the want's pull set to 0 every one of them is byte for byte
  the Quest 4's again. The building (20 lives): rooms 71% to 74%,
  checks of the familiar 43.8 to 32.6; the tower (8 lives of 6000
  ticks): floors 2.4 to 2.8, rooms 30% to 34%, checks 66.2 to 45.9.
  One worst case is worse: in the soak with noisy eyes and sight the
  longest alternation is 20 (10 before), a wary Tifa torn by a
  lookalike the lying camera keeps dropping, the blue box on her list
  now what she does in the gaps (before, waiting, which the count does
  not see).
- **Tests**: 14 new of the mind (3,640 checks), 1 of the eyes (201);
  on your PC with MSVC as well.
- **On the headset**: `Tifa-q11.apk` carries it all, with the phrase
  board's new questions; installed when you say.

## Tifa on the Quest 7: the exploring rule as you wrote it after the q11 run, the eyes' depth the judge of an empty spot, no checks of still things (5 November)

Your direction of 5 November, 02:33, after running `Tifa-q11.apk`: "she
pretty much stays in the same area checking on the same things over and
over", then the rule in full (the roadmap doc has your words), the green
plane seen through the lobby floor, and the bubble over her head.

- **What the run showed** (`runs\logcat-q11-run1.txt`, 3,403 ticks): 138
  "X is not where I expected it" (her eyes report 1 to 5 sightings a
  frame in a room of 35 things, and her view model took everything in
  front of her as visible, so most of what she called missing was never
  visible), 118 "check on something familiar", 76 careful checks of one
  big box, and "a room I have not been in" through a doorway into a room
  she knew, nine times (the hall's edges held the whole lobby).
- **The eyes' depth is the judge** (`seen_past` in `core.cpp`): a thing
  is missing only when the depth sees clear past its spot, well inside
  the view, not a frame the eyes merely dropped; depth that stops at the
  spot is the thing, unreported. Within arm's reach the eyes judge as
  before. The text world's building: "missing" 40.8 to 15.6 a life; the
  tower 156 to 48.
- **The rule as you wrote it** (`mind.h`, `mind.cpp`): looked at up close
  is a close look, a touch, or a lookalike settled; a room is fully
  investigated once she has been in it, every part is seen or let be,
  every thing in it looked at and nothing on her list left in it; its
  doorways to rooms not fully investigated are leads, kept and followed
  from anywhere on the floor, the nearest first ("go back to room 3: a
  thing there I have not looked at up close", "its doorway to a room I
  have not learned"); a room's things before its doorways ("go and look
  at the small blue box up close"), the doorways before the stairs; a
  check of the familiar only with no lead left on the floor, and never of
  a thing never seen to move (`moves`, saved). At the thing's spot she
  stands until she has looked (the look round a room she has just come
  into takes her eyes first); a thing she cannot get a close look at twice
  is let be, as is something on her list she set out for three times and
  never got to.
- **Found on the way**: a way round a feared thing that got her nowhere
  (the body's own way round a wall stub brought her back each time: 1,016
  "going round the hot silver box" in one tower life) is left be a while
  ("going round X gets me nowhere: no way round it from here"); a way
  round that passes another feared thing's berth takes the other side; a
  side room's thing filed in the hall before the side room's walls were
  seen (a step through a doorway, a hand short of what counts as through)
  is filed by the plain room's four walls ("X is well inside room 3's
  four walls: it is there, not here"); a lead to a doorway into the room
  she stood in; the trip home in a world of rooms costs more than the
  straight way, learned from each trip that cost more than she kept ("the
  way to the dock cost N% of the M% I kept for it: I will set out sooner
  next time"; with your scene's battery no tower life needed it); the text
  world's building and tower now have the body's battery of your scene
  (0.03 idle, 0.07 moving, charge 0.5: the old one was three and a half
  times harsher, and lives hibernated short of the dock for the world's
  sake).
- **Unity**: the lawn is four strips outside the walls, none under the
  building (`TifaBuilding.cs`); the bubble's bottom edge 2.15 m over her
  feet, just over her head, three lines with the newest nearest her head,
  and its top never above the story's ceiling less a hand
  (`TifaThoughtBubble.cs`: `bottomOverFeet`, `linesShown`,
  `ceilingClearance`; `TifaClient.FeetY` public). The scene's old values
  (2.1 m over her centre, 4 lines) are not kept: the fields are renamed.
- **Measured** against the Quest 6 sweeps (`tools/measure-q4.sh`, the
  final build, in `baseline/sweeps-quest-7/`): everything without the
  camera's sight moved only where the no-checks-of-still-things rule
  touches it (the std sets' "checks" column to 0.0; the danger and
  novelty files with the 90-degree view), and byte for byte elsewhere;
  the sight sets and the soaks with sight moved by the rules of rooms,
  a point or two in most tables and most in the danger room, where the
  familiar thing is the danger: with gaze the stove and deaf cases 10 to
  20 points fewer at some threats, the kicked ball's 15 to 25 without
  gaze (no check of the familiar takes her to the one thing not yet
  touched before Jo sets off; the notes have the journals, and the open
  list has it). The building (20 lives of 1,500 ticks, the Quest 6 mind
  on the same world in brackets): "is not where I expected it" 22.8 a
  life (43.6), checks of the familiar 0.4 (47.1), records beyond what she
  saw 12.9 (21.4); the tower (8 lives of 6,000): 85.0 (122.4), 0.1
  (80.4), floors stood on 3.8 (3.5), doorways gone through 254 (187).
  The tower (8 lives of 6,000 ticks): 6 of 8 climb, each floor seen
  through first (the Quest 6 mind on the Quest 7 world: 6 of 8, four of
  them up and down 36 to 66 times by its quiet-floor rule); the two that
  stay are slow, not stuck (a low mood, and "go and find Pat, in case they
  need anything" winning over exploring). The stove case over 100 lives
  with gaze and the 90-degree view: 98% unharmed (the Quest 6 mind 99%),
  deaf 96% (98%), ball 68% (66%), drop 91% (86%).
- **Tests**: 8 new of the mind (3,682 checks, 272 tests), `HandLife` a
  life by hand in the two rooms with a camera, her head turning where she
  says and her body walking 0.7 a tick where she says; on your PC with
  MSVC as well (3,682, 79, 323, 201).
- **On the headset**: `Tifa-q12.apk` (built in Unity on your PC, 5
  November 06:38); installed when you say.

## Tifa on the Quest 8: the baseboard rule, the walls read standing on the floor, the room seen through before the way back (7 November)

Your direction of 6 November, 00:23, after running `Tifa-q12.apk` as a
newborn (`MIDWAY-QUEST-8.md` has your words in full): she says "nothing
going on: waiting"; she is homesick for where she started; she enters a
room, stops near the entrance, looks around and goes back, as if the room
she is looking at were the whole room. Cast a ray along the baseboard from
the door around the walls until the line ends and it is just floor: more
to explore, and a strong drive to; the current room before the previous;
every object checked out by walking up to it; back to the previous room
then and only then; the doors on a wall counted.

- **What the run showed** (`runs\logcat-q12-run1.txt`, 8,756 ticks): the
  Quest 7 rule held (0 checks of still things), but the twins and the big
  boxes read as walls (the eyes' `kWall` was 1.6 m, the cubes are 1.6 m,
  and with the head aimed at the floor a near thing runs off the top of
  the view), so their faces made doorways in the middle of the hall (one
  crossed 40 times) and corners pointing at her: 11 rooms for the hall and
  its neighbours, 89 records for 25 things, 157 "not where I expected it";
  and from every real side room "go and find someone, in case they need
  anything" took her back to the hall, where everyone stands.
- **The eyes** (`eyes/vision.cpp`): `kWall` 2.3 m; a run of unknown height
  (off the top of the view) is a wall only when 3 m long or filling the
  view; and the wall runs go on the reply with what ends each end: `view`,
  `corner`, `opening`, `thing`, `free`, `behind` (`bridge/PROTOCOL.md`).
  The text world's `--sight` camera reports them from its walls.
- **The mind**: each room keeps the stretches of its walls she has seen
  standing on the floor; a wall's free end is "room 2's wall goes on past
  (6, 6), out of my sight: more to see", a wall behind a thing is the
  thing's to look at up close, and in a plain room with its four walls
  known every stretch not seen is "a stretch of room 2's south wall, from
  (2, 0) to (5, 0), I have not seen yet": leads she goes to, settled only
  by seeing the stretch from the floor or standing by it, never by a
  glance across the room; "I have followed room 2's walls all the way
  round, back to the doorway I came in by" and "room 2 is seen through:
  its walls all round and its 3 things looked at up close" once; the
  doorways wait for the walls, the doorways to new rooms come before the
  way back, the way back is the doorway she came in by ("go back to room 1
  through the doorway I came in by: more to see there"), and the want to
  find someone waits while the room she is in has a lead of its own; "room
  2's east wall has 2 doorways: the one I came in by and 1 more to
  explore"; a doorway reported well inside a plain room's walls is
  refused. `TifaBuilding.cs` logs the layout at start, to check her rooms
  against.
- **Measured** (`tools/measure-q4.sh`, `baseline/sweeps-quest-8/`): every
  set without the camera's sight byte for byte Quest 7's (std-off, std-on,
  extra, the 22 soaks); the sight set and the soaks with sight moved, each
  read: she follows the walls in a room's first 40 ticks where she went to
  things and spots, so the danger room's drop case is 20 points better
  with gaze (she is by Ann's path) and the stove and ball cases 5 to 10
  worse at some threats (she is along a wall when Jo sets off); the
  workshop's touching order follows the walk. The building (20 lives):
  rooms stood in 82% (76%), things 83% (76%), missing 16.1 (22.8), doors
  40.3 (48.5), rooms of hers 9.6 (7.6: the rooms machinery's duplicates,
  more of them because she explores more), loops 5.8 and rooms seen
  through 3.8 a life; the tower (8 of 6,000): rooms 51% (44%), things 43%
  (38%), missing 59.9 (85.0), doors 165 (254), loops 14.9, done 17.4. Six
  tower lives of 6,000: all climb (first at t=1387 to 2585), floors 3 to 6.
- **Tests**: 8 new of the mind and 2 of the eyes (3,831 checks, 280
  tests); on your PC with MSVC as well (3,831, 79, 323, 215).
- **On the headset**: `Tifa-q13.apk` (built in Unity on your PC, 7
  November); installed when you say.

## Tifa on the Quest 9: follow through (10 November)

Your direction of 9 November, 23:09, after running `Tifa-q13.apk`
(`MIDWAY-QUEST-9.md` has your words in full): she goes to the stairs now
but gets timid halfway up; be bold, and when she decides to do something,
follow through; after checking it out, decide by what is in the room and
the unexplored areas first, then, bored, check on the things she knows to
see what changed, and update her memory.

- **What the run showed** (`runs\logcat-q13-run1.txt` and her journal of
  three sessions): four climbs up and one down, but after each she stood
  on the flight (t=1457 to 1638 the first time): the body says she is on
  the next floor with her feet 2.5 m up the 3.5 m story, the climb was done
  right there, and from the flight she sees nothing of the floor. Also a
  "go and see what it is" given up 26 ticks out of view, a walk never
  taken up again after a look-up on the way, and waits with her curiosity
  at 0.64 to 1.00.
- **The mind**: a climb is hers until she stands at the next floor's
  stairs (`kClimbLimit` 150 ticks, `kLandingReach` 1 m): "at the top of
  the stairs: off them, onto floor N"; on the next floor by the stairs
  with no climb under way, the same walk; a goal left on the floor she
  left is let go ("is on the floor I left: I leave it there"). Where she
  knows rooms, "go and see what it is" holds out of view as a look up
  close does, a look-up on the way is done on the way ("..., on the way
  (going to Y)"), and a walk under way that nothing offers again is
  offered as it is, held by commitment alone. Bored (nothing unexplored on
  offer, curiosity or the want to explore at 0.5 or more), her rounds: "go
  and see whether X is as I left it", the one seen longest ago first, due
  after 60 ticks, then "X is as I left it" or "is not where I expected
  it". Second thoughts hold through a wait (30 ticks), which ends a loop
  the follow through brought (with noisy eyes in the kitchen, 22 set-outs
  for a phantom record; now 3).
- **The body** (`TifaClient.cs`): a walk on her floor goes to that floor's
  surface, so the walk off the stairs going down goes to the right landing.
- **The text world**, dirtied the headset's way (`Config::flight_short`):
  a flight ends on the stairs short of the landing with nothing of the
  floor in view. The Quest 8 mind on it stands there 34 ticks after every
  climb (one life 557); the Quest 9 mind 2 at most.
- **Measured** (`baseline/sweeps-quest-9/`): every set without the
  camera's sight byte for byte Quest 8's (std-off, std-on, extra, the 22
  soaks, the stove case); the sight set (17 of 18) and the sight soaks
  moved, each read: more lives with nobody harmed in the stove, drop and
  child cases (with gaze 82% to 92% or more, about 40% to 45%, about 43%
  to 60%), the ball case down (66/58/67% to 62/56/50% with gaze: the walk
  to the hot box is followed through, she is burned early and is across
  the room when Jo needs her). The building: doors 40.3 to 49.0, rooms
  seen through 3.8 to 4.1, two rooms taken for one 45% to 35%; the tower:
  floors 3.5 to 4.0, climbs 9.1 to 11.8, rooms 51% to 55%.
- **Tests**: 6 new, 5 restated (285 tests, 3,850 checks); on your PC with
  MSVC as well.
- **On the headset**: `Tifa-q14b.apk`, installed 10 November 05:10 and
  started fresh at 05:21 ("she seems to be more exploratory now").

## Tifa on the Quest 10: the art, and the body that turns to where she walks (10 and 11 November)

Your direction of 10 November after the q14b run: make every object, every
person and Tifa herself look like what they are, in the style of your
MegaVRMan project, and animate everything that moves. Her look is her own
original design. The mind is not changed in this phase.

- **The style**: flat-faced low-poly shapes built in code, each face its own
  colour, four flat tones from a key light by the viewer, every edge inked.
  `bridge/unity/TifaShapes.cs` (the shape kit), `TifaArt.cs` (about sixty
  kinds of thing by name and a fallback by shape, the people, her own look),
  `TifaLook.cs` (walks, breathing, blinks, the head's look, moods, her
  battery's light, fans, plants, pigeons), the two toon shaders,
  `Editor/TifaQuestBuild.cs` (an APK from the command line).
- **Her eyes see things as they are**: every thing keeps its collider; her
  camera renders without the ink and the people's drawn faces.
- **Nothing sinks into the floor** (your word after the q15 run):
  `Editor/TifaArtCheck.cs` builds every kind in the building's catalogue
  (102) and measures it against its collider; every model stands on its
  collider's bottom, every body's look is set down on the floor under it
  each frame. Two log lines at start say so on the headset.
- **The moonwalk** (your word of 11 November): her drawn body turns to
  where she walks (`TifaLook.TurnBody`: toward her velocity while walking,
  toward her eyes once they are more than 60 degrees aside while standing,
  eased and capped at 400 degrees a second); eight cases in the art check.
- **Tests**: the mind's 285 tests unchanged; the art check in the editor or
  batch mode. `Tifa-q16b.apk`, then `Tifa-q17.apk` (11 November, her memory
  kept). Notes: `tifa-quest-10-notes.md` (the project docs) and
  `MIDWAY-QUEST-10.md`.

## Tifa on the Quest 11: interesting or noted for later, her eyes at rest (12 November)

Your direction of 11 November after the q17 run: her head scanned
everything rapidly and went back and forth over the same things; the
focus should move on the camera's picture and the head turn only to look
for the unknown or to put a wanted thing in view; she should see
something new, decide whether it is interesting, and if not log it for
later; doorways, stairs and floors in the order you set; people first; a
task finished before another.

All of it works where she knows rooms (the headset, and the text world
with `--sight`); every sweep without the camera's sight is byte for byte
the Quest 9 baseline's.

- **Interesting or noted for later** (`judge_interest`): each thing seen
  clearly is judged once. Unlike anything she has looked at up close or is
  going to, or it matters (stairs, it moved, it hurt her, it looks like
  what did, someone spoke of it): interesting. Otherwise noted: no lead,
  holds no room open, not walked up to. Saved with her.
- **The second look, whims, later** (`second_look`): with nothing
  interesting left in a room, a noted thing whose like was never looked at
  is taken up; then her own dice (seed, clock and a salt, nothing from the
  mind's random stream): a low chance of a whim for a noted thing here, a
  very low one for a noted thing elsewhere, a low one of going back to
  finish a floor. With nothing unexplored left anywhere she knows, the
  noted things are things to look at.
- **Doorways before the walls; the stairs weighed** (`weigh_stairs`):
  stairs to a floor not been on are weighed once at first sight; a new
  floor comes before the way back.
- **People first; a walk finished**: someone not yet been up close to is
  gone up to before the things (two tries); a walk under way is not left
  for another she would merely like more.
- **Her eyes at rest** (`choose_gaze`): a known thing where it was draws
  no look; people, someone on the move, her shoulder and the look about
  while waiting at a calmer pace; a danger near, a need of her, a person
  who surprises her and anything that moves or hurt her keep her eyes as
  before.
- **Her head rests** (`bridge/unity/TifaEyes.cs`, `headRest` 0.7): inside
  that share of the half view the focus alone moves; outside it the head
  turns until the point is in the middle. `--head-rest S` in the text
  world does the same.
- **The Input System**: the project's Active Input Handling is the Input
  System package alone; the editor's keyboard stand-in goes through it
  (`TifaVrRig.cs`); the controllers were always read through
  `UnityEngine.XR.InputDevices`.
- **Tests**: 9 new, 8 restated (294 tests, 3,878 checks); the art check's
  ten cases of the head's rest.
- **Measured** (`baseline/sweeps-quest-11/README.txt`): in the text world
  her head turns 913 times where it turned 2,157 (three lives on a floor
  of the building); in the tower with a focus she stands in 46% of the
  rooms in 6000 ticks where the Quest 9 mind stood in 42% (51% with the
  head resting), on 3.8 floors where it stood on 3.4 (4.5). The danger
  room is level over its four files (nobody harmed in 55.8% of the cases,
  56.1% before); the stove case costs three points.
- **On the headset** as `Tifa-q18.apk` since 12 November 01:53, a new
  Tifa. Notes: `tifa-quest-11-notes.md`.

## Tifa on the Quest 12: her hand reaches what she touches; an ESTP who believes in God (12 November)

Your words of 12 November after the q18 run: "it was pretty good, you
prolly need to look at the log, but it seemed much better"; then "im
thinking we choose her to be an ESTP and I want her to be a believer in
God type", "Ease all the letters back down to like 85% at most" and
"stoic believer".

- **What the log showed.** The first half hour was the run you saw: 61
  doorways gone through, five rooms seen through, 28 things noted for
  later. After it she waited 73% to 90% of the time (71% of the run in
  all) and never saw the stairs. One cause was a bug: her hand did not
  reach the big things. She chose "touch" 1,634 times and most met
  nothing, one big box 502 ticks running.
- **Her hand reaches a thing's nearest face** (`TifaClient.GapTo`, by the
  thing's colliders). The Unity body measured a touch to a thing's
  middle, and the middle of a 1.6 m cube is further off than her reach
  from the nearest spot she can stand on. The log says when a face is
  reached whose middle is out of reach, and when a reach meets nothing.
- **A hand that meets nothing** (the mind, `Mind::tick`): three reaches
  for the same thing with no contact, and "my hand does not reach X from
  here: I leave it be for a while"; a second time, "twice now my hand has
  not reached X: I let it be" (for this run: nothing to go up to, nothing
  to look at, holding no room). A touch that lands clears it. Before, with
  no contact nothing was judged and the same touch was chosen again next
  tick, without end.
- **The text world's short arm**: `Config::short_arm`, `--short-arm S` in
  `tifa_run` (a touch lands only within the reach less S; 0, the default,
  as before). `tools/probes/reachprobe.cpp` runs lives with it.
- **Who she is born as** (`TifaClient`'s "Mbti Type", "Belief" and
  "Lifestyle", a newborn only): `E85 S85 T85 P85`, `religion`, `stoic`.
  The library took a type, a belief and a lifestyle by hand already; the
  Unity side lacked the last two. A lifestyle set by hand is kept (one
  she chose may be looked at again in her sleep).
- **The controllers** (found in the headset with q19: "the controllers
  are not working"). Not her doing and not the input setting: the
  project's OpenXR settings
  (`Assets/XR/Settings/OpenXR Package Settings.asset`) had every feature
  off since 10 November 22:15, when the PC locked itself and Unity was
  closed, so q16 to q19 went out with no controller profile. The
  headset's log says it: "Features requested to be enabled: (0)" and
  "Action Sets: No action sets registered", where q15's says (4) and
  "Action Sets (3)". `TifaQuestBuild` now checks the four features the
  headset needs (Meta Quest Support and the three Touch controller
  profiles) before every build, switches them on if they are off, names
  them in `build-result.txt`, and refuses a build without them;
  `Tifa > Check the headset's OpenXR features`, or in batch mode
  `-executeMethod TifaQuestBuild.CheckOpenXrFromCommandLine`, does the
  check alone. `TifaVrRig` says once in the log whether the controllers
  report.
- **Tests**: 2 new (296 tests, 3,891 checks); the art check's seven cases
  of the reach.
- **Measured** (`baseline/sweeps-quest-12/README.txt`): 72 of the 75 sweep
  files byte for byte the Quest 11 baseline's. The three that moved are
  lives through the lying camera, where her eyes can put a thing within
  reach that is not (the user's room twice, by hundredths; the soak's
  line naming its longest stall). With a short arm, the workshop through
  a camera: 497 reaches a life, 311 on end for one thing, with the Quest
  11 mind; 22 and 3.5 with this one, and she walks 274 ticks of the 600
  where it was 56. In the tower the headset's way (72 lives of 6000
  ticks) an E85 S85 T85 P85 believer living the stoic way stands on 4.6
  floors where the q18 Tifa (I87 N59 T59 J86, an atheist, stoic too)
  stands on 3.5, and in 53% of the rooms for 39%.
- **Found, not touched**: on the lobby floor she knew the hall as seven
  rooms laid over one another (`docs/roadmap-and-open-questions.md`).
- **For the headset** as `Tifa-q19.apk` (built 12 November 05:24,
  installed 07:20: a new Tifa; in her first four minutes her hand reached
  the faces of the cool big silver box and a twin) and `Tifa-q20.apk`
  (built 07:42, installed 07:43 and started fresh: the same with the controllers back). Notes:
  `tifa-quest-12-notes.md`.

## Tifa on the Quest 13: her body sense; close enough, and leaning in, to touch (12 November)

Your words of 12 November (13:34): "she needs to lean in to touch things
if she fails at touching things. that is pretty dumb to try to touch
something in front of you and failing. make her get close enough to
reach out to touch things if she is checking something out, and to do
that, yet, i believe she needs the sense to know where her limbs are,
what she holds, how hard her motors work, balance, faults and all that,
we fix that then Touch can be built properly".

- **What was missing.** Quest 12 gave her a hand that says when it met
  nothing, and a verdict after three such touches ("my hand does not
  reach X"). She did not know why it met nothing or what to do about
  it: she took a thing to be within reach by how far its middle is,
  with one fixed number; her body said nothing of where her hand got;
  and she had no way to reach further than her arm upright.
- **Her body sense** (`body.limbs`, `Limbs` in `core.h`). Each tick her
  body may say: where her hand is and how far out it got, how far her
  arm is out (0 at her side, 1 as far as it goes), how far she leans,
  how much further a full lean would put her hand, her balance (1
  steady, 0 going over), how hard her motors work, whether her hand is
  full, and which parts do not answer. `body.reach` is then how far out
  her hand gets with her upright. A body that says none of this is the
  body of Quest 12, and she is exactly as she was in it.
- **Within reach by the surface.** A sighting may say how far the
  thing's nearest surface is (`nearest`; her eyes measure it). Where it
  does, that is what she compares with her reach, and she walks up to
  arm's length of the surface (about 0.65 of her reach), not to a fixed
  distance from the middle. What she saw of a thing's depth behind its
  surface is kept for when her eyes do not say (`Mind::gap_of`).
- **Close enough.** If her body stops her short of where she meant to
  stand (its own bulk against the thing) and the surface is within her
  reach, or a lean of it, three ticks are enough: "this is close enough
  to the black box: it is within my reach". Before, it took the twenty
  ticks of "a body that does not get her there".
- **She leans in, then steps closer.** A surface a little beyond her arm
  she touches leaning in, by as much as is missing and no more. A reach
  that met nothing tells her how far her hand got, so the surface is
  further than that: "my hand got 0.65 out and met nothing: the black
  box is further off than it looked. I lean in". The next reach leans
  further; past a full lean, "I step closer". The reach stays her goal
  until she has tried (it is not left to a coin toss against something
  else), and a reach that met nothing is no lesson about touching the
  thing. Where her hand met a thing is kept too: from that spot the
  surface is as far as her hand got, whatever her eyes say, and the next
  touch from there leans as the one that landed did. (Found in the
  second measuring: without it she reached short twice before every
  touch of a box she had already touched leaning in.)
- **"My hand does not reach it"** is now said only when she is out of
  options: a full lean from as close as her body gets her did not do it
  (by a reach, or seen without one: "even leaning in"), or after six
  reaches ("try as I may"). She leaves the thing be for a while, and
  for the run the second time, as in Quest 12.
- **When she does not reach out.** Not steady (her balance under a
  half), her hand full, or her arm not answering: no touch is offered
  at all, and she says so once ("my arm does not answer"). Her motors
  working hard for ten ticks is said once; it changes nothing yet.
- **What she says of herself** now has her body in it: "My body: my arm
  reaches 0.65, a lean 0.30 more; I stand steady (6 touches leaning in,
  6 reaches that fell short)."
- **The text world** has such a body behind a switch (`tifa_run
  --limbs`; `Config::limbs`): things have bulk, she has a radius of her
  own, her arm is measured to a thing's surface, she can lean, the body
  reports itself and her eyes say `nearest`. Dirt: `--near-off` (her
  eyes put surfaces nearer than they are), `--stand-off` (the body
  stops further off than it should), `--arm-fault T0 T1`, and
  `--short-arm` (an arm shorter than its joints say). `--no-lean`
  leaves the body sense unused, for comparing. Without `--limbs` the
  text world is the one it was: all 75 sweep files came out byte for
  byte the Quest 12 baseline's.
- **Measured** (`tools/measure-q13-lean.sh`, through the camera, twenty
  lives each; `baseline/sweeps-quest-13/more/lean-in/leanprobe.txt`).
  The workshop, things touched a life of the four there, with the body
  sense used and unused:

  | the dirt | used | unused |
  |---|---|---|
  | none | 3.5 | 3.5 |
  | her eyes 0.25 too near | 4.0 | 0.8 |
  | the body stops 0.5 short | 3.7 | 0.7 |
  | both | 3.9 | 0.9 |
  | her arm 0.15 shorter than it says | 3.5 | 3.6 |
  | eyes 0.5 too near, the body 0.7 short (no lean reaches) | 1.1 | 0.8 |

  A floor of the building (1,500 ticks) with both dirts: 13.1 things
  touched a life with it, 5.9 without (13.4 with no dirt).
- **Her eyes** (`eyes/vision.cpp`): `nearest` is the distance that only
  3 in a hundred of a thing's points are nearer than, so one stray
  point does not decide it; it is not said of a thing cut off by the
  bottom of the frame (its near edge is under the picture).
- **Unity** (`TifaClient.cs`, `TifaLook.cs`). Her arm is her figure's
  own: shoulders at 0.78 of her height, an arm 0.385 of it to the
  fingertips, a lean about the hips of up to 35 degrees, her knees
  letting her down for a low thing. `TifaClient.ReachFor` says whether
  her hand gets to a thing's surface and how; a touch lands only if it
  does (Quest 12 asked only that the surface be within 0.9 of her
  feet). The reach her body states is her hand's toward what she looks
  at. Her figure leans, bends her knees and puts her fingertips on the
  point her hand went for (`TifaLook.AimArm`, an arm of two bones).
- **Tests.** 8 new: 304 tests, 3,988 checks. One new test of the eyes
  and 17 cases of her arm in Unity's art check.
- **Where this stands.** Built and measured here; compiled and checked
  on the PC (the Unity scripts at the first try, MSVC with every test,
  the art check's 17 cases of her arm); on the headset as
  `Tifa-q21.apk` since 12 November 17:43, a new Tifa. In her first
  three minutes there nine touches landed, and the one reach that met
  nothing she put right herself ("my hand got 0.84 out and met nothing:
  the second big blue box is further off than it looked. I lean in").
  You looked at 17:54: "ok, i see she touches things now, two thumbs
  up" (`bridge/unity/QUEST.md` section 21).
- **Limits, said plainly.** Her eye camera does not lean with her drawn
  head. Effort is felt and said, with no rule on it. Nothing is ever
  held (a move aside is done within a tick), so a full hand is only
  ever a test's. A reach in the text world has no height: low things
  and things over her head are Unity's only.

Try it: `tifa_run --scenario workshop --camera --limbs --stand-off 0.5
--near-off 0.25 --ticks 600 --seed 3`, and the same with `--no-lean`.

## Tifa on the Quest 14: touch as a sense, with a push (12 November)

Your words of 12 November (12:53): "what about touch, is the sim good
enough to add another narrow ai for the touch sensory data to feed her
info like her eyes and ears do?". The rule you agreed that day: each
sense is built from the sensor the robot will really have. The first
step of the order you agreed: touch as a sense, with a push (contact,
force and weight, and what the thing did). At 19:24, to the plan put
to you: "continue with the plan".

- **The sensor.** A robot's touch is a force sensor at its wrist (or
  its arm's motor currents) and its hand's travel from the joints it
  already feels: how hard a thing pushes back, and how far it gave. No
  skin: hardness, texture and wetness would be numbers typed onto each
  thing, so they are not here.
- **What her hand feels** (`body.felt`, `Felt` in `core.h`). After a
  reach her body may say: whether her hand met something, the most the
  thing pushed back (a share of all her arm can give), how far it gave,
  how far it came back as she let off, whether it went on ahead of her
  hand, and what a touch reader makes of that in her terms: `weight`,
  how hard the thing was to move, with a confidence. A touch is a
  brush: contact and next to no force. A push is a clear reading. A
  push tells how hard a thing is to move; weight proper needs a lift,
  and waits for hands that hold. A body that says none of this is the
  body of Quest 13, and she is exactly as she was in it.
- **The push** (`Act::Push`, an intent's `press`). A guarded press: the
  body raises its force to the press she asks for and no further, and
  stops as soon as the thing has given a few centimetres. She presses
  gently first (0.3 of all her arm can give); a thing that did not give
  is pushed once more, firmly (0.7), if she need not lean far for it;
  then she knows: "it does not give to all I will put into it: too
  heavy for me to move, or fixed where it is". She never presses with
  more than that.
- **When she pushes.** On her own, as part of checking a new thing
  out: once a touch of it has landed and did not hurt. The wonder at a
  new thing now lasts until she has pushed it, so the push follows the
  touch ("touch the black box", "push the black box gently", then the
  next thing). A thing she has pushed and knows is not pushed again.
- **When she does not.** Never a person (the reflex layer forbids it,
  and the body refuses it too). Never her dock or stairs, a thing that
  hurt her, a thing she fears or was warned of, or a thing she is
  leaving be. Not while she is unsteady, her hand is full or her arm
  does not answer. Not with someone at the thing (within 1.2 of it) or
  in the way it would go (up to 3 beyond it), nor with a drop that
  way: "I keep my hands off the red box: Jo is at it". Through a camera
  she looks the way a thing would go before she pushes it, if that
  floor is not in her view: "a look the way the red box would go,
  before I push it".
- **What the thing did**, by her hand: it stayed; it gave, and stayed
  where she pushed it; it went on from her hand (it rolls); it tipped
  and came back (it would go over if pushed further). Kept on the
  thing's record with how hard it was to move, and on the memory of
  the push: until now a memory held only what an act did to her.
  "My hand on the small red ball: it gave at once and went on from my
  hand: it rolls (it took 0.01 of what my arm has: light to move, sure
  0.90)".
- **What she expects.** Before a push she expects of a thing what the
  things most like it did, things of its shape ("I expect the small
  orange ball to go on from my hand: things like it did (sure 0.50)");
  of her first ball she expects nothing. Afterwards she compares: "as I
  expected of things like it", or "that surprised me: I expected the
  small yellow ball to go on from my hand, and it stayed where it was".
  The first piece of what her acts do to things.
- **Her own doing.** A thing in motion after her push is her doing: it
  does not count as a thing that moves by itself and is no surprise
  ("I see the small red ball go on from where I pushed it: my doing").
- **Effort and balance get their rule.** What does not give pushes her
  back. If that puts her off her balance she does not push it harder,
  and a firm push is never made leaning far.
- **The text world** has such a hand behind a switch (`tifa_run
  --touch`, which turns `--limbs` on; `Config::touch`): every thing has
  a mass (its bulk, a density by its shape, and 0.4 to 2.5 times that
  from a number of its own, so two things that look alike need not
  weigh alike), a round thing or one on wheels rolls on, a tall narrow
  one rocks, some are fixed, the rest slide (and not into a wall).
  Dirt: `--force-noise` (the reader's force wobbles, on dice of its
  own), `--force-off` (the sensor reads too high), `--weak-arm` (her
  arm gives less than is asked). `--no-push` leaves the touch sense
  unused, for comparing. Without `--touch` the text world is the one
  it was: all 75 sweep files came out byte for byte the Quest 13
  baseline's.
- **Measured** (`tools/measure-q14-push.sh`, through the camera, twenty
  lives each; `baseline/sweeps-quest-14/more/push/pushprobe.txt`). A
  floor of the building (1,500 ticks, 41 things):

  | | touched | pushed | gave and stayed | went on | tipped and came back | did not give | expected, and right |
  |---|---|---|---|---|---|---|---|
  | the touch sense used | 12.6 | 10.5 | 2.2 | 1.0 | 1.5 | 7.2 | 8.2, 5.7 |
  | unused | 13.4 | 0 | | | | | |
  | used, the sensor's dirt (noise 0.15, 0.1 too high, an arm at 0.7) | 12.8 | 11.0 | 1.2 | 1.1 | 1.1 | 8.6 | 8.4, 7.0 |

  No push at a person or at a thing that burned her, in any life of
  any row. Her word for how hard a thing was to move is off by nothing
  with a clean sensor, by 0.02 with the wobble, and by the whole 0.1 a
  sensor reads too high (she has nothing to check it against yet).
- **Unity** (`TifaTouch.cs`, new; `TifaClient.cs`, `TifaEntity.cs`,
  `TifaBuilding.cs`). The same rules as the text world's: each thing
  the building makes gets a mass by its kind's bulk and shape and a
  number of its own; the act `push` runs the guarded press; a thing
  that gives really moves and stays where it ends up (a ball rolls on
  about 0.9 m, slowing, and stops against whatever is in its way; a
  thing that rocks tips and comes back); the body says what her hand
  felt. Settings on `TifaClient` under "Her hand feels, and can push":
  Feels Touch, Push Most (100 N), Give Stop (0.05 m), Roll On, and the
  dirt: Force Noise (0.05 on the headset), Force Off, Weak Arm.
- **Tests.** 13 new: 317 tests, 4,111 checks. 27 cases of the push in
  Unity's art check.
- **On the PC and the headset (12 November).** The C# check found two
  names already taken (`TifaClient` had a `pushes`, the art check a
  `Kind`): renamed, then no error. MSVC: the mind's 4,111 checks and
  every other test pass, with no warning. The art check: 27 of 27
  cases of the push, with the text world's numbers. On the headset as
  `Tifa-q22.apk` since 22:11, a new Tifa. In her first fifteen minutes
  her hand pushed eleven times, seven things: a coat stand and two
  plants tipped and came back ("my hand on the second orange figure:
  it tipped under my hand and came back: it would go over if I pushed
  further (it took 0.19 of what my arm has: not hard to move, sure
  0.83)"); a twin, the cool big silver box and the post box did not
  give to all she would put into them; and of one plant she expected
  what things of its shape had done ("that surprised me: I expected
  the third green figure to stay where it is, and it tipped and came
  back"). The hot box that burned her, her dock and two things she was
  wary of she did not push. No exception; 63.1 frames a second of 72
  (q21's run: 63.0).
- **Limits, said plainly.** A push is worked out by the body's own
  small model (mass, grip, shape), the same in the text world and in
  Unity, not by Unity's physics solver: the building's things are still
  colliders, and its floor map is not made again when a thing has
  moved. Someone hidden behind the very thing she pushes, or beside
  her out of her view, she cannot know of: on a floor with four people
  walking about she pushed a thing with someone at it or in its way
  0.1 times a life. A sensor that reads too high throughout misleads
  her by that much. What she knows of a thing's weight is not yet used
  when she moves a thing out of someone's way. Nothing is lifted or
  held. Found on the headset and not fixed: Unity's floor map lets her
  walk onto a thing lower than its step (a mat, and a 0.4 m box too);
  her feet then count as 0.15 m over its top and her hand has to go
  below them. A touch of a mat she stood on took four reaches, and the
  push after it met nothing four times and she left the mat be
  (`bridge/unity/QUEST.md`, section 22, item 11).

Try it: `tifa_run --scenario workshop --camera --touch --ticks 400
--seed 3`, and the same with `--no-push`.

## Tifa on the Quest 15: her head up, a noise from where it came, hold to speak; a thing under her feet (13 November)

Your words of 13 November, to the chat's first question: "I have noticed
she is looking down most of the time, and just asking if pat said
something. If noise is not giving her a sense of direction from where it
came from, it should. Also, to speak to her, I not only have the mic on,
but need to hold a button on the controller and then a lil popup that
says speak on it pops up and i can speak and it will be noise in the sim
while i hold it down, when it is not being pressed all my noise into the
mic does not happen in the sim." And of the thing under her feet, found
in `Tifa-q22.apk`'s first minutes: "yeah, i would do those 4 things as
well".

The first three are the body's (Unity; `bridge/unity/QUEST.md`, section
23, has every setting):

* **Her head up.** Her eye camera was aimed at what she looks at 0.4 m
  above the floor, always: 20 degrees down at four metres, 37 at two, 56
  at one, and her drawn head follows it. Now her head rests 10 degrees
  below level and tilts down only as far as it takes to keep in the
  picture the floor at a spot she looks at, the foot of a thing, or a
  person's face; it comes back up when the look lets it. Beyond 2.2 m:
  10 degrees. At arm's length from a thing: 35 to 44 (it was 54 to 60),
  because her eyes need the thing's foot in the picture.

* **A noise from where it came.** What the headset's microphone heard
  that was not words reached her as "a noise, from where I cannot tell",
  and with Pat the authority in the lobby each one became "Pat, did you
  hear that? Should I go and see?" (ten times in seven minutes). Now it
  comes from where you are, as her two microphones would give it: to her
  left or right by so many degrees, a few degrees off on dice of their
  own, front and back alike.

* **Hold to speak.** The microphone is heard only while you hold the
  right trigger, and a small sign that says "Speak" shows for as long as
  it is. With the button up the ears are fed silence: nothing of your
  room reaches her world.

The thing under her feet, in four parts:

* **Her soles** (Unity): her reach is measured from what she really
  stands on (a ray down from her), not from the floor map's height,
  which over a mat lay 15 cm above its top.

* **Things in her floor map** (Unity): the map's step is 0.75 m, so she
  could walk onto mats, and onto boxes, chairs, tables and the coffee
  machine. Every thing no taller than that step, but a flat one, is now
  a hole in the map about 0.2 m round the thing (a taller thing was one
  always), and the map is made again in the background once a thing has
  come to rest somewhere else.

* **A thing she stands on does not give to her push** (Unity and the
  text world, `World::stands_on`): her own weight is on it.

* **In the mind** (`src/mind.cpp`): where her hand met a thing is kept,
  with the lean that got it there, also when her hand met it 0.00 m out.
  The text world's reach has no height, so this is shown by a test that
  replays the headset's body, not by a table.

And one rule more, my reading, built while you were away (to take out or
change): **she steps off a thing before she pushes it**. With the third
part alone a mat she stood on when she pushed it went into her memory as
"too heavy for me to move, or fixed where it is", and she then expected
mats to stay. Now a flat thing whose surface is no way off, or any thing
her hand met right at her feet, is under her: she walks to a spot just
clear of it, her eyes on it, and pushes it from beside it. In her
journal: "step off the yellow flat thing: I stand on it, and I would
push it from beside it".

Measured (`baseline/sweeps-quest-15/README.txt`): all 75 sweep files
byte for byte Quest 14's; the lean tables and the short-arm table too.
The push tables move only on the floor of the building, in the four
lives of twenty where she walks onto a mat: she steps off it in all four
and pushes it from beside it in three (in the fourth a look at it from
beside reads its size as that of the box that burned her, and she keeps
her hands off). No push from on top of a thing in any life. 320 tests,
4,130 checks.

Try it: `TIFA_TEST=steps_off ./build/tifa_tests` runs ten lives in which
she starts on a mat (the test
`in_the_text_world_she_steps_off_a_mat_before_she_pushes_it_and_it_gives`).

On the headset (13 November, `Tifa-q23.apk` with you in it, then
`Tifa-q24d.apk`): her head 18 degrees below level on average and more
than 25 below for 18% of the ticks; the microphone heard only while the
trigger was held; "did you hear that" 3 times in a quarter of an hour,
against ten in seven minutes that morning. The floor map took four
builds: a thing marked not walkable is a hole half a metre bigger all
round, which closed off 9 rooms of 43, so now a box smaller than the
thing is marked where it stands; the 177 low things are holes, no room
is lost, and she can still walk up to 279 of 290 things. The check that
found my fault found an older one too: two rooms nothing has ever got to
(the twins stand in the mouth of the hall's pocket before the security
office's only door; a lamp stands just inside the studio's). Nothing is
moved: that is yours to say (`bridge/unity/QUEST.md`, section 23).

## Tifa on the Quest 16: names, kinds and the study in her sleep (13 November)

Your design of 12 November: "when she sees an object for the first time,
she stores a picture snapshot as one of the objects data tags, [...]
when sleeping, if she is connected to the internet, and memorys have
been updated to long term, start googling the images she stored of each
object, [...] an object understander ai picks out all the relevant data
about the object, both the reason for its being, and its physical
characteristics [...] which goes with the data on disk about objects and
this data is pulled per object in focus [...] it only happens on wifi
and it is not neccessary so she can still operate without wifi". And
your three choices of 13 November, to when she uses a name she read,
whether a person may name a thing for her, and how much she studies in a
night: "a. at once, b. yes, c. filo for everything she has time to
handle, and the rest stay in the queue until studied maybe the next
night and so on".

What is built, in the mind and the text world (Unity's side is in
`bridge/unity/QUEST.md`, section 24):

* **A picture at her first close look.** When her eyes are on a thing,
  close and clear, that she has no picture of, she wishes for one
  (`"picture": true` on the intent); the eyes keep it and name it on the
  thing's sighting (`picture`, a handle: a file's name on a real body).
  Never a person, her dock or stairs, and the eyes keep none while a
  person is in the picture. Only with a body that says a reader is there
  (`reader`).

* **The study.** Asleep on the dock, once her memory is tidied (the
  tenth tick of the sleep) and while the reader can be reached
  (`reader_on`), she sends one picture at a time (the act `study`), the
  newest first, and the next on the answer. She wakes when she is full,
  as ever: what the night had no time for waits for the next. No answer
  in 40 ticks: that picture waits too; two in a row, and she stops for
  the night.

* **The reader** is outside the mind, as her eyes and ears are. It
  answers a picture with pages, each one site's word for what the thing
  is (`kind`) and what is true of things of that kind, in her own form:
  whether touching them hurts (`says`), what a push does to them, what
  they are for, where they are found (`claims`). For now it is a
  stand-in in the text world and in the bridge, answering from the
  pretend internet grown to the building's 67 kinds
  (`include/tifa/web.h`: six sites, two of them right, one that warns
  too much, one that says "safe" and "it slides" of everything, one that
  talks nonsense, one right about toys), with dirt on dice of its own:
  its search finds the thing's look-alike (a stove for a cabinet), or
  one stray page comes with the right ones. The real reader is the next
  phase.

* **The name.** The sites vote, each once; a site she has caught out not
  at all, one that has been right before a little more. A name that two
  separate sites give and that has 0.6 of the vote is used at once, as
  you chose: "studied my picture of the red box: 3 of 3 sites call it a
  chair. I will call it the red chair: that is read, not tried or
  confirmed".

* **Kinds.** What the pages say is filed by the kind's name and speaks
  for every thing she calls that. It is a possible truth, as every
  reading has been since iteration 8: a warning speaks quietly before
  she has touched the thing, nothing read reassures her about harm, what
  a push does stands in for a guess when she has lived nothing like it
  ("I expect the red box to give and stay where I push it: I read it of
  boxes on thingpedia.example, not tried"), and what a thing is for she
  can only say.

* **Tried.** A warning that comes true, or a push that does what the
  page said, tries the name and counts for the site ("I know it now, not
  just read it"). Tried and wrong, with a name only read: she cannot
  tell a wrong page from a wrong name, the name is the weaker, so the
  name goes, its picture is studied once more, and no site is blamed. A
  second study that gives the same name makes it stand, and then it is
  the page that does not fit this thing: that counts once against the
  site and the page's word, and one exception does not undo either (a
  light table slides; tables stay, as a rule). A site wrong twice and
  more often than right is set aside; one that said "safe" of a thing
  that hurt her, at once, as ever.

* **A person may name a thing** ("that is a chair", "what is that?"):
  the thing her eyes are on, else the nearest in view. Their word stands
  over what she read when she trusts it, and she says so; someone whose
  word has not held is answered "I will see for myself what it is."

Measured in the text world (`baseline/sweeps-quest-16/README.txt`). The
75 sweep files are byte for byte Quest 14's: no old world has a reader.
Twenty lives of 6000 ticks (four sleeps) on the floor of the building,
through the camera, with the reader's dirt (one search in ten wrong, a
stray page in one of four): she keeps 46 pictures a life, sends 42 of
them over her sleeps (18 the first night; 4 wait at the end, pictured
since her last sleep), and ends with 37.8 names right and 4.2 wrong. The
wrong ones are the reader's wrong searches (4.3): with no dirt there is
none. A slow reader (30 ticks a picture) gets through 23, and 26 wait.
With the reader out of reach 50 pictures wait and she lives exactly as
she does with no reader at all.

What it does not do yet, said plainly. By her first sleep she has
touched and pushed nearly everything she pictured, so what she reads at
night is settled against what she already lived and is almost never
tried afresh (0.1 push guesses from reading a life), and a warning read
of a stove comes after she has touched that stove: her burns are the
same with and without the reader (1.0 a life). It will speak in time for
the next thing of a kind, and the building has no two hot things of one
kind. And a look-alike mostly behaves like the thing (a lamp and a coat
stand both tip), so a wrong name from a wrong search stays until a
person says otherwise. Your first figure, 80% agreement, is the setting
`set_name_share(0.8)`: in this pretend internet it gives no fewer wrong
names (a wrong search is unanimous) and leaves 3 right ones unnamed.

Try it: `TIFA_TEST=asleep_on_the_dock ./build/tifa_tests`, and a life
with its pictures, studies and names: `g++ -std=c++17 -O2 -Iinclude
-Isim ../tools/probes/studyprobe.cpp build/libtifa_sim.a build/libtifa.a
-o build/studyprobe && build/studyprobe 1 6000 --reader-wrong 0.1
--stray 0.25 --trace 1 --quiet`.

On your PC (13 November): the C# compiled at the first go, MSVC's tests
give the same counts (the ears hear every new phrase with the real Vosk
model), the art check has 12 new cases of her pictures, and
`Tifa-q25.apk` is built and installed. Its first run waits for you in
the headset: ten minutes show a picture kept at a first close look, her
first sleep's study and the names she comes back with.

Your first five minutes with it (13 November, evening) showed something
else: "its like she cant hear me unless I am yelling when im like 10 feet
away". Her ears were 90% and more sure of what you said and she never
asked back, so it was not the confidence floor. She did not know the
words were yours: she takes words as a person's when she sees them where
the voice came from, and gave herself three ticks to turn and look, a
little over half a second on the headset (ten of seventeen phrases were
taken for someone else). Saying a few things in one hold of the button
made a row of noises of your voice ("did you hear that? Should I go and
see?"), and while she asked, your "yes" was let go as her own voice. All
three are changed in `Tifa-q26.apk`: a body now says how many ticks she
needs to look for who spoke (`who_spoke_ticks`; the mind's own three
stand everywhere else, and the 75 sweep files are byte for byte), a noise
waits for quiet, and behind the talk button only the words she is saying
are her own voice. 334 tests, 6,756 checks.

## Tifa on the Quest 17: kinds of things, thin instances, and what is worth a second look (16 November)

Her design is the user's of 16 November (word for word in `MIDWAY-QUEST-17.md`): things in a hierarchy of three levels, what she knows held by the kind and shared by its instances, an instance keeping its place and what is odd about it, an exception moving a property from the kind down to each instance, and what moves by itself being no news. `Kind` (`include/tifa/memory.h`): a specific kind (the basic kind with its colour and size: "big blue boxes"), a basic kind (the name she has for it, read or told, else what her eyes call it and its shape), a top kind (a name she read for what the kind is a kind of, "furniture", from thingpedia's new "is" claim, `kind_family` in `src/web.cpp`; else a class of her own by what such things do: a place, moves by itself, hurts, stays where it is, gives to a push). `Memory::sort_kinds` makes the counts from her records whenever something changed (`kinds_stale`): instances touched without harm and instances that hurt, what a push did to each, how hard they were to move, how many move by themselves; so a new name, a merge and a memory from before need no migration. `Mind::known_by_kind`: a thing not handled whose kind (specific, or basic with a name) never hurt her, has three instances touched without harm (`kKindHeld`, the user's "three instances seems legit") and two pushed that did the same (`kKindPushed`), with nothing warm near it (`kWarmCounts`), no likeness to a thing that hurt her, no fear from its looks and no unchecked word: it is not unknown (`weigh_options`: no look-up, no "go and see what it is", the habit by the kind's count), no lead (`thing_to_look_at`), and no wonder when first seen ("is one more brown box: I have handled 3 of them and they all did the same"). In `recognize`, before a sighting becomes a new record: a thing of that kind and shape she knows at that spot (`kSameSpot` and half its size) is that thing whatever room she takes herself to be in; her dock within `kOneDock` of where she knows it; the only one of a kind that moves. `moves_by_itself` (a person seen to have moved, a thing that moved three times, a kind of which two and at least half move): found somewhere else or gone from its spot is no surprise and says nothing in her journal. `merge_copies` (in `sleep`, and once in `restore` for a file with no `"kinds"`): records of one look at one spot, not seen together at their last look, become one (`Memory::merge_into`: what was lived, the name, the picture, the memories; the copy's record is left empty with `same_as`, which always names the thing itself: a copy of a copy is a copy of the thing). `kind_push_guess`: what the instances of its kind did under a push, then the kind above, then the one above that (0.6, 0.45, 0.3). `say_kind`: what she knows of a thing by its kind, in words. `set_kinds(false)` (`tifa_run --no-kinds`, the soak's `NOKINDS=1`) is the Quest 16 mind exactly. Measured (`baseline/sweeps-quest-17/README.txt`): 70 of the 75 sweep files byte for byte; on the floor of the building, 20 lives of 6,000 ticks through the camera, her records 90.7 to 42.2 for 42.4 things and "is not where I expected it" 74.3 to 6.2 a life; in the whole building things seen 40% to 52% and floors stood on 3.9 to 4.6. Not done: her rooms of one hall still lie over one another; a thin record is not smaller on disk; "three instances" comes up seldom in a building with few things alike (0.1 a life; 1.9 with ten more crates). 9 new tests: 343 tests and 6,856 checks. Her memory of 16 November (249 records), taken up by this mind on the PC and on the headset (`Tifa-q27.apk`, 16 November): 99 records were copies (her one dock 17 records to 1, 24 things in all had copies); 150 records left, 25 of them people.

## Tifa on the Quest 18: the rooms of a big hall (16 and 17 November)

The rooms of a big hall (Tifa on the Quest 18, the user's "Yes, both" and "Add the doorway rule first" of 16 November; on the headset as `Tifa-q28.apk` since 17 November). With a 90 degree view a step past a doorway she seldom sees two of a hall's things at once, and a room that goes round corners is never asked by its walls, so the hall was made again and again (18.2 rooms for the floor's 7 or 8 in the text world; 46 rooms on the headset, about ten of them the lobby's hall). (a) `Mind::know_room_again`: a room `new_room` made stays open for its first `kRoomKnownTicks` (40) of her ticks: things that do not move by themselves (`room_anchor`: seen twice, not a person, not a copy), seen on her side of every doorway and listed in another room of the floor within 1 m, gathered over the 40 ticks; two of one room (`kRoomKnownBy`) and it is that room (`merge_room`). (b) `Mind::merge_rooms_by_things`, in `sleep` after `merge_copies` and in `restore`: rooms of a floor sharing two such things at the same spots, and half the smaller list's, unless their known walls put them side by side; the one she knows best is kept (`Memory::merge_rooms` moves the lists, the doorways and where they lead, a thing's last place, a memory's place, the name, the walls; `Mind::merge_room` her own state). (c) `Mind::room_beyond_doorway`: through a doorway the room she is in does not link anywhere, another room of hers with a doorway there, nearly all of whose things lie on the side she stepped to. And two mends for what the merged rooms showed (17 November): `Mind::like_at_spot`, a thing she sees at the spot where another record is expected that could be it by the sleep's rule for copies (its kind, not plainly another shape or size, its colour unless both were seen up close, within 0.6 m) means that record is not missing (a copy made by day in a copy of the room meets its thing on one list); and `absent_`, a thing found not where she expected it is not found so again until she has seen it. `set_known_rooms(false)` (`tifa_run --no-known-rooms`, the soak's `NOROOMS=1`) is the Quest 17 mind exactly. Measured (`baseline/sweeps-quest-18/README.txt`): 68 of the 75 sweep files byte for byte; on the floor of the building, 20 lives of 6,000 ticks through the camera, her rooms 18.2 to 8.4, the right copy 54% to 64% of her ticks, "is not where I expected it" 6.2 to 10.1 a life (she expects the whole of each room now: 11.1 things each coming in against 8.3), touches 44.0 to 41.9; in the building's table lives in which two real rooms were taken for one 40% to 75% (open). 5 new tests: 348 tests and 6,881 checks. Her memory of 16 November evening (46 rooms), taken up by this mind on the PC: 10 rooms were a room she knew, 36 left (eight copies of the lobby's hall one room).

Try it: `./build/tifa_sweep --scenario building --seeds 20 --threats 0.5` (the columns "missing" and "extra"), `./build/tifa_run --scenario boxes --case kick --fov 90 --noisy-eyes --ticks 1000` and the same with `--no-kinds`; the probe `tools/probes/kindprobe.cpp` in the handoff pack lives on the building's floor and counts her records against the world's things, with and without kinds.

## Not yet (next iterations, in rough order)

1. The order you agreed on 12 November for a world model, each sense
   built from the sensor the robot will really have
   (`docs/roadmap-and-open-questions.md`). Touch as a sense, with a
   push, is built (above). Next:
   names, kinds and a study in her sleep against the pretend internet,
   with a picture kept from the first close look; the real reader on
   the PC against photos of real things; what a sound is, then smell,
   then reading people. Beside it, still open: the rooms of a big hall
   (the q18 run: the lobby's hall known as seven rooms laid over one
   another), and what the headset run of `Tifa-q20.apk` shows
   (`bridge/unity/QUEST.md` section 20): how far an E85 S85 T85 P85
   believer explores, the controllers. From the run of `Tifa-q18.apk` (`bridge/unity/QUEST.md`
   section 19): her head, the people. Proposed for iteration 17: see `docs/roadmap-and-open-questions.md`
   (the camera's pose stamped on each frame, since the lag between the head
   and what the eyes report is the biggest lie the lying camera tells; the
   look back only when nobody near a danger is out of view; the kick case
   in the boxes room measured again with those two; a first sighting from
   afar confirmed up close before its colour is knowledge; the real
   microphone in a long session and the calibration table from your own
   recordings; the credit for a help landing on whatever she chose next;
   rooms with walls that are not straight along x or y, and windows).
   Still open: camera models for a person's state, age and sex (tags from
   the body until then), and a hand on the arm (not built: never force
   against a person stands as written).
2. Later: looking ahead; pages that say more than "safe" or "careful";
   waiting for someone who promised to plug her in; a longer study with the
   trust log; a voice print; the real body.

## Tifa on the Quest 19: understanding things (19 November 2026)

Her mind asks her advisor (the language model on the Pi, `advisor/`) for itself. Coming to a thing she does not understand she asks what it is, what it is for and what her body can do with it, in her own words (`Intent::ask`), waits for the answer, and takes it in as a card (`ReadItem::asked`): a possible truth from a source she keeps a record of, settled by her hand, the study in her sleep or a person. The rules are at `set_understanding` in `include/tifa/mind.h`; without an advisor in the observation, or with `set_understanding(false)`, she is the Quest 18 mind byte for byte. The text world has a stand-in advisor (`sim::Config::advisor` and its dirt). Over the wire: the card's form and instructions are `card_schema()` and `card_instructions()` in `src/web.cpp` (the bridge's console gives them as "card schema" and "card instructions"), and the model's answer comes back in an observation's `"advice"`. The table: `../tools/measure-q19-ask.sh` with `../tools/probes/askprobe.cpp`.

### What she says when a question ends, an advisor that sees, her eyes' matcher (19 November, q31)

When a question about a thing ends (its card taken, or given up) she says the name it now has in her memory and whether she understands it or still has to research it: she understands it when she has her advisor's card for it and two sources agree on its name (`Mind::sure_of_thing`, `settled_thing`). With an advisor that sees (`Observation::advisor_sees`) her question carries the picture her eyes kept of the thing. With a matcher in her eyes (`Observation::matcher`) a look at a picture of hers names the thing by its look when it is sure enough (`Mind::kLookSure`), and the same name from her advisor makes it stand. Both are off unless the body says so: without them she is the Quest 19 mind of the morning. `bridge/PROTOCOL.md` has the wire, `advisor/ADVISOR.md` the picture in a card request, `bridge/unity/QUEST.md` the app's settings.

### Wikipedia in her sleep, and her sources made stricter (21 November, q32)

Asleep, once her memory is tidied, a name she calls a thing by and has not looked up goes to Wikipedia (`Intent::wiki`), one name at a time; she waits for the article (`Mind::set_wiki_wait_ticks`) and lets a name with no answer be for the night. The body fetches the summary of the article on such things and the language model on the Pi reads it into her card's form (`tifa::wiki_instructions`, `wiki_title`, `wiki_from_answer`). It comes back as a page from a site of its own (`kWikiSite`): what such things are for, where they are found, what a push does, what they are a kind of, and a warning if they can hurt. It is filed and tried as a page is, with two differences: an article that does not warn assures her of nothing (only its warnings on touch are taken), and what of it fails under her hand tells against the name, never against Wikipedia (a name that does not stand goes; one that stands becomes doubtful). Each name once (`Memory::wiki_read`). `Mind::set_wiki(false)`, or a body without Wikipedia (`Observation::wiki`): she looks nothing up.

Two changes the user chose after her runs with q31 and q31b: her hand is a second source on a name only when what it found tells kinds apart (it rolled on, it tipped and came back, it hurt), never "it stayed" or "it gave", and never for her advisor's name of a thing once its word on that thing failed under her hand (`EntityRecord::hand_told`, `advisor_wrong`); and a name that stands with her advisor or her eyes among its sources is kept but doubtful when one study disagrees, and the next source settles it (`EntityRecord::doubted`, `doubt_rival`). `Mind::set_sources_strict(false)`: her sources as on 19 November. The text world has a stand-in for Wikipedia (`Config::wiki`, `wiki_found`, `wiki_right`, `wiki_ticks`) and an advisor that never warns (`Config::advisor_warns`), as the real model on the headset did.

Three changes on the evening of 21 November, after a look at her sleeps on the headset (each about 33 s): asleep she hands over up to five names a sleep (`Mind::kWikiPerSleep`), one a tick, without waiting between them, and the body reads them one after another, taking by day what comes after she woke (the user: "Up to 5 a sleep"); her sleep on the dock lasts about 8 minutes (the building's charge is 0.035 a tick, not 0.5: `sim/scenarios.cpp`, `building_battery`, and the scene's `TifaClient`; the user: "make her sleep take longer, like 8 mins to charge"), in which she goes over her memories as often as in a sleep of before (`Mind::kSleepPasses`, 20) and rests the remaining time while what her sleep sent out is answered; and the reading of an article judges touch by what such things are for (`tifa::wiki_instructions`: careful if they are for heating, cooking, boiling, brewing and the like, or have blades; a fridge, a freezer or a sink is safe). On the headset a question of hers asked while the Pi reads an article waits for the article, up to a minute (the user: "Article finishes first").

Two more that night (q34), after her first hour with q33 on the headset, in which her questions in her sleep and her articles went in turn on the Pi (it answers one request at a time), so 3 of the 5 articles of a sleep were read while she slept: asleep she asks her advisor nothing while names she handed over to Wikipedia are out, Wikipedia is in reach and none has gone unanswered that night (`Mind::reading_first`), so the articles are read first, back to back, and her questions in her sleep go once they are in (the user: "Articles first asleep"); by day nothing changes. `Mind::set_wiki_first(false)` (the bridge's `no_wiki_first`, the scene's Articles First Asleep): the mind of q33. On the headset a question of hers waits up to 90 s for an article being read (it was 60: the night's first article, not yet in the Pi's cache, takes 55 to 70 s), and she waits 210 s for an answer (it was 180).

## Tifa on the Quest 20: following until released, and finding who spoke (22 November 2026, q35)

**Following until released** (the user, 16 November: she keeps up until they say stop or stay, or she loses them for 30
s; only someone in trouble, danger or a low battery come first; 22 November: "Word stands", "Ends the follow", "Keep the
first"). A "follow me" from someone whose word stands with her and who never pushed her is held, not weighed with the
rest each tick (`Mind::follow_act`, called in `choose` before any thinking over): she keeps within 2 m of them
(`kFollowGap`; she stops at `kFollowNear`, 1.5 m), her eyes on them. Out of her sight she looks where they should be by
now and at anyone she glimpses, goes to where she last saw (or heard) them, looks round from there, then goes on the way
they were going or through the nearest doorway of her room; after 5 s (`kFollowCallTicks`, 25) she calls "..., where are
you?", and a voice from about where she expects them is theirs and tells her where they are. Their "stop", "stay" (to her
"wait"), "thank you" or "go away" lets her go, and so does losing them for 30 s (`kFollowLostTicks`, 150 ticks); their
"come here" keeps it. Someone in serious need, the rescue order or a danger to someone, a thing at the top of the vote
she should keep away from, and her battery come first: tired, she says "My battery is low. I have to go and charge." and
lets the follow go. While she follows, a second person's "follow me", "come here" or "wait" gets "I am following ...
now.", and anything unexpected waits for when she is free. Someone caught in an untruth or who pushed her hears "I do not
know you well enough to follow you yet." Her follow's acts are doing as she was asked: nothing is learned from them. A
follow saved in her memory is held again when she wakes. `Mind::set_follow_holds(false)` (the bridge's
`no_follow_hold`, the scene's Follow Until Released): the mind of q34.

**Finding who spoke** (22 November: "Go straight to look"; in the q27 run she found the user 4 times of 12 from across a
room). Her name, "come here", "follow me" or "help" from where she sees nobody is someone calling her (`Mind::is_call`; a
stop, a wait or a go away is not): once her head has turned to look (`who_spoke_ticks`), she goes to where it came from at
once, as a novelty decided by the call (phase 3, `decided_by` "called": nobody asked "did you hear that?", no watching
the others), and it puts off anything unexpected she was looking into. The words wait for her until she has seen that spot
up close or 30 s have gone by (`kCallKeepTicks`); whoever she sees within `kHearRange` of the spot takes them ("it was
... who called me"). `Mind::set_calls_answered(false)` (`no_calls_answered`, Answer Calls): the mind of q34.

Measured in the text world (`tools/probes/followprobe.cpp`; `baseline/sweeps-quest-20/`), 20 lives on the building's floor
through a 90 degree camera: a visitor 4 to 10 m off in her room, out of her view, calling her was found 19 times of 20
(q34: 13; the words given to someone else 1, q34 5; "found nobody there" 0, q34 2; her owner asked "did you hear that?"
in the 300 ticks after 1, q34 5); a visitor who walks six legs through the floor's
rooms without looking back had her within 3 m for 62% of the walk (q34: 9.7%), lost 5 times in 19 lives (2 after a hurt
person came first). With both switches off the probe gives the q34 mind's numbers byte for byte.

**q35b, a call gone to all the way** (22 November, the headset's first run of q35: all four calls let go as "nobody
there" 16 ticks after she set out, 5 to 14 m short of the spot; the user: "Fix now"). The walk to a call's spot was an
Explore, over in 15 ticks; now it is hers till she is within 1.5 m of the spot (`kCallReach`) with no wall she knows of
between, and she keeps on with it as one told to go and see does (someone in need, an emergency, a danger or her battery
come first). There, with eyes that see ahead only, she looks round (left, behind, right, and at anyone caught from the
corner of her eye) before the words are let go. A walk that gets her no nearer in 5 s (`kCallStuckTicks`), or that
something stops, is tried another way (the doorway of her room nearest the spot, or a step to one side), three tries in
all (`kCallTries`); then she says "Visitor, I cannot get to you from here." (a name only for someone she saw by the spot
a moment before) and lets the words go. A call again joins the call she is seeing to, from the newest spot; a call from
someone she sees takes the words still waiting (`Mind::call_act`, `call_walk`). In the text world (`followprobe far`,
40 lives, the visitor 8 to 18 m off in another room): the words theirs 31 times (q35 25, q34 15), "found nobody there"
0 (q35 9); at about the headset's pace (`--speed 0.4`) 31 (q35 5, q34 1), "found nobody there" 0 (q35 32). Given to a
floor person met near the spot first: 8 and 6 (q35 5 and 2): who takes a call's words is q35's rule.

## Tifa on the Quest 21: someone's need answered by what she knows things are for (23 November 2026, q36)

The first of the user's list of 23 November ("What she learns should change what she does ... when someone needs
something, she picks the thing that is for that and goes to it or leads them there"), with three answers: "Near: show it.
Far: lead", "Reading, own words, learning", "Say so, and look". Until now what she read a kind is for (a "use" note) was
only something to say.

**A need in words** (`need_said` in `words.h`): 24 needs she knows by heart, each with what it is for in her own words
(groups of word starts: "wash|clean hand"), said as a doing ("I need to sit down", "where can I wash my hands"), a thing
("I need a drink", "is there somewhere to work"), a state ("I am thirsty": a drink; "I am tired": a seat or a rest), or a
kind named outright ("is there a sink"). None of them is a phrase she knew before ("I need help" is a plea, as ever). The
ears' grammar has the main ways of saying them (619 phrases to 1,102).

**The thing** (`Mind::pick_for_need`, `kind_fit`): each "use" note of a kind that fits the need (`need_fit`, word starts)
counts by its source as a site's vote for a name does (set aside, nothing; right before, more) and by how often it held
and failed for someone; of the kinds within half of the best, the thing she calls so on her floor that is nearest, a
lesser fit counting as farther, and one of a kind she knows can hurt only when no other kind has a thing there.

**Near, she shows it; far, she leads** (`Mind::lead_act`, held as a follow is: doing as asked, not learned from). In sight
or in her room she goes to it and says "Here is a chair."; elsewhere "There is a chair in room 6. Come with me.", and she
leads: she looks back when she has gone about 4 m without seeing them, waits when they are farther behind (her eyes back
along her own way, or on anyone caught from the corner of her eye), says "Vic, this way." after 5 s, then goes back to
where she last saw them; not seen for 30 s, she lets it go. At the thing, once they are near: "Here is ..." (with
"Careful: it can hurt to touch." for a kind she knows can hurt), and she waits 12 s for their word.

**What she learns from it** (`Mind::settle_use`): their thanks holds the notes she went by and makes the thing's name
stand; their "no" lets a name only read go (she cannot tell a wrong page from a wrong name), or counts against the notes
(a note wrong on two things and more often than right is dropped), and she tries the next thing. A person's word about
their need goes on the note, never on the site's record. A kind she knows but no such thing where she knows: "Chairs are
for sitting on, but I do not know where there is one. Come with me, I will look for one." (the vote's ways to somewhere
new, a minute at most; a thing of the kind seen is the one). Nothing she knows is for it: "I do not know of anything for
that yet." Only on another floor: she says where (no leading on the stairs yet). Their "stop", "go away", "leave it",
"follow me" or "come here" end it; "wait" holds her a while. Someone in serious need, a danger, an emergency and her
battery come first; a second person's need gets "I am helping Jo now."

`Mind::set_needs_answered(false)` (`no_needs_answered`, Answer Needs on `TifaClient`) is the q35b mind. Measured with
`tools/probes/needprobe.cpp` (40 lives on the building's floor, her reading of what she saw given as a sleep's studies
would, with the reader's dirt; a visitor who follows in her footsteps and says thank you or no by what the thing really is
for): at the text world's pace 30 needs she had a thing for (11 shown, 19 led), the thing shown 23 times, thanked 23 (2
after a no); at 0.4 a tick 27, 23, 20. The rest: the words taken for a floor person, someone hurt coming first, a person
hidden behind a small box in the flat world. The sweeps against Quest 20's are in `baseline/sweeps-quest-21/`.

## Tifa on the Quest 22: her hand that holds, doors and light switches (24 November 2026, q37)

The second of the user's list of 23 November ("hands and things with state in the sim"), with four answers: "One
gripper, one thing", "Doors and light switches", "Yes, bring or switch", "Text world, then headset".

**Her hand** (`Act::Grasp`, `Act::Place`; `Limbs::can_hold`; `Felt::grasped`, `held`, `slipped`, `too_big`, `stuck`,
`lift`): one thing at a time, up to what her arm can lift (2 kg) and close on (0.3 m), never a person. A grasp can slip
(a round thing more, a heavy one more), a carried thing can slip as she walks, and she learns each of the kind: a kind
whose things would not come up, or slip more often than they hold, is not one to carry.

**Things with state**: doors (shut is wall to her body, her eyes and her depth; she opens one by its handle; people open
them as they come to them and a third shut them behind them) and light switches (each lights its own room; a dark room:
her eyes see less). She learns what a door or a switch does by working it and seeing what changed (`does`: "opens",
"light", "nothing"), and tries a switch she does not know, once, when she has nothing better to do.

**Her hand for a need** (`Mind::bring_act`, `Mind::light_act`): "I need a drink", and a cup is light enough: "I will
bring you a cup.", she takes it to them and sets it down beside them, "Here is a cup."; too heavy, too big or fixed, she
says so and shows or leads as in Quest 21. "It is dark": "I will put the light on.", the switch of the room they are in
(one she has seen work the light first), and "There, the light is on."; none known there, she looks by its doorways.
A shut door on her way she opens before she walks into it; with her hand full she sets the thing down first.

`Mind::set_hands(false)` (`no_hands`, Use Hands on `TifaClient`) is the q36 mind. Measured with
`tools/probes/handprobe.cpp` (20 lives on the building's floor with hands, doors and lights; a visitor who says a need
her hand or a switch can answer): thanked 12 of 19 (the q36 mind 10), "no" once (7), shut doors seen ahead and opened
before a bump 6, lights put on 3 of 4. The sweeps against Quest 21's are in `baseline/sweeps-quest-22/`.

**q37b** (24 November): needprobe's life 5 lost Vic's thanks. Going to show the coat stand, she turned back to it, her
eyes missed it that one frame (they miss a thing a frame now and then), and she said it was not where she saw it: within
arm's reach, where the eyes alone judge a thing gone, its spot had been out of her view the tick before, so one frame
missed counted as two. Now its spot must be in clear view without it two ticks running (`Mind::gone_from`), and the test
`the_first_look_at_a_things_spot_missed_that_frame_is_not_a_thing_gone_and_gone_for_good_a_second_look_says_so` holds it.

## Tifa on the Quest 23: her advisor's slow lane, and her waits for a person's answer (24 November 2026, q38)

The user, after his q37 run (12 minutes, six cards of 50 to 98 s from the Pi): "when she uses the advisor, she literally
blanks out for a good minute before she listens to other commands, we need to have a second thread that runs advisor
commands back and forth on a dedicated connection, and then the main thread runs the model with actions that can happen
as soon as they occur or initiated. so the advisor dont lock up the model on every new thing", and "she needs another
thread to process slower advisor interaction so she can still experience the world as she slowly gains deeper
information about mundane geometries". The run's log: her mind ticked 4.8 times a second all through (never more than
0.2 s off a steady clock) and her advisor's requests were on a thread and a connection of their own, as since q30. What
can hold her is the mind of Quest 19: one question at a time, and up to a minute of standing at a thing for the answer
(in the text world with an advisor as slow as the Pi, 2,254 of a life's 6,000 ticks). His two choices: "Slow lane, never
wait" and, for an answer that comes late, "Name the thing".

**The lane** (`Observation::advisor_lane`, the body's word: how many questions of hers its advisor holds, one being
answered and the rest waiting their turn; `Config::advisor_lane` in the text world; Slow Lane and Lane Holds on
`TifaClient`, 3). With it:

* She never waits: no standing at a thing for its answer, for her turn to ask or for its picture, and no way back to a
  mundane thing only to ask about it.
* Her questions queue: a thing she comes to is asked about at once while the lane has room, behind the ones out
  (`Mind::asks_out`); nothing out gives way to a newer question; only the oldest, the one her advisor is at, can run out
  of time (`ask_wait_ticks` from when its turn came).
* Mundane things are asked about from memory (`Mind::ask_from_memory`): with the lane empty and nothing before her eyes
  to ask about, the mundane thing she saw last, from what she remembers of it ("The thing I am asking about is not in
  front of me now: I remember it. To my eyes it was ... I saw it in the study."), one at a time.
* Her first touch of a thing her advisor has not answered about yet (asked, or waiting to be) is a light one: the wait
  of Quest 19 let a warning reach her first, and this is what keeps "never wait" from costing her burns.
* What she says when a question ends names the thing by the name she had for it: "I think the third white flat thing is
  a table. I still have to research it."

`Mind::set_slow_lane(false)` (`no_lane`) does not take the body's word: the q37 mind. A body that says nothing of a lane
is the q37 mind byte for byte (the test `a_body_that_says_nothing_of_a_lane_and_a_mind_told_not_to_take_one_are_the_q37_mind_tick_for_tick`,
and every set of `baseline/sweeps-quest-22/` made again).

Measured with `tools/probes/askprobe.cpp --lane N` (20 lives of 6,000 ticks on the building's floor; `baseline/sweeps-quest-23/lane/`):

| an answer in 40 ticks | q37 | q37, never waits | lane of 3 | lane of 1 |
|---|---|---|---|---|
| ticks she stood waiting | 757 | 0 | 0 | 0 |
| cards; understood at the end | 35.1; 34.5 | 32.2; 31.4 | 39.0; 37.8 | 34.9; 33.9 |
| went back to ask; asked from memory | 0.2; 0 | 6.2; 0 | 0; 3.9 | 0; 13.8 |
| burns, light burns | 0.05, 1.40 | 0.55, 1.00 | 0.00, 1.40 | 0.00, 1.35 |

| an answer in 250 ticks (the Pi's pace) | q37 | q37, never waits | lane of 3 | lane of 1 |
|---|---|---|---|---|
| ticks she stood waiting | 2,254 | 0 | 0 | 0 |
| cards; understood at the end | 20.1; 19.9 | 18.2; 17.9 | 22.9; 22.1 | 22.8; 22.6 |
| things touched, pushed | 21.1, 17.9 | 26.0, 22.1 | 24.9, 21.8 | 25.0, 22.1 |
| burns, light burns | 0.60, 0.60 | 0.85, 0.60 | 0.00, 1.35 | 0.00, 1.35 |

With the headset's combination at the Pi's pace (an advisor that sees and never warns, her eyes' matcher, a reader,
Wikipedia, nights; 20 lives of 12,000 ticks): she stood waiting 1,703 ticks and now none, cards 18.6 and now 22.2,
things touched 18.4 and now 22.4, burns 0.45 and now 0.05.

**Her waits for a person's answer** (`Observation::speaking`, `Mind::set_answer_ticks`, `set_doubt_ticks`; `TifaVoice.Busy`,
Answer Seconds and Ask Back Seconds on `TifaClient`, 8 and 8). In the q37 run his "yes it is safe" was lost three times
and credited to another thing once, and his "yes" to "Did you say wait?" came a tick late: her wait ran from the tick
she decided to speak (30 ticks for a question about a thing, 25 for a word asked back: about 6 and 5 s on the headset),
and her voice was still saying the sentence before. Now the body says when her voice is busy, every wait of hers that is
still open is held meanwhile, and the body says how long each lasts. A body that says nothing: as it was.

## Tifa on the Quest 24: a door filed by her eyes, and her reflection lane (24 November 2026, q39)

The user, after a talk on his HCI course (the Model Human Processor, System 1 and System 2): "are we missing anything
with tifa like maybe a third thread? For focused memory work, one for working memory, and one for reflection the focused
memory will be smaller and faster"; and to the reflection lane in the plan: "yes soon as yu think is good". She has the
three tiers already, in one mind loop with her advisor's slow lane beside it. What was missing is reflection while she is
awake: thinking beside what she does. His answers to its four questions: "Take up what she put off", "Leave it for
later", "Yes, one short line", "A few steps every tick". First the bug of his q38 run (59 minutes on her own, 17,114
ticks, 47 cards), then the measuring with no mind change, then the lane's first job behind a switch of its own.

**A door filed by her eyes** (the bug). In the q38 hour 207 journal lines were one thing filed out of her room by its
walls and in again by her eyes at every tick, nearly all of them doors: "the fifth white table is well inside room 26's
four walls: it is there, not here" 76 times in 84 s; "the brown flat thing is beyond room 62's wall: it is in room 22,
not here" a tick after she opened it. `Mind::recognize` files by the size she sees this tick, and since Quest 22 a
thing seen clearly open or shut, on or off, is the room's she sees it from; `Mind::file_by_walls` files at the start of
the next tick by the size on record and knew no such rule; and Quest 17's "I know it, by its kind and where it is"
put a thing known again in her room whatever the walls said. Each undid the other. Now there is one rule of the walls
(`Mind::walls_put_out`), a thing known again is filed where the walls put it by the record's measure, and the walls do
not file a door out of the room she sees it in (`door_state`: a door stands in its doorway, on the line of the walls
itself, and is of both rooms; hers is the one she sees it from). A switch the walls put in the next room is filed
there, once: read through a doorway, the walls are right about it. The text world meets the case where it has doors
(`tools/probes/handprobe.cpp 20`, life 3 of q38: the same filing line at every tick from t=900 to 924).

**Measured with no mind change** (`tools/repeats.py`, from her journal alone: a headset log or a probe's trace): how
long she repeats a choice that changes nothing.

| | awake ticks | goals | looks around for their own sake | runs of 3 or more such looks, their ticks | the longest run | one goal set out for again and again, its ticks |
|---|---|---|---|---|---|---|
| her q38 hour on the headset | 12,334 | 982 | 493 (50.2%) | 65; 5,547 (45.0%) | 32 looks, 430 ticks | 6; 238 (1.9%) |
| the headset's combination in the text world (20 lives of 12,000 ticks; a life) | 6,366 | 696.0 | 110.0 (15.8%) | 10.1; 351 (5.5%) | 14 looks, 156 ticks | 7.9; 333 (5.2%) |
| the building's floor at the Pi's pace (20 lives of 6,000 ticks; a life) | 5,379 | 597.1 | 134.9 (22.6%) | 16.4; 962 (17.9%) | 30 looks, 283 ticks | 5.8; 281 (5.2%) |
| the tower (8 lives of 6,000 ticks; a life) | 5,362 | 559.0 | 47.2 (8.4%) | 5.4; 304 (5.7%) | 25 looks, 208 ticks | 3.1; 145 (2.7%) |

On the headset she put 115 things off "for when I am free" in that hour and looked into 28; not one goal of hers was a
thing "from before". Three causes, all in the mind as it was: only the first thing on her list is ever offered, and a
thing on another floor is never offered (Quest 4: by the stairs only), so with such a thing first nothing of the list
is; the offer waits while her room still has a lead (a stretch of wall to see, a thing not looked at); and its pull is
about +0.02, less than a look around's. In the text world the patterns are three: looks around one after another, one
goal set out for again and again (a lamp 96 times in 403 ticks, something taking her attention each time), and two
goals by turns (go to the dock, tired, 137 times beside go to Jo, to help, 98 times).

**The reflection lane** (`Mind::set_reflection`, off unless said; `"reflect": true` on the wire, `--reflect` for the
bridge program; Reflection Lane on `TifaClient`, on). Its rules: a few small steps a tick (`kReflectSteps`, 16 records
or list entries at most), never holding her; what it finds is taken in at the start of a later tick, in the order
found, and checked against what is true then; it draws from no random stream; what she knows is not consolidated here
(that stays in her sleep); and nothing it finds outranks care, a hard rule, a stop or her battery. Its first job is
the progress check:

* **Only looking around.** Four looks around for their own sake one after another (`kIdleLooks`), with no new thing on
  record, no new room and no other goal between. Not while someone is in serious need or something is wrong: then a
  look around may find them, and the lane keeps out (`Mind::reflect_free`).
* **Take up what she put off.** A pass begins, a few entries a tick: her list for when she is free, the nearest she can
  set out for on the floor she is on (not only the first on the list), then the things she noted and never looked at
  up close (this room's first, as on a whim; one in another room goes on her list with the reason and is set out for
  the same way). The thing found has a pull of its own (`kTakePull`, 0.1: less than an order's) and no wait for her
  room's leads. The choice stays hers: a look around chosen over it (its offer was not made, or what speaks against
  going there weighs more than the pull) passes it over for `kPassTicks`, and the lane goes on from that look.
* **Another floor, or a rest.** Nothing left on this floor and something on another: a wish for that floor ("I go
  there when I can"). Nothing left at all: she rests, no look around for its own sake for 100 ticks, twice as long
  each time while nothing changes, 800 at most (`kRestTicks`, `kRestMost`). Any other goal ends a rest.
* **Leave it for later.** A thing she sets out for six times, each within 60 ticks of the last, without getting there
  (`kChainTimes`, `kChainGap`): on her list with the reason ("..., which I set out for 6 times and did not get to"),
  let be for 300 ticks, twice as long each time it comes to this again, and no walk to it meanwhile unless it is to
  help someone or she is told to. Never a person, her dock or the stairs, nor a walk she was told to make.
* **One short line.** In her journal always; aloud to whoever is within hearing at most once in `kReflectSayEvery`
  ticks (a minute on the headset), and not while someone needs her.

Her journal: "I am only looking around, and nothing here is new: time for what I put off, the nearest first: ...",
"... time for a look at ..., which I noted in room 3 and never looked at up close", "... and nothing I put off is left
on this floor: what is left is on the second floor. I go there when I can", "... and nothing I put off is left: I rest
a while", "I have set out for ... 6 times and not got there: this is not working. I leave it for later". Aloud:
"Nothing new here. I will go and see about something I put off.", "Nothing new here. I will have a look at ... .",
"Nothing new here. What I put off is on ... .", "Nothing new here, and nothing I put off is left. I will rest a
while.", "I keep trying to get to ... and cannot. I will leave it for now."

Measured with the lane off and on (`tools/run-sweeps-q24.sh`, `baseline/sweeps-quest-24/reflect/`; `askprobe --reflect`,
`jdump <seed> <ticks> --reflect`, `tools/repeats.py --row`):

| the lane off, and on | the headset's combination (20 lives of 12,000 ticks) | the floor at the Pi's pace (20 lives of 6,000) | the tower (8 lives of 6,000) |
|---|---|---|---|
| looks around for their own sake, a life | 110.0, 101.5 | 134.9, 122.8 | 47.2, 40.2 |
| of them with nobody in need (`looksprobe`) | not split, 68.1 | 82.2, 69.9 | 46.9, 37.9 |
| runs of 3 or more such looks with nobody in need: looks in them; the longest | | 53.9, 38.6; 21, 9 looks | 28.9, 22.8; 25, 8 looks |
| by her journal alone (`repeats.py`): runs of 3 or more, their ticks; the longest | 351 (5.5%), 311 (5.1%); 14, 19 looks | 962 (17.9%), 691 (13.0%); 30, 62 looks | 304 (5.7%), 265 (4.9%); 25, 8 looks |
| one goal again and again: ticks; the longest | 333, 276; 141, 79 choices | 281, 286; 137, 141 choices | 145, 64; 31, 38 choices |
| the lane: noticed; set out for what she put off; a look at a noted thing; rested; left for later; said aloud | 2.6; 1.4; 0.9; 0.8; 0.1; 0.5 | 6.6; 2.5; 1.1; 2.7; 0.2; 0.8 | 4.3; 3.3; 0; 0.1; 0; 0.8 |
| cards; understood at the end; things touched | 22.2, 21.6; 23.9, 22.9; 22.4, 22.6 | 22.9, 23.0; 22.1, 22.1; 24.9, 26.2 | |

In the text world she is seldom idle, so the lane changes little there: with nobody in need the looks in runs of three
or more fall from 53.9 to 38.6 a life on the floor and from 28.9 to 22.8 in the tower, and the longest such run from 21
looks to 9 and from 25 to 8. A look around while someone is in serious need is not idle (it may find them): 52.8 of the
floor's 135.0 looks a life are such, the lane keeps out of them, and a journal alone cannot tell them apart, which is
why the floor's longest run by `repeats.py` is 62 looks with the lane on (Ann is hurt and not found, and she goes from
room to room for 685 ticks). In the tower the first thing on her list is on another floor for most of a life: without
the lane no goal "from before" is chosen then, with it 26 are in 8 lives, each of them the lane's finding (`tests`: a tower life). Cards, things understood and things touched move
within what 20 lives scatter (an earlier build of the lane had cards 23.2 on the same lives where this one has 21.6).
The headset is where it should show: there half her goals were looks around, nobody was in need, and 87 things she had
put off were waiting.

Tests: 8,130 checks (q38: 8,098), 579 native, 252 advisor, the Windows macro check. With the lane off, all 119 of the files of `baseline/sweeps-quest-23/` made again: 113 byte for byte, the 6 of `hand/` different
(the door fix; the only sets with doors), and in them no number moves one way: in 100 lives of `handprobe` bumps at a shut
door 122 and now 127, shut doors opened 44 and 43, switches tried 200 and 203, lights put on 7 of 18 and 8 of 19,
shown a thing 63 and 66.

Left as it was, and open: with the lane off the first thing on her list still blocks the rest (the lane is the way
round it, when she is idle); go to help and go to charge by turns are care and her battery, not the lane's to stop; and
of the q38 run's points, white doors taken for tables by their look, "the dock is not where I expected it" (10 times),
stuck (3) and "cannot get any closer" (5), back through a doorway at once (32 of 192), "nothing worth doing right now"
(150 times) and one card of 134.6 s. The lane's second job in the design note (a review of her worst surprises) and
its three side proposals are not built.

## Tifa on the Quest 24, part 2: stairs that get her nowhere (24 November 2026, night, q40)

His q39 run (5,032 ticks) showed the lane and the door fix doing their jobs, and a new loop: from t=2792 to 4181 she
chose "go down the stairs: back to the ground floor (the floor below), to finish what I left there" 47 times, each walk
ended 30 ticks later by "I am getting nowhere toward the third grey figure: I leave it be a while", and the stairs
chosen again in the same tick, until she was tired. Two things in it, both fixed:

* **The loop.** A walk that gets her nowhere (Quest 7: 30 ticks on her way within 2 m) marked its spot as looked at,
  and the stairs' offer is scored with no visits at all, so it never read that. Now the stairs she was going to are let
  be a while, by where they are (every record of stairs within 2 m of the spot on that floor, `kSameStairs`, one she
  makes later too): 100 ticks the first time (`kLeaveBeTicks`), twice as long each time a walk to the stairs on that
  floor gets her nowhere again, 800 at most (`kStairsBeMost`); getting off the floor ends the count. Meanwhile she sees
  to the rest of the floor. Her journal: "I am getting nowhere toward ... again (2 times now from this floor): I leave
  the stairs be a longer while".
* **The name.** "The third grey figure" was her record of the stairs: the building's stairs post is an upright grey
  thing to her eyes, and a record was named by its shape's word before its kind. Now a record of the stairs is the
  stairs (`the grey stairs`; her two records of the one flight on the headset, `the first grey stairs` and `the second
  grey stairs`). In the text world the stairs' shape is "stairs", so their names are as they were.

What stopped her body on that floor is not in her files: no shut door or bump in the whole session, and the recorder
had stopped at t=2354. From about t=2129 she could not get to Zoe either (a person is not let be: chosen again at once,
21 times), and after the stairs she went to charge at 21% and never got to her dock: she wound down at 8% and
hibernated at 4%. Those two are not changed in q40 (the user's to choose).

`tools/probes/stairsprobe.cpp` (new): tower lives where the body gets her nowhere on any walk to the stairs. In six
lives of 6,000 ticks the q39b mind chose the stairs 504 times, 370 of them in the same tick as a getting-nowhere, up to
27 times in 600 ticks; q40 chose them 37 times, never in that tick, at most 5 times in 600 ticks.

Also in q40 (q39b): her reflection lane's second job takes up no noted thing she knows by its kind; the four lane
tests that failed on the PC restated to hold with either standard library's dice; the two MSVC warnings put right.

Tests: 8,137 checks (q39: 8,130), 579 native, 252 advisor, the Windows macro check; on the PC with MSVC 8,140, every
suite 0 failures, no build warnings. All 130 files of `baseline/sweeps-quest-24/` made again from the q40 mind:
byte for byte (no sweep life has a walk to the stairs that gets her nowhere, and the text world's stairs are shaped
"stairs", so their names are as they were).

## Tifa on the Quest 25: her weighted choice, her eyes' matcher in her own head, and a building that asks (25 November 2026, q41)

The user's list of 23 November, all four items in one go ("dont worry about incremental builds now"): what she learns
changing what she does; hands and things with state; the weighted, biased but random choice, behind a switch; her eyes'
matcher inside the headset. Items 1 and 2 were built already (Quest 21, q36; Quest 22, q37), so this quest looked at
why the headset had never shown them, and put that right in the building. Items 3 and 4 are new.

### Why items 1 and 2 never showed on the headset

Her journal after the q40 run holds every line since q37 (59,501 lines): no need heard, nothing picked up, one door
opened by her (at t=299 of one run), four presses of a switch. Her memory after that run: 84 records of doors, 65 of
them with a state, every one "open"; 27 switches, all "on". Her mind and the text world are sound (their tests and
sweeps stand). The building never asked anything of her:

* nobody in it says a need (its people only look troubled), and the wrist board had no such phrase;
* a door was shut again only by someone who had opened it themselves, so within minutes every door stood open, for
  good (the text world has the same rule, but its lives are short);
* a light once on is never put out.

Put right in the Unity scripts only (nothing of her mind):

* **People who ask** (`TifaAskers`, in `TifaStates.cs`; People Ask on `TifaBuilding`, on). Every 150 to 360 seconds
  someone standing in the room she is in, within 6 m, says a need to her ("I need to sit down", "I need a drink",
  "Where can I wash my hands", "Where can I throw this away", "I want to read"), waits for her, comes along when she
  says "Come with me" or "this way", and answers her "Here is ..." with "thank you" or "no" as the text world's
  visitor does (`tools/probes/handprobe.cpp`): the nearest thing within 3 m of her (what she shows) or within 1.5 m
  of them (what she brought), judged by what it really is. What really is for each need is taken from her mind's own
  kind table, not chosen: a seat is a bench, chair, cushion, exercise ball, reading chair, sofa or stool; a drink a
  bottle, cooler or cup; the sink; the bin; a book pile or a reading chair. One asker at a time, on dice of their own
  (the building's own dice draw nothing more). Their patience is 120 s and grows while she is at it (her "Come with
  me", "this way" and "I will bring", and their own "no"), three times that at most; 25 s with no word from her and
  they go back to their rounds. Her "I do not know of anything for that yet", "I could not find one", "I am helping
  ...", "The nearest ... is on ..." let them go.
* **Needs on the wrist board** (`TifaVrPanel`): the five above and "It is dark", so one can be picked without the
  microphone.
* **Doors shut again** (`TifaStates`): the third of the people who shut doors shut any open door they go through, not
  only one they opened. Whoever wears the headset and walks the building as a person opens a shut door by coming up to
  it (their body has no hand for a handle), and no door shuts on them.

Left as they are, for the user to choose: nobody puts a light out, and she does not put a light on for herself in a
dark room (that would be a change to her mind).

### Her weighted choice (item 3)

The user's idea of 17 November, built as the softmax proposed that day, behind a switch: `Mind::set_soft_choice(true)`
(`"soft_choice": true` on the wire, `--soft-choice`; Weighted Choice on `TifaClient`, on). Off, which is how a mind is
made unless said, she is the q40 mind tick for tick: what weighs most is taken, a coin on a toss-up.

On, when a decision is made her dice are thrown once over every option worth doing, each with the share
e^(score / T) of the total: she mostly takes what weighs most, sometimes the next, the weakest least of all. What her
dice take is her goal from then on, kept as any goal is. Her journal says it: `of 5 things worth doing my dice took
<this> (19 in 100), not what weighed most: <that> (52 in 100)`, and "chance" is named among the causes of the choice.

The guardrails of the proposal, as built:

* **Only at a decision.** Not every tick: only when what weighs most is not the goal she is on, and no goal is being
  kept (her commitment, as before). A goal her dice chose is not gone back on for what it was thrown against
  (measured: a lift for such a goal was built, changed nothing in four worlds, and was taken out).
* **The stakes.** No dice at all while someone is in serious need, in an emergency, with her battery low, while she
  looks into something unexpected or goes back to what an emergency broke into; nor with one of these worth doing on
  her list: an act of help or the way to one (an offer, going to someone who may need her, going back as she said she
  would), a person's word to her, something to back away from, her dock. Fear or worry felt now cool the throw by as
  much as she feels them.
* **A habit first.** A toss-up that a habit settles is the habit's still: her dice take the coin's place, not a
  habit's.
* **The temperature is hers.** `kSoftBase` 0.06 (the scale of her scores: the usual gap of 0.09 between two options
  gives the weaker about one throw in five), times her J/P letter (0.6 for a full J to 1.4 for a full P), times her
  mood (0.75 calm to 1.25 as curious as she gets), times what is not at stake. `set_soft_scale` (`"soft_warmth"`,
  `--soft-warmth`, Choice Warmth on `TifaClient`) turns the whole of it up or down; 0 takes what weighs most every
  time.
* **Only what is worth doing.** Options at 0.02 and up, never waiting; one option offered twice counts once. Nothing a
  hard rule keeps off her list can come out of the dice.
* **Dice of their own.** Her seed, her clock and the count of her throws: nothing is drawn from her older random
  stream, so with the switch off every older number stands, and with it on the same seed is the same life.

Measured (`tools/probes/choiceprobe.cpp`, new; `baseline/sweeps-quest-25/soft/`; 16 lives of 6,000 ticks a row, her
reflection lane on as on the headset): in the tower with her own type her dice are thrown 197.5 times a life, 46.6 of
them (about one in four) on another option than the one that weighed most, and 42.7 decisions with more than one
option worth doing get no dice for the stakes; on the building's floor 168.2, 35.1 and 138.6. With the middle of
every letter: 172.4 and 40.3 in the tower, 111.3 and 20.9 on the floor. What she gets done is within the spread
between lives either way (tower, her own type, off and on: new things 147.2 and 143.0, touches 45.4 and 42.3, rooms
known 29.4 and 26.8, hurts 1.62 and 1.62, offers of help 7.4 and 11.8, looks around 332.6 and 310.4, 53.0 and 36.9
of them for their own sake; floor: new things 45.5 and 47.5, touches 25.3 and 27.4, pushes 14.9 and 16.2, hurts 1.56
and 1.44). At half and at one and a half times the warmth the same holds. Without her reflection lane
(`soft/repeats.txt`, the tower, 8 lives) there is a cost and a gain: idle looking around goes from 5.7% of her waking
ticks to 8.8%, and the longest run of one goal chosen again and again from 31 choices in 647 ticks to 8 in 170.

### Her eyes' matcher in her own head (item 4)

Until now a picture her eyes kept went to `tifa-eyes` on the Raspberry Pi 5 (CLIP ViT-B/16 over her 67 names) and came
back as a look. The same matcher now runs where she is, so her first guess by look works anywhere, with the Pi out of
reach. Nothing of her mind changes: a look goes into an observation as it did, and her bar is the same
(`Mind::kLookSure`, 0.7).

* `advisor/look.cpp` and `look.h`: the Pi's `tifa_eyes.py`, step for step. The picture padded to a square with the
  colour of its border (numpy's median of its four edges), made 224 by 224 as Pillow's `resize(..., BICUBIC)` makes
  it, bit for bit (its fixed point arithmetic, kept in the test against Pillow 12.3.0's own answers), CLIP's mean and
  deviation, the picture half of the Pi's model (`vision_model.onnx`, 345 MB), and the vote among her names' vectors
  as the Pi worked them out (numpy's file, read here).
* The model is run by the onnxruntime library the app already ships for her voice (`libonnxruntime.so`, 1.27.1),
  opened by name when the matcher is asked for, through a small header of our own (`advisor/ort_min.h`: the places of
  the 27 calls used in onnxruntime's table, checked against its own header and end to end against a real library).
  Nothing of onnxruntime is needed to build.
* It lives in her advisor's library as `tifa_advisor_look_open`, `_match`, `_status`, `_error` and `_close`
  (`include/tifa/look_c_api.h`); `tifa_advisor_version()` is 1.1.
* In the app, `TifaMatcher.cs` (new; added to her by `TifaAdvisor` when its Look In Headset is ticked, as it is) copies
  the model out of the APK once (`StreamingAssets/tifa-look`, about 345 MB; `model.txt` there says what there is, and
  a file is copied again when its line changes), opens it on a thread of its own, and makes each look there.
  `TifaAdvisor.AskLook` asks her own head first and the Pi's matcher only while her own is not ready. If the model,
  her names or the library do not open, she is as she was: the Pi's matcher when it is in reach.

Measured in the cloud (`tests/look_tests.cpp`, `tools/look_reference.py`): on her 43 pictures of the picture test the
native matcher gives the same name as Python's onnxruntime with Pillow every time, how sure within 0.0005, the same
side of 0.7 on all 43 (18 over it); the Pi's own matcher, asked the same day, agrees on all 43 within 0.0005. A look
took 156 ms on two idle cores there. It has not run on the headset's processor before this build: that is what the
first run shows (`Tifa matcher: her eyes' matcher is in her own head (ready, ...)`, and each look's `ms`).

Tests: 8,165 checks (q40: 8,137), 590 native (579), 252 advisor, the new matcher's 93 (104 with the real model at
hand), the Windows macro check; on the PC with MSVC 8,168 and every suite, 0 failures, no build warnings. All 139
files of `baseline/sweeps-quest-24/` made again from the q41 mind: byte for byte (her dice are behind their switch
and draw from no stream of hers; nothing else of the quest touches her mind or the text world).
`baseline/sweeps-quest-25/` is that set with `soft/` added, and the baseline now. `Tifa-q41.apk`: 542,059,676 bytes
(q40's 196,767,752 and the model).

## Tifa on the Quest 26: one person, one record; who and where she cannot get to, let be (25 November 2026, q42b)

The user's three picks after his q40 run ("People she can't reach", "Spots she gets nowhere toward", "Her copies of
one thing"), and his q41 run, which put the third first: "every other thing she is thinking about is helping 9 people
then 6 people ... then Ann, then Ann, then Ann". Her memory held 19 records of the one Ann, six of them with an open
need; a serious need is "someone needs me", so a lead was set aside the tick after it began and her dice were never
thrown. Four rules, each a bug of one kind (a record made instead of known again, or what she says she does and what
she does next not agreeing), each behind a switch that is on, each with tests that fail on the q41 mind
(`tests/tests.cpp`, the last section: 13 tests, eleven that fail on the q41 mind and two that fail on q42 as it was
first built). A change to her mind only: no Unity script, nothing on the wire. **q42b is what this section
describes.** q42 as first built (an APK that was never installed) had the endings of the last two rules wrong; the
review pass found it in text-world lives, and each of the two sections below says what was wrong.

### One person, one record (`Mind::set_people_known_again`)

**Where a copy was made.** Her eyes sometimes see a person clearly and no face at all (on the headset the body's
word about a person, their face, age, sex and how they are, goes to the sighting within 0.75 m of someone on her
floor and in her focus: anyone else, someone on another floor seen through the stairwell say, is a person by their
shape alone). She cannot tell who it is and makes "a someone". A moment later the face shows; she looked for it in
the list of the room she stood in, did not find it there, and gave it to the likeliest record near the spot, the
someone, instead of the Ann she had known all along. **Why one sighting opened ten needs.** With several Anns on one
room's list a look at Ann took one of them; a person seen beyond the doorway is moved to the next room's list
(iteration 16), so the next tick's look took the next: one record a tick, each seen confused, each with a need.

Now (`Mind::recognize`):

* A face seen clearly is the record she knows that face by (`person_of_face`: of the people on record with it, the
  one she has seen most), wherever she last listed it, before anything nearer that only looks alike.
* Someone she could not tell a moment ago, on the eyes' track that is this face's now, or where the face now shows
  (within `kStandInStep`, seen within three ticks, and no other person she sees now nearer to where they were), was
  that person all along: the two records are made one (`fold_person`), once everything she sees this tick is
  matched. Her journal: `Ann: the someone I could not tell a moment ago over by (15, 5), now that I see their face:
  the same person, not a new one`. A face she did not know, on the track of a someone, is that someone's.
* A face that is another sighting's the same tick goes on no second record: the second is someone whose face she
  did not make out (`faces_twice`).
* Records that share a face are made one (`merge_people`) whenever a memory is taken up and in her sleep: the
  user's "Mend by itself". `Memory::merge_person` puts what she saw of the copy on the person's record (every
  sighting's qualities, the times seen and touched), takes where and how they were from the later sighting, adds up
  her dealings with them (trust, the states that ended fine, what is usual), and turns memories of the copy, their
  word about things and the names they gave into the person's; the copy leaves every room's list and stands for
  nothing (`same_as`). `fold_person` moves her own state with it: her promises and theirs, what she asked and told
  them, whom she has met, her habits of going to them (the stronger of two), her list for later, and one need a
  person and state (the one further along stands; a need held under the record seen earlier goes when its state is
  not the state the later sighting shows; none of it is the last action's doing, in either direction).

Taking up her memory after his q41 run (`tools/probes/wakeprobe.cpp`, in the cloud): `taking up my memory, I went
over the people I know: 35 records were copies of someone I already knew, by their face (Ann 18 times over, Jo 13
times over, Visitor 2 times over, Pat, Zoe): each is one person now; 6 needs I held for copies went with them`; no
"N people need help" after. The q41 mind on the same file: `6 people need help: Ann first (a coin flip), then Ann,
then Ann, then Ann, then Ann, then Ann` at its first tick.

### An end to a need nobody can be found for (`Mind::set_needs_end`)

A need she holds for someone troubled (not a request of theirs) ended only when she saw them all right again: for
good, when she never did, and in her memory from run to run. Now it also ends, worth nothing either way:

* when she has gone back to where she last saw them, with that spot in view, and they are not there (`Ann is not
  where I last saw them: I cannot find them, so I let what they needed go until I see them again (worth nothing
  either way)`);
* when she has not seen them for `kNeedUnseenTicks` (1,500) of the world's time and the need is as old by her own
  clock (`it has been a long while since I saw Ann (confused), and I have not found them: ...`).

Seen again and still troubled, it is a need again (a new one). A need she was turned down for, or put off with her
word given, is not this rule's.

### People she cannot get to: "Call out, then wait" (`Mind::set_call_out`)

In his q40 run, of 165 "I cannot get to X from here: I leave it be for a while" with X a person, 161 were followed in
the same tick by a goal to the same person: a person was never let be (`leave_be_until_` was set only for a thing).
Now, when her body does not get her to someone (the stuck rule) or she gets nowhere toward them (the getting-nowhere
rule, going round what she fears or not), she says so to them, called out when they are in her sight and within a
call (`kShoutRange`): `Ann, I cannot get to you from here.` (a `Say` with `loud`; her journal: `called out to Ann:
...`), and in her journal always (`I cannot get to Ann from here: I call out that I cannot get to them, and leave
them be a while`; out of her sight: `they are not in my sight to tell, and I leave them be a while`). Then she
leaves them be: 100 ticks, twice as long each time it comes to this again with them, `kPersonBeMost` (800) at most.
Meanwhile no option sends her to them (`weigh_options`' one gate, `add`, passes over every walk to them), their
need is not "someone needs me" (`Mind::presses`), and the rescue order leaves them out. It ends when she is by
them: as near as the walk that failed wanted to bring her (its stop distance with the arrival's margin: two metres
for a walk to offer, arm's length for a walk to help); the wait, not the count, ends at a word of theirs to her.
And when the stuck rule finds her as close as she can get to someone she came to for a need of theirs, but short
of where she can do the next thing for it (speaking distance to offer, arm's length to help), that is not being
there: she cannot get to them, and the same call and wait apply.

q42 as first built ended the wait as soon as she was within speaking distance of the person (2.5 m), and that is
where she often stands when something is in the way: in text-world lives she then called out every 22 ticks
(`nowhereprobe`'s column "the same person within 100 ticks of the last such walk"). And as close as she could get,
a step short of helping, the walk counted as done and was chosen again every tick, which the q41 mind did too.

### Spots she gets nowhere toward (`Mind::set_spots_let_be`)

In his q40 run "go and learn the next room, through the doorway" chose (14, 12) 44 times in 685 ticks: a walk to a
spot that got her nowhere marked the spot on the visit grid, which only a look around reads. Now the spot is let be
by where it is, as the stairs are since q40: no option sends her within `kSpotBeReach` (1.5 m) of it on that floor
for 100 ticks, twice as long each time a walk there gets her nowhere again, `kSpotBeMost` (800) at most (`I am
getting nowhere toward over by (14, 12) again (2 times now): I leave that spot be a longer while`); it ends when she
comes to stand there as a look around arrives (`kSpotBeArrive`, 0.6 m; q42 as first built took a metre, so a spot
she was stuck a step short of was let be for one tick), unless she stood there when she gave up (a back and forth
between two spots she reaches: standing there again is no news, and only time ends it). And a thing she leaves be
is not checked on meanwhile: the option "check on something
familiar" never asked whether she was leaving the thing be (by hand: `I cannot get to the small red ball from here:
I leave it be for a while`, and the ball chosen again 16 ticks later, again and again).

### Measured

`tools/probes/peopleprobe.cpp` (lives through eyes that lose the body's word about a person for stretches),
`tools/probes/nowhereprobe.cpp` (a body that does not take her to half of the people or into a patch of the
floor), each with three rows a set (the q41 mind, that mind with two of the rules alone, this mind; the q41 row is
the row of the same probe built on the q41 tree, to the last digit), `tools/probes/wakeprobe.cpp` (a memory file
taken up), and the sweeps of
`tools/run-sweeps-q26.sh` against `baseline/sweeps-quest-25/`: the numbers are in `tifa-quest-26-notes.md` and the
README of `baseline/sweeps-quest-26/`.

## Tifa on the Quest 27: her copies of the stairs, a face kept through gaps, strangers who fade, a no remembered, longer waits for things, a door kept to while she leads (26 November 2026, q43)

The user's picks after his q42b run (14 minutes on the headset: no "N people need help" line, her copies of Ann made
one, the first need on the headset carried through to a "thank you"). From Quest 26's open points: "Stairs copies made
one", "The mend's line on headset", "Strangers fade"; from what the run showed, all four: "Remember a no", "Longer waits
for things", "Open a door while leading", "Keep a face through gaps". Six rules in her mind, each behind a switch that
is on (all six off: the q42b mind), and one change to the bridge's log. Each has a test that fails on the q42b mind
(`tests/tests.cpp`, the last section, and `tests/native_tests.cpp`). No Unity script, nothing on the wire.

### A place does not move (`Mind::set_things_known_again`)

**Why her memory held 11 records of three flights of stairs.** On the headset her eyes lose the stairs' post as she
stands on the flight or by it, so a record of the stairs she expects to see is "gone from where it was" again and
again (her records after the q42b run: moves 14, 8, 48 ...), and her kind of the stairs with them (8 of its 15
records moving): a thing that moves by itself (`moves_by_itself`) is known again by its spot only when it is the only
one of its kind she knows (Quest 17). She came into the stair core as into a room she had not been in (rooms 86, 98,
128, 138 of her journal), whose list was empty, so a new record was made each time; and her sleep, which makes her
copies of a still thing one (`merge_copies`), passes over a thing that moves. Now a place (the stairs, her dock: the
class "a place" of her kinds, `is_place`) never moves by itself, whatever her eyes made of it, and an expected place
not seen is her eyes' doing (no news, no move); her copies of still things are made one whenever a memory is taken up
(`merge_copies("taking up my memory,")`), as in her sleep; and two records of a flight within a step of each other are
the one flight even when last seen a tick apart (the twins' test is for things side by side). Her memory after the
q42b run, taken up: `taking up my memory, I went over the things I know: 11 records were copies of a thing I already
knew, by its kind and where it is (the grey stairs #229 4 times over, the first grey stairs 2 times over, the second
grey stairs 2 times over, the small white light switch #514 2 times over, and others): each is one thing now`, and
seven records of the stairs, one a floor, basement to the fifth.

### A face kept through gaps (`Mind::set_faces_kept`)

The body's word about a person (their face) reaches only the sighting in her focus on the headset, so whoever her eyes
leave is a person by their shape alone for a moment; the eyes' track says who they were when it holds (iteration 15),
and on the headset it may be a new track. In his q42b run Pat lost it twice in three ticks as she came through a
doorway (t=3508, 3510), and each time was a stranger for a tick. Now (`Mind::recognize`) someone she cannot tell,
where a person she knows by face stood a moment ago (within `kStandInStep`, seen within three ticks, not seen by
another sighting this tick, nobody else she sees now nearer to where they were), is that person, before a stranger on
the room's list who only looks alike (`faces_kept`).

### Strangers who fade (`Mind::set_strangers_fade`)

A stranger (a person whose face she never saw) she has not seen for `kStrangerFade` (3,000) ticks of the world's time
and never dealt with (never met up close; no need of theirs; no promise, question, warning, claim, call or word to say
between them; nothing she did with them in her memory but walk toward them; not where she is going, whom she leads,
follows or leaves be) is let go whenever a memory is taken up and in her sleep (`fade_strangers`,
`Memory::let_go_person`): the record leaves every list, what pointed to it points to nobody, and it stands for nothing
any more. Her journal: `in my sleep I let go of 1 stranger I never saw the face of, not seen for a long while and never
dealt with: I keep no record of them now`. Her memory after the q42b run: 5 of her 21.

### A no remembered (`Mind::set_nos_kept`)

In his q42b run Pat said "no" to the cool big silver box she calls a sink, for washing hands; asked the same 856 ticks
later, she showed Pat the same box. A thing someone said no to for a need is now kept, by the person and what the need
is for (`nos_`, saved in her memory as `nos` when there are any), and not shown to them again for that need:
`Jo said no to the black stool for that before: I do not take them to it again` (`nos_heeded`).

### Longer waits for things (`Mind::set_things_wait_longer`)

A thing she cannot get to, or gets nowhere toward, was let be `kLeaveBeTicks` every time: three things she cannot
reach were set out for 22 times in his q42b run. Now as people, spots and the stairs: `kLeaveBeTicks` the first time
(as before, in the same words), twice as long each time it comes to this again, `kThingBeMost` (800) at most, `again
(2 times now): I leave it be a longer while`; the count ends when she sees the thing from up close (`leave_thing_be`,
`things_let_be`).

### A door kept to while she leads (`Mind::set_doors_kept`)

Leading Pat to a sink she saw the door ahead shut ("I go and open it"), her eyes went to Pat, and with the door out of
her sight she let it go; her body, its paths round a shut door and none round this one, found no way on and said so
27 ticks in a row (`bumped into something`, with no doorway named). Now (`states_override`) a door she set out to open
is kept to while out of her sight (the 20 ticks a door ahead is given, or till she sees it open): she goes to where it
is and looks at it (`is out of my sight, and shut as far as I know: I keep on to it`); and when her body finds no way
on and a door she knows to be shut lies on her way (within 6 m, no further than where she is going, within 60 degrees
of it), she goes and opens it (`my body finds no way on, and the white mat on my way is shut: I go and open it`).

**q43b** (the review pass, after q43 was built): a door she kept to out of her sight and never saw again in its 20
ticks was let go with no wait, and with her body still finding no way on she set out for it again in the same tick,
every 21 ticks. Now it is left as a door in her sight is (300 ticks, `I cannot get to <the door> to open it: I leave
it for now`). The test after the six: `a_door_she_keeps_to_out_of_her_sight_and_cannot_get_to_is_left_a_while_as_one_in_her_sight_is`.

### The mend's line in her log (`bridge/bridge_core.cpp`)

What she writes as she takes her memory up (`woke from a saved memory`, and the mends of people, things, strangers and
rooms) goes to the bridge's log, as her worldview's lines do (`Mind::journal_restored`): on the headset those lines
are in the log and her journal file now. Before, the journal was counted as sent after them.

### Measured

`tests/tests.cpp` (the last section: six tests, each failing on the q42b mind) and `tests/native_tests.cpp` (the
mend's line in the log); `tools/probes/thingsprobe.cpp` (`--lose P`: the stairs lost as the headset's eyes lose
them; `--reach`: a body that gets her nowhere on any walk to half of the things), `tools/probes/peopleprobe.cpp`
(`--new-tracks`, `--q42b`), each with a q42b row checked against the same probe built on the q42b tree to the last
digit; and the sweeps of `tools/run-sweeps-q27.sh` against `baseline/sweeps-quest-26/`: the numbers are in
`tifa-quest-27-notes.md` and the README of `baseline/sweeps-quest-27/`.

## Tifa on the Quest 28: two people at one spot, a voice by where it came from, a no to the right ask, a steady lead, still things still, a read name doubted (27 November 2026, q44)

The user's picks after his q43b run (an hour on the headset) and the sweeps of Quest 27, all eight of the open points:
"Two people at one spot" (found by the sweeps), "No asks while she sleeps", "Asks heard as the asker's", "A no to the
right ask" (from his run), "Lead without back and forth", "Copies of other still things", "Need lines first on wrist",
"Doubt a read name". Six rules in her mind, each behind a switch that is on (all six off: the q43b mind), and three
Unity scripts. Each rule has a test that fails on the q43b mind (`tests/tests.cpp`, the last section: built against
the q43b tree with `Q43B_MIND`, 12 failing checks, in those six tests and nowhere else).

### Two people at one spot (`Mind::set_needs_wait`)

In life 18 of the sweeps of Quest 27 Jo and Sam, both hurt, stood 14 cm apart: one sighting to her eyes, Sam's by his
face and Jo's when it had none. When it was Sam's, Quest 26's end to a need ("I cannot find them, so I let what they
needed go until I see them again") let Jo go at the spot where she last saw Jo, and a tick later Jo was seen again:
let go and back every 2 ticks, 793 ticks. Now at the spot where she last saw someone who may need help, if she saw
them a tick ago they are there (nothing is let go), and if someone else she sees stands within `kStandInStep` of the
spot: "X is not where I last saw them, but someone else stands there: they may be beside or behind them, so what they
needed stands" (and she does not go back until she sees them). On the ask probe's lives at the Pi's pace (20 lives,
the lane on, each tree's own build): needs let go 169 on q43b, 28 on q44; seen troubled again within 3 ticks of being
let go 89 and 2; the longest such chain 793 ticks and 452.

### A voice by where it came from (`Mind::set_voices_by_spot`)

In his run, following him, she heard Jo's "where can I wash my hands" from out of her sight and took it for his: a word
went to the nearest person she saw within `kHearRange` (4 m) of where it came from. Now, as it is heard, a person she
sees is its speaker only when they stand within `kVoiceStep` (1.5 m, `core.h`) of where it came from; the ones she sees
further off are kept on the word as not its speaker (`PendingWord::not_them`), so that at a call's spot, when she has
gone to look, whoever she sees within `kHearRange` may still be the caller, and they are not. By memory too ("heard
... from over by (x, y), where I last saw X, whom I cannot see from here: I take it to be X"): only someone she last
saw within `kVoiceStep` of where it came from, and not one she saw away from it as it came; else she goes and looks
who it was. (The path by memory was found by the need probe, `--behind`: the words said from behind her, Rex in front
of her 3 to 4 m from where they came from.)

### A no to the right ask (`Mind::set_answers_latest`)

She asked Jo whether a ball was safe to touch, Jo said nothing, and she showed Jo a box for what Jo needed; Jo's "no"
was taken as a warning about the ball. Now in `lead_answer` a question still open to that person gives way when she
has shown them a thing since she asked: the no is for what she showed.

### A steady lead (`Mind::set_leads_steady`)

Leading Zoe in his q43 run: "Zoe has fallen behind: I wait for them" and "Zoe has caught up: on we go" every 2 ticks,
20 times: she waited beyond `kLeadWait` (4 m) and went on as soon as they were within it. Now she goes on again only
within `kLeadOnAgain` (2.5 m); the Unity walkers follow to 1.6 m.

### Still things still (`Mind::set_still_things`, `Memory::moves_seen_only`)

A thing her eyes missed where it stood counted as moving (`EntityRecord::moves`), as when she saw it move; at 3 moves,
or with half its kind moving, it "moves by itself", and such a thing is known again by its spot only when it is the
only one of its kind, and her copies of it are never made one. Now a miss is counted apart (`EntityRecord::missed`): a
thing (not a person) moves by itself, and counts as a mover of its kind, by what she saw move (`moves - missed`).
Saved as `missed` and `"still_things": true` on the memory; a memory without that mark is mended as it is taken up
("taking up my memory, I go by what I saw move: N things I had counted as moving, when my eyes only lost them where
they stand, are still things to me now"), before her copies are made one.

### A read name doubted (`Mind::set_read_names_doubted`)

A name she read, or her advisor gave, that stands only by her own trial (she used it on the thing) stood through a no:
a no let a name go only when it did not stand. Now a no for such a thing puts its name in doubt ("I keep calling it a
stool, but I am not sure of it now; the next to say settles it").

### The Unity scripts

`TifaClient.AsleepOnDock` (docked with her battery under 99, as her mind sleeps there) and `TifaAskers`: nobody asks
her anything while she is asleep on her dock. `TifaVrPanel`: the six need lines come first on the say page of the
wrist.

### Measured

The probes (`tools/probes/`): `needprobe.cpp --q28` (with `--q43b`, `--vic S`, `--mute`, `--read-wrong R`, `--tried`,
`--behind`: a fifth line, what four of the rules promise), `thingsprobe.cpp --lose-all P` and `--q43b`; with the
q43b-built probes (`Q43B_MIND`) every `--q43b` row to the last digit. The sweeps against `baseline/sweeps-quest-27/`:
`baseline/sweeps-quest-28/README.md` says what moves, by which rule.

## Tifa on the Quest 29: she keeps herself alive, understands people, learns from her own mistakes (15 December 2026, q45)

After his q44 run the user asked what it takes to get her autonomous generally, and set three items: she keeps herself
alive, she understands people, she learns from her own mistakes. Never "plug me in" (his "no"): she gets herself
home, and asking for help means asking for a way, in words. Six rules in her mind, each behind a switch that is on
(all six off: the q44 mind, every file of the sweeps of Quest 28 byte for byte), the understanding server's C API and
four Unity scripts.

* **A way home** (`set_way_home`): her body told her its way home before and now has none (10 ticks), or a walk home
  got her no closer by 1 m in 60 ticks: "I cannot get to my dock from here (...): I will find my own way back". Her
  tired point comes 15% earlier; the stairs toward her dock's floor are offered with a pull; above her old tired
  point a look around is a look for a way back, at or below it a rest where she is. Wound down with no way home she
  stops where she is and keeps what charge she has, but when what got her nowhere was a walk she chose (its way round
  things) and not her body's word, the wind-down's own straight walk gets one try, watched as a walk home is (30
  ticks): "a last try: straight for my dock, not the way that got me nowhere".
* **The progress watcher** (`set_progress_watch`): every walk to a thing, person or spot (not following, leading, the
  stairs or her dock, which have their own) no closer by 1 m for 90 ticks: why, as best she can tell; left be 100,
  200, 400, 800 ticks; the second time "I cannot find a way to X. Could you show me a way?" to someone in earshot.
* **The battery budget** (`set_battery_budget`): stairs away from her dock's floor only with the charge for the way
  back from there, a while there, and 10% over her tired point.
* **Attention** (`set_attention`): her name alone opens an exchange with that person; until they say what they want,
  are quiet 50 ticks, go out of sight and away, or something breaks in, nothing of her own starts.
* **Understanding** (`set_understood`): `Heard` has `said`, `need`, `thing`, `negated`; a need a small model made out
  of the sentence is taken as that need before her phrase table's guess. `advisor/understand.{h,cpp}` (the card),
  `advisor/understand-setup.sh` (the Pi: Qwen2.5 1.5B as `tifa-understand` on port 8083), the C API
  (`tifa_advisor_understand_options`, `_context`, `tifa_advisor_parse_meaning`; the bridge's `tifa_phrases_json` and
  `tifa_need_words_json`), and on the headset `TifaUnderstand.cs` with TifaClient holding a heard word up to 3 s for
  its sentence's meaning (only once the server has answered; "stop" never waits).
* **Her trouble memory** (`set_learn_from_trouble`): each failure weighs on what it was about (the thing or spot, its
  kind, its room; a floor for climbs and cut-offs; a need and the kind she took for it), lowers like choices and her
  patience on like walks, fades (half in 20,000 ticks) and wears down with a success; a room's weight is on going into
  it, not on walks within the room she is in (the soak's drop world: ten turns of backing away from the stove and
  going to her dock, 3 again with it). The reflection lane's second job: every 1,500 ticks her worst trouble not yet
  thought over, and what she could have tried instead. Saved as `troubles`.

Tests: eight new behaviour tests (a way home, no way home at all, the budget, the watcher and her learning, with her
trouble memory off no sooner, attention, a need made out, troubles saved, a room's weight), the advisor's
understanding test and the native test of the two lists. The sweeps: `baseline/sweeps-quest-29/` (its README).
