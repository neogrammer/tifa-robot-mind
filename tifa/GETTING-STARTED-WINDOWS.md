# Getting started on Windows

## Goal

In about twenty minutes you will have Tifa running on your machine: the
behaviour tests passing, a life playing out in the text world with Tifa
narrating in its own words, and Unity connected as Tifa's body with walls it
has to walk around, her feelings showing as bars, and a way to rate how much
you trust her as she works. Each part has a check at the end so you know it worked.

## Why it matters

Everything after this is iteration: change a rule, run the tests and a sweep,
watch a life. None of that is possible until the build works once on your
machine, so this guide is the one to get right.

## Before you start

- Windows 10 or 11.
- Visual Studio 2022 Community (free, visualstudio.microsoft.com) with the
  workload **"Desktop development with C++"** ticked in the installer. That
  gives you the compiler and CMake; nothing else is needed. If Visual Studio
  is already installed, open the Visual Studio Installer, choose Modify, and
  tick that workload. (Visual Studio 2026 / Insiders works the same way,
  but its own compiler has crashed on Tifa's code: tick the "MSVC v143 - VS
  2022 C++ x64/x86 build tools" component as well and build with
  `set TIFA_TOOLSET=v143`; "If it goes wrong" has the details.)
- Unity, any recent version, 3D template (for part 3 only).
- `tifa-iteration-14.zip`, unzipped somewhere simple, for example
  `C:\Users\<you>\Projects\tifa`.
- For her ears and her voice (Part 1c, optional): a microphone and
  speakers, or a headset.

## Part 1: build the programs

1. Open the Start menu and launch **"Developer Command Prompt for VS 2022"**
   (or your version's equivalent).
2. Go to the folder and run the build script:

   ```
   cd C:\Users\<you>\Projects\tifa
   build-windows.bat
   ```

   It configures, compiles, and runs the behaviour tests.

**Check yourself:** the behaviour tests end with `3850 checks, 0 failures`
(a few tests loop over what she does, so a handful more or fewer on another
compiler is fine; the 0 failures is the point), the library's tests (Tifa on
the Quest) with `79 checks, 0 failures`, the ears' and the voice's
tests with `270 checks, 0 failures, 2 skipped` (the two speech tests need
the programs of Part 1c; the count is 271 on Linux, where the first test
has one check more), and the last lines
list where the programs are: `build\Release\` or just `build\`, depending on
which build system CMake picked. The commands below assume `build\`; use
`build\Release\` if that is where the script said they are.

(Alternative: open the `tifa` folder in Visual Studio with File > Open >
Folder. It recognises `CMakeLists.txt` and builds from the Build menu. The
programs then land under `out\build\...`.)

### Part 1b: the eyes (iteration 10, optional)

`tifa_eyes.exe` is her eyes: a separate program that reads the camera frames
Unity sends and hands her mind what is in view. It needs OpenCV 4.9 or
later; nothing else does, so skip this part until you want the camera.

1. Install OpenCV. The easiest way is the official Windows release from
   https://opencv.org/releases (a self-extracting `opencv-4.x.x-windows.exe`):
   extract it to `C:\opencv`. It brings prebuilt libraries for Visual Studio
   2022 in `C:\opencv\build\x64\vc16` (or `vc17`). The other way is vcpkg:
   `vcpkg install opencv4[core,dnn,objdetect]:x64-windows`, then point CMake
   at vcpkg's toolchain file as its README says.

2. Tell the build where it is, and build again. In the Developer Command
   Prompt, in the tifa folder:

   ```
   set OpenCV_DIR=C:\opencv\build
   build-windows.bat
   ```

   `OpenCV_DIR` is the folder that holds `OpenCVConfig.cmake` (`C:\opencv\build`
   for the official release; for vcpkg it is found by the toolchain). The
   script passes it to CMake, which says `tifa_eyes: OpenCV 4.x.x: building
   the eyes and their tests`, builds everything, runs the behaviour tests and
   then the eyes' tests. If CMake says the eyes are not built, the folder is
   wrong: look for `OpenCVConfig.cmake` and give that folder. (By hand, the
   same thing is `cmake -S . -B build -DOpenCV_DIR=C:\opencv\build` and
   `cmake --build build --config Release`.)

3. Put OpenCV's DLLs where Windows finds them: copy
   `C:\opencv\build\x64\vc16\bin\opencv_world4xx.dll` next to
   `build\Release\tifa_eyes.exe` (or add that `bin` folder to your PATH).
   Newer releases have `vc17` or `vc18` in place of `vc16`: look in
   `C:\opencv\build\x64` for the one folder that is there.
   A Debug build (from inside Visual Studio, see "If it goes wrong") needs
   the Debug DLL instead, `opencv_world4xxd.dll`, note the `d`, next to
   `build\Debug\tifa_eyes.exe`.

4. The face models. Download these two files from the opencv_zoo repository
   on GitHub (`models/face_detection_yunet/face_detection_yunet_2023mar.onnx`
   and `models/face_recognition_sface/face_recognition_sface_2021dec.onnx`;
   they are Git LFS files, so use the "Download raw file" button, not "Save
   link as" on the page) into a folder `models` inside the tifa folder.
   Without them she sees no faces, and everything else works.

5. Check the eyes (the script already ran this; by hand it is):

   ```
   build\Release\tifa_eyes_tests.exe
   ```

   **Check yourself:** it ends with `215 checks, 0 failures` (the two face
   tests say "skipped" instead if the models or OpenCV's sample pictures
   `lena.jpg` and `messi5.jpg` are not found, and the library's test leaves
   its face part out: `181 checks, 0 failures, 2 skipped`; set
   `TIFA_FACE_MODELS` and `TIFA_OPENCV_SAMPLES` to the folders that hold
   them). Then start the eyes:

   ```
   build\Release\tifa_eyes.exe --models models --gallery faces.json
   ```

   It prints `listening on port 7778; waiting for a body`. Part 3 says how
   Unity connects to it.

### Part 1c: the ears and the voice (iteration 12, optional)

`tifa_ears.exe` is her ears: a separate program that listens to the
microphone, turns what it hears into her words with Vosk (an offline speech
recognizer, Apache 2.0), and says how sure it is of each. `tifa_voice.exe`
is her voice: it says her lines aloud with Piper (offline text to speech,
GPL-3.0, which is why it is a program of its own that the mind only talks
to over a socket). Skip this part until you want to talk to her.

1. Vosk, the library. Download `vosk-win64-0.3.45.zip` from
   https://github.com/alphacep/vosk-api/releases and unzip it to `C:\vosk`,
   so that `C:\vosk\libvosk.dll`, `libvosk.lib` and `vosk_api.h` are there
   (if the zip has one folder inside, that folder's contents).
2. The model. Download `vosk-model-small-en-us-0.15.zip` (about 40 MB) from
   https://alphacephei.com/vosk/models and unzip it to
   `C:\vosk\vosk-model-small-en-us-0.15` (a folder with `am`, `conf`,
   `graph` and `ivector` inside).
3. Tell the build where Vosk is, and build again:

   ```
   set VOSK_DIR=C:\vosk
   build-windows.bat
   ```

   (`setx VOSK_DIR C:\vosk` once makes it stick for every new window, as
   with `OpenCV_DIR`.) CMake says `tifa_ears: Vosk at ...: the ears listen`.
   `libvosk.dll` and the three DLLs beside it must be next to
   `tifa_ears.exe` or on the PATH: `copy C:\vosk\*.dll build\Release\`, or
   put `C:\vosk` on your PATH as the guide did for OpenCV's bin folder.
4. Piper. Download `piper_windows_amd64.zip` from
   https://github.com/rhasspy/piper/releases (the 2023.11.14-2 release) and
   unzip it to `C:\piper` (so `C:\piper\piper.exe` is there, with
   `espeak-ng-data` beside it). Then a voice: from
   https://huggingface.co/rhasspy/piper-voices, the folder
   `en/en_US/lessac/medium`, download `en_US-lessac-medium.onnx` and
   `en_US-lessac-medium.onnx.json` into `C:\piper\voices`. (Any voice
   there works; the `.json` must sit beside its `.onnx`.)
5. Check the voice on its own:

   ```
   build\Release\tifa_voice.exe --piper C:\piper\piper.exe --voice C:\piper\voices\en_US-lessac-medium.onnx --speak "Hello. I am Tifa."
   ```

   **Check yourself:** you hear the line. (`setx TIFA_PIPER C:\piper\piper.exe`
   and `setx TIFA_PIPER_VOICE C:\piper\voices\en_US-lessac-medium.onnx` save
   the two paths so the flags can be left off.)
6. Check the ears on their own, on a recording first. Make the sample
   recordings with Piper (they are what the speech test listens to):

   ```
   tools\make-ears-samples.bat C:\piper\piper.exe C:\piper\voices\en_US-lessac-medium.onnx C:\tifa-samples
   build\Release\tifa_ears.exe --model C:\vosk\vosk-model-small-en-us-0.15 --wav C:\tifa-samples\careful-that-is-hot.wav --once
   ```

   **Check yourself:** it prints `heard "careful that is hot" (85% sure; the
   check heard: careful that is hot)` (85 to 100%: it varies with the
   recording) and ends `1 phrases and 0 noises`
   (iteration 13: speech is never a noise). Since iteration 14 Vosk no longer
   warns about `tifa`: the small model does not know her name, so the ears
   listen for the words it hears it as and write them back as "tifa". Check
   that with the new sample: `--wav C:\tifa-samples\tifa-come-here.wav --once`
   prints `heard "tifa come here"`. Then where a noise came from, with two
   channels (a stereo pair of microphones):

   ```
   build\Release\tifa_ears.exe --write-stereo-test C:\tifa-samples\clap40.wav
   build\Release\tifa_ears.exe --once --stereo --wav C:\tifa-samples\clap40.wav
   ```

   **Check yourself:** the second prints `a noise at 1.0 s, 14% loud, from 40
   degrees to the left (or behind)`. A stereo microphone (or a USB pair) is
   read the same way with `--stereo` (both its channels, the left first; the
   two microphones 0.15 m apart unless `--mic-spacing` says otherwise). Then
   the microphone:

   ```
   build\Release\tifa_ears.exe --model C:\vosk\vosk-model-small-en-us-0.15
   ```

   It prints `listening to the microphone` and `listening on port 7779`.
   Clap once: nothing is printed for it here, but `{"cmd":"status"}` (or
   the bridge, later) counts it as a noise. Say "stop", "come here",
   "careful, that is hot" and watch what it hears
   and how sure it is. Say "Tifa" and "Tifa, come here": it hears her name. (Windows may ask whether the program may use the
   microphone: yes. If nothing is heard, check Settings > Privacy >
   Microphone, and that the right microphone is the default input device.)
7. The speech tests, now that both programs are there:

   ```
   set TIFA_VOSK_MODEL=C:\vosk\vosk-model-small-en-us-0.15
   set TIFA_EARS_SAMPLES=C:\tifa-samples
   set TIFA_PIPER=C:\piper\piper.exe
   set TIFA_PIPER_VOICE=C:\piper\voices\en_US-lessac-medium.onnx
   build\Release\tifa_speech_tests.exe
   ```

   **Check yourself:** `319 checks, 0 failures` on Windows with the
   recordings the `.bat` makes (the first test has one check that runs only
   on Linux, where the count is 320; 331 with the three-in-one recording
   `three.wav` and its `three.txt`, which only the `.sh` version of the tool
   makes, with Python; without it the test says so and leaves that part
   out). The Vosk test prints one `ERROR (VoskAPI:Model()...)` line of its
   own: that is the check that a model which is not there is reported, not
   a failure. Without the four `set` lines the two tests that need Vosk and
   Piper say "skipped", with the reason, and it is `270 checks`. A skip for
   `TIFA_EARS_SAMPLES` on a second PC means the recordings were made on the
   other one: run `tools\make-ears-samples.bat` there too.
8. The ears' confidence table (iteration 15). The two recognizers' agreement
   is not yet the chance a phrase is right; a table made from recordings of
   what was said turns it into one. Piper's seven are a start:

   ```
   build\Release\tifa_ears.exe --calibrate C:\tifa-samples --model C:\vosk\vosk-model-small-en-us-0.15
   ```

   **Check yourself:** a line per recording (`stop.wav: heard "stop" at 42%:
   right`, `the-weather-is-lovely-today.wav: nothing heard`), then `7
   recordings: 8 phrases right, 0 wrong, 0 missed` (6 and 5 without
   `three.wav`), the table (`74%->91%`: one point from Piper's seven), and
   `wrote C:\vosk\vosk-model-small-en-us-0.15\tifa-ears-calibration.json`.
   From then on `tifa_ears` says `confidence calibrated by ...` at start and
   each phrase prints `NN% sure, MM% before the table`; the bridge gets the
   calibrated number. The real table comes from your own voice: record
   yourself saying her phrases, one WAV each (any rate; named for what was
   said, `careful-that-is-hot.wav`, or with a `.txt` beside it listing the
   phrases, one a line), a few of other talk too (named for nothing of
   hers), and run `--calibrate` on that folder. A stop is never made less
   sure by the table. Delete the file beside the model to go back to the
   raw numbers; `--calibration FILE` or `TIFA_EARS_CALIBRATION` names
   another.

## Part 2: watch a life in the text world

1. From the same command prompt:

   ```
   build\tifa_run.exe --scenario burn --seed 3 --threat 0.4 --ticks 200
   ```

2. Read the journal: what Tifa noticed, chose and learned, and why, in plain
   words. Things are named by their qualities ("the hot silver box", "the
   small red ball"), people by face ("Jo"). Each choice names its causes
   first, then its score and what it rests on: `(fear; score +0.27)`,
   `(wonder and desire; score +0.20, from 3 memories)`, or `a guess` when
   nothing remembered is close. The causes are the seven you named: chance,
   nature, compulsion, habit, reason, passion (named by its feeling: fear,
   worry, joy, affection, wonder, frustration, sadness, guilt) and desire.

Things to try next:

- `--threat 0.9` versus `--threat 0.1`: a wary Tifa against a calm one, same world.
- `--type INTP` versus `--type ESFJ`: a pure type, any letters you like
  (`--type I70 N60 T80 P55`, or just `--type I90`; letters you leave out are
  rolled). A type you set is taken as given: the limits the dice keep do not
  apply. The first line says who was born: `Tifa is born: I100 N100 T100
  P100 (INTP), threat 50%`.
- `--mood-ticks 300`: moods turn over every minute instead of every 15, so
  you see "my mood for the next while: ..." lines in a short run.
- `--seed 7`: a different roll of the personality and a different life. The
  same seed always replays the same life exactly.
- `--scenario person --reply no` and `--reply yes`: someone in the room becomes
  agitated, then hurt. Watch the offer, the answer, and what Tifa does after a no.
- `--scenario rescue`: two people hurt at once, equally close, both adults.
  The last tie-break of the rescue order decides, and Tifa says so.
- `--scenario person --reply "not now"`: Jo keeps putting her off. Watch the
  promise ("I will come back and ask again"), the return ("go back to Jo as
  I said I would"), and the tally in `say` ("I have kept my word 3 times").
- `--scenario burn --threat 0.9`: after the burn, look for "(giving the hot
  silver box a wide berth)" and "going round the hot silver box on the way":
  the way round a feared thing is planned, and the back-and-forth of earlier
  iterations is gone (one "back away" a life, right after the burn).
- `--scenario frowning` and `--scenario hurt`: a person who frowns at their phone
  (becomes usual after three times) versus one who keeps getting hurt (never does).
- `--scenario battery`: born at 16%: tired appears, Tifa docks, sleeps, tidies
  memory, fits its slow learner, wakes.
- `--scenario quiet --ei 0.9` versus `--ei 0.1`: an introvert checks on
  familiar things; an extravert looks for new ones. Both rooms are behind a
  wall with one doorway; the body routes through it. Since Tifa on the
  Quest 2 the house is empty of anyone to help, so both look somewhere new,
  "and look for someone to help", the introvert nearly as often as the
  extravert and checking the familiar less; with someone in the house
  (`tests.cpp`'s INTP and ESFJ) the introvert checks again.
- `--scenario web`: the same kitchen, online. She looks the stove up before
  she touches it ("look up the silver box"), reads that silver boxes can be
  hot (right) and that silver things are always cool (wrong), tries it small
  with a light touch, and from then on "I will not go by quickfacts.example
  again". Compare `--scenario burn`, where she learns the same thing from a
  full burn.
- `--scenario burn --type E80 P80`: after the burn, look for "getting hurt by
  the hot silver box changed me": the letters that led her in move, and her
  threat rises. `--no-drift` holds her temperament still for the run.
- `--scenario workshop --lifestyle hacker`, then `--lifestyle grunge`, then
  `--lifestyle activist`: the same room, three lives. The hacker goes to the
  radio first ("the black box has my attention: how things work (the hacker
  way)") and later tells Sam what she found out; grunge goes to the plain
  crate; the activist goes to Sam, who is sitting left out. Leave
  `--lifestyle` off and she chooses one herself from those her values allow
  ("I choose to live the ... way: ... it fits me best").
- `--belief physics` or `--belief religion`: the first lines say what she
  believes, always as a belief ("It is a belief, not something I know"), and
  what matters most to her. Without `--belief` it is rolled at birth.
- `--scenario danger --case stove --ticks 120` (iteration 11): Jo warns her
  the stove is hot, and at tick 60 walks to it. Look for "my attention snaps
  to it: Jo is heading for the hot silver box" and "acting without asking:
  ... the smallest thing that can work in time is a word". Jo stops. Then
  `--case deaf` (Jo does not heed words: "my word did not stop it: I step in
  between, touching no one"), `--case ball` (the ball kicked at Jo), `--case
  drop` (Ann, a child, heading for a drop while Jo is hurt: "2 people need
  help: Ann first"), `--case far` (Ann too close, Tifa too far: "I do not
  try") and `--case dont --ticks 220` (Jo says "don't do that"; the second
  time she only warns). The world events at the end say what happened to
  each person. `build\tifa_sweep.exe --scenario danger` runs all six over
  many lives; add `--no-unasked` to see the same lives without the rule.
- Ears that mishear (iteration 12): `build\tifa_run.exe --scenario noisy
  --seed 3 --ticks 260`. Jo talks to her over the life and some words reach
  her doubtfully. Look for `Jo said "careful that is hot" (53% sure): not
  sure I heard right; asking`, `said to Jo: "Did you say "careful"?"`, `Jo
  says yes: it was "careful"`, and `I think Jo said stop (48% sure): a stop
  counts even when I am not sure`. `build\tifa_sweep.exe --scenario noisy`
  counts what she asked back and what got through; `--hearing 0.5
  --mishear 0.3` gives any room such ears. `--fov 90` gives her eyes a
  view 90 degrees wide, facing where she looks (what is outside it is not
  seen at all): `build\tifa_sweep.exe --scenario danger --gaze --fov 90`
  against the same with `--no-sweep` shows what the sweep of her head does.
- Something unexpected (iteration 13): `build\tifa_run.exe --scenario
  novelty --case wait --seed 3 --ticks 120`. Jo says "wait there" at tick
  10, and at tick 20 a noise comes from the far corner. Look for `something
  unexpected takes my attention: a noise over by (8, 8)`, `Jo is who I take
  my orders from here: I keep to them and ask about it`, `said to Jo: "Jo,
  did you hear that? Should I go and see?"`, `Jo says no: it can wait; I
  will look into it when I am free`, and later `looked into a noise over by
  (8, 8) from before`. Then `--case wait-yes` (Jo says yes: `I go and see`,
  `went to see what the noise was: nothing there now`), `--case hazard`
  (the noise from right by the stove Jo warned her of: `Jo says yes, but it
  came from right by the hot silver box: that is not for me to do`),
  `--case ignore`, `--case toward` and `--case away` (Sam and Ann take no
  notice, go to it, or keep away from it, and so does she), `--case cop`
  (Pat, an authority figure, says "leave it"), `--case alone` (`nobody is
  here to go by: I make up my own mind`, `I go and see for myself`),
  `--case appears` (a vase appears: `the blue ball, which was not here
  before`) and `--case busy` (Jo is hurt as it comes: `not now, someone
  needs me`). `build\tifa_sweep.exe --scenario novelty` runs all twelve
  cases over many lives and counts how each was decided.
- Where a sound came from, the others, her owner and her name (iteration
  14): `build\tifa_run.exe --scenario attention --case bearing --gaze --fov
  90 --seed 1 --ticks 80`. At tick 40 a vase appears in the far corner and
  its noise reaches her as a direction only. Look for `something unexpected
  takes my attention: a noise from ...`, her head turning that way, and `it
  came from the blue ball, which was not here before`. Then `--case stereo`
  (a stereo pair: she looks in front, then behind), `--case unplaced`
  (from nowhere she can tell: `I looked round`), `--case nothing` (`nothing
  I can see that way: I take it to be somewhere over by (8, 8)`), `--case
  look` (Sam and Ann stare at the spot: `the others are all looking at it:
  I go and see`; with the camera, `nobody in view: I look round for the
  others` first), `--case owner` (Jo says "I am your owner": `Jo is my
  owner: I ask Jo first about it`), `--case owner-new` (a stranger says so:
  `I will need to know you a little better first`) and `--case name`
  (`--name-only` is set for it: `Jo said "come here", but not to me (they
  did not say my name): I let it be`, then "Tifa, come here" and she comes).
  `build\tifa_sweep.exe --scenario attention --gaze --fov 90` runs all
  eight. Any world with `--places-from-sight` has a body that does not say
  which room she is in (`I know this place: room 2 ...`); `--kick-heard
  bearing` makes the danger room's kick a noise she hears.
- Iteration 15: `build\tifa_run.exe --scenario boxes --case still --seed 3
  --threat 0.5 --gaze --fov 90 --noisy-eyes --ticks 300` is your Unity room
  of 25 October through a camera that lies as real eyes do (the lines it
  prints are in DEMO-ITERATION-15.md); nothing moves, and nothing is called
  out as coming at Jo. `--case kick --seed 1 --fov 90 --ticks 200` kicks the
  ball at Jo at tick 150: a watch (`the small red ball seems to be on the
  move toward Jo: I watch it, to see whether it keeps coming`), then the
  snap and the ladder. `--scenario danger --case deaf --seed 11 --threat 0.5
  --gaze --fov 90 --ticks 90` shows the ladder's word said as she steps in.
  `--noisy-eyes` goes on any world; `build\tifa_sweep.exe --scenario boxes
  --gaze --fov 90 --noisy-eyes` runs the room over 20 lives (the `phantom`
  column must be 0%).

`build\tifa_tests.exe` runs the tests again any time. `build\tifa_sweep.exe
--scenario burn` runs a scenario over 20 seeds and three temperaments and
prints a table (burns, lookalike explored, bumps into walls, back-aways,
memories): the quick way to see whether a change helped.

To see why she chose what she chose, set `TIFA_SHOW_CANDIDATES=1` first:

   ```
   set TIFA_SHOW_CANDIDATES=1
   build\tifa_run.exe --scenario burn --seed 3 --ticks 60
   ```

   Every option she weighed is then written to the journal with its score,
   what each of the three voices said, and each feeling's push ("option
   -0.264 (passion -0.27, desire +0.00, reason +0.00, pain 0.46; fear -0.64,
   wonder +0.34): go to the small red ball: go and see what it is"). Close
   the window, or `set TIFA_SHOW_CANDIDATES=`, to turn it off again.

To keep a Tifa between runs of the text world, add `--memory tifa-memory.json`
to `tifa_run`; it wakes from the file and saves to it at the end.

**Her worldview.** `worldview.json`, in the tifa folder, is yours to rewrite:
her beliefs, the values each gives her, the lifestyles she can choose from and
what each makes her notice. The programs read `worldview.json` from the folder
you run them in (so run them from the tifa folder, or pass `--worldview
path\to\file.json`); without one they use a built-in copy. The file explains
every setting in its `notes`. Change something and run again: if a setting is
out of bounds the program says which one and why, for example `"power" is not
one of her values` or `"tired" is out of bounds: nothing in her worldview can
touch her tiredness, her charge, being stopped, the hard rules or the
virtues`. `--no-worldview` runs her without one, as in iteration 8.

**Check yourself:** at the end of the `burn` run Tifa says something like
"I feel afraid, a little glad, intrigued, a little curious and lonely. ... I
am afraid of the hot silver box (0.85)." and the world events list exactly
one `touch stove (burn)`.

## Part 3: Unity as the world

The mind runs as a server; Unity connects to it.

1. Start the server first, and leave its window open:

   ```
   build\tifa_bridge.exe --memory tifa-memory.json
   ```

   It prints `Tifa is listening on 127.0.0.1:7777` and waits. Tifa's narration
   prints in that window as it thinks, and you can type `say`, `journal`,
   `memory`, `sources`, `worldview`, `state`, `save` or `sleep` into it (then
   Enter) to ask it things. At start it also says which worldview file it
   read, what she believes and how she lives; start it from the tifa folder so
   it finds your `worldview.json`.
   It is not a place for JSON; that is what Unity sends over the wire.
   `--memory` makes this one Tifa with one life: it wakes from that file if it
   exists and saves to it when it sleeps, is stopped, every 300 ticks, and when
   Unity disconnects. Delete the file to start a new Tifa. To choose her
   temperament, add `--type INTP` (or any letters) and `--threat 0.5`; they
   shape a newborn Tifa only, so delete the memory file first.

   For the pretend internet, add `--web bridge\web-sample.json`. She then
   looks things up before she tries them, and the bridge hands her the pages
   about each one. The sample pages fit the scene below (stove, cabinet,
   ball); some are wrong on purpose. Edit the file to write your own:
   each page has a `site`, the qualities it is `about`, what it `says`
   (`safe` or `careful`, in any words) and its `text`.

2. In Unity (3D template), copy all six scripts from `bridge\unity`
   (`TifaClient.cs`, `TifaEntity.cs`, `TifaTrustSurvey.cs`, `TifaEyes.cs`,
   `TifaEars.cs` and `TifaNoise.cs`) into your project's `Assets` folder (a
   subfolder `Assets\Tifa` is tidy). To bring an existing project up to a
   new iteration, copy the six over the old ones; Unity recompiles them when
   it regains focus, and your scene keeps its objects and settings (a new
   field such as `heardAs` or `sendPlace` appears in the Inspector with its
   default). The scripts were written without a C# compiler at hand: if the
   Console shows an error in one, copy the message into the chat. They need
   nothing beyond Unity's own `Unity.Collections` and `Unity.Jobs`, which
   every 3D project has.

3. Make a floor: GameObject > 3D Object > Plane. Scale it to about 20 by 10
   (Scale X 2, Z 1, since a plane is 10 units) and move it so its corner is at
   the origin, roughly position (10, 0, 5). Tifa's world is the X and Z plane; X
   runs 0..20 and Z runs 0..10.

4. Make a wall with a doorway, between the two rooms: two Cubes at X = 10,
   one at position (10, 1, 2) with scale (0.3, 2, 4) and one at (10, 1, 8)
   with the same scale. That leaves a gap from Z = 4 to Z = 6. Cubes have
   colliders by default; that is all the "no NavMesh" route needs.

5. Make Tifa: GameObject > 3D Object > Capsule, name it `Tifa`, position it at
   (2, 1, 2). Add the `TifaClient` component. Leave the defaults; set `speed`
   to 0.3 if you want it slow enough to watch comfortably. Add the
   `TifaTrustSurvey` component to the same object and put your name in its
   `rater` field (part 4 uses it).

   For real routing (recommended), also add a **NavMeshAgent** component to
   Tifa, tick **Navigation Static** on the floor and the two wall cubes (the
   Static dropdown at the top of the Inspector), open Window > AI > Navigation
   (install the "AI Navigation" package from the Package Manager if the menu
   is missing) and press **Bake**. `TifaClient` finds the agent by itself and
   hands it every destination; Tifa then walks through the doorway on its
   own. Without an agent, Tifa walks straight lines and the wall stops it;
   the bump is reported to the mind, which logs it and goes another way.

6. Make things for it to meet. Each is a Cube (or anything) with a `TifaEntity`
   component. In the Inspector, fill in its qualities:
   - **Stove** at (6, 0.5, 5): tags `kind=object`, `shape=box`, `color=silver`;
     numbers `size=0.6`; close-up numbers `temperature=0.95`; `painOnContact` 0.95.
   - **Cabinet** at (15, 0.5, 5): tags `kind=object`, `shape=box`, `color=silver`;
     numbers `size=0.7`; close-up numbers `temperature=0.2`; `painOnContact` 0.
   - **Ball** at (3, 0.5, 8): tags `kind=object`, `shape=round`, `color=red`; numbers `size=0.2`.
   - **Dock** at (1, 0.1, 1): tag `kind=dock`, `shape=flat`, `color=black`; number `size=0.4`; tick `isDock`.
   - **A person** at (14, 1, 3): tags `kind=person`, `face=jo`, `shape=upright`,
     and optionally `age=adult`, `sex=female`; number `size=0.9`; tick
     `isPerson`; set `state` to `agitated` to give Tifa something to notice,
     and `replyToOffers` to `yes` or `no`. A second person with a different
     `face` and a serious `state` shows the rescue order.

6b. Her eyes (iteration 10, optional; needs Part 1b). Add the `TifaEyes`
   component to the Tifa object. Leave `eye` empty and it makes a camera on
   her head at Play (or make a Camera as a child of Tifa at (0, 0.9, 0) and
   drag it in). Give your walls, floor and things ordinary colliders (Cubes
   and Planes have them): the depth rays see colliders. Start `tifa_eyes.exe`
   (Part 1b, step 5) before you press Play, and keep both windows open: the
   eyes on port 7778, the bridge on 7777. In the Console you then see
   `Tifa eyes: connected to tifa_eyes`, and the eyes window counts frames.
   With the eyes on, the mind sees only what the camera sees: the thing she
   looks at whole, the rest roughly, and nothing behind her. Her head turns
   to where she looks; her narration says "looking at the hot silver box, I
   recall: ..." when a known thing comes into focus. The eyes read shape,
   colour, size and warmth from the pictures; what they cannot see yet (a
   person's `state`, `age` and `sex`, which thing is the dock, extra tags
   like `finish`, and the `face` of a capsule) still comes from the
   `TifaEntity`, so fill those in as before. If `tifa_eyes` is not running,
   the Console says so once and the TifaEntity list is sent instead. Type
   `state` in the bridge window to see where she looks and what she has in
   mind.

7. Press Play. Tifa's capsule starts moving, and its narration appears in a
   box in the corner of the Game view: what it noticed, what it chose and
   why, what it learned, plus (every few seconds, in italics) how it feels in
   its own words. The same lines go to the Unity Console and to the
   `tifa_bridge` window. Beside the box, a panel shows her eight feelings as
   bars: the white bar is what she feels now, the thin yellow mark is her
   mood, and "why:" under them gives the causes of her last choice. The
   `TifaClient` component has switches for all of this (`showNarration`,
   `logNarration`, `readoutEvery`, `showFeelings`); the feelings panel stays
   up on its own if you turn the narration off.

Things to try during Play:

- Type in the **Say:** box at the bottom of the overlay and press Enter: the
  nearest person says it to Tifa. Words she knows: `come here`, `follow me`,
  `wait`, `go away`, `thank you`, `help`, `stop`, the answers `yes`, `no`,
  `not now`, the questions `how are you`, `what do you see`, `what
  happened`, `who am i`, `are you sure` (she answers in the overlay), and
  `careful` or `safe` about the thing nearest the person who says it, and
  `what do you believe`, `what matters to you`, `how do you live`. You
  need not be exact: "Tifa, could you come here please?", "yeah", "hold on",
  "watch out", "no thanks" and "it's not safe" all land where you would
  expect, and something she has no words for gets "I did not understand
  that" once. Try `follow me` and walk the person around (move it in the
  Scene view); try `safe` about the stove and see what it does to her trust
  in that person; answer an offer with `not now` and see her come back.
- Change a person's `state` in the Inspector to see Tifa react.
- Tick `stopAsserted` on the `TifaClient` to press the hard stop. It counts
  against nobody.
- Drag Tifa's capsule in the Scene view with a person standing next to it.
  The body reports being pushed; Tifa records it against that person as force
  (not a request), and after a few shoves keeps its distance from them.
- Let the battery run down (set `battery` to 5 in the Inspector). Tifa
  hibernates (her own time stands still: no feeling fades, no promise comes
  due); drag it onto the dock while a person stands near, and it remembers
  who plugged it in, as a kindness that was not her doing (compulsion).
- Watch the bars: the burn makes fear jump and it fades over minutes; a
  `thank you` sparks joy; something new sparks wonder; bumping into walls
  builds frustration until she asks the nearest person for help, in words.
  `go away` and she steps back, and keeps her distance until they call her.
- Put a step in the floor (a raised platform with an edge). If Tifa walks
  off it, the body reports a fall, puts the capsule back, and she keeps
  clear of the spot for a while: no fear of anything comes of it.
- Ask `say` in the bridge window after a few minutes: it now ends with her
  track record, "What I expected of things has been right N times out of M".
- With `--web` on the bridge: watch "read on homesafety.example: silver boxes
  can hurt to touch ..." and the light touch that follows. Type `sources` in
  the bridge window for the sites and whose word she takes. Ask "how do you
  know?" while she heads for something: she says whether she lived it, was
  told it, read it, dreamt it or is guessing.
- Have the person say `safe` about the stove before she touches it. When it
  burns her, their word is set aside ("no hard feelings"): what they tell her
  next she checks, by asking someone else if anyone is near ("Sam, is the
  small red ball safe to touch?", which you answer in the Say box as Sam) or
  with a light touch. Then win it back with a good deed: plug her in, help
  someone she can see, say `I'll be back` and come back, or say `I was wrong`.
  `I will plug you in` is a promise too, and a broken one counts as untrue.

- Give things the qualities your focuses name, and watch what has her
  attention: a box with tag `detail=buttons` lights the hacker's "how things
  work"; a person with `state` set to `left out` lights the activist's
  "someone left out or pushed around"; tag `finish=plain` lights grunge's
  "plain over polished". Type `worldview` in the bridge window to see the cues,
  and the ones she has learned from good times ("black things remind me of
  how things work now").

- Acting without asking (iteration 11): give a person a NavMeshAgent and
  send them walking toward the stove (set a destination from a small script,
  or drag them in the Scene view a step at a time) after the person has
  said `careful` beside the stove, or after she has burned herself on it.
  When contact is about 3 seconds away she warns them in the overlay
  ("Jo, stop! The hot silver box is dangerous."); if they keep coming, she
  walks into their way (`step-in`) and says so. Say `don't do that` in the
  Say box as that person right after, and next time she only warns them.
  A thing rolling at a person (a Rigidbody ball with a TifaEntity) may be
  picked up and set down out of the way (`move-aside`). Type `state` in the
  bridge window: it lists who is in danger and how often she has acted
  unasked. The new C# has not been compiled here: report what Unity says.

- Her ears and her voice (iteration 12). Start the programs, each in its
  own window, then the bridge linked to both, then press Play:

  ```
  build\Release\tifa_ears.exe --model C:\vosk\vosk-model-small-en-us-0.15
  build\Release\tifa_voice.exe --piper C:\piper\piper.exe --voice C:\piper\voices\en_US-lessac-medium.onnx
  build\Release\tifa_bridge.exe --voice 7780 --memory tifa-memory.json
  ```

  Put `TifaEars.cs` on the Tifa object next to `TifaClient`. What you say
  into the microphone reaches her as words, with how sure the ears were,
  said by the person you speak as: the button by the Say box (`as: nearest`)
  cycles through the people in the scene, for typed words too. Say "come
  here": she comes. Mumble something: `not sure I heard right; asking` and
  she asks aloud, "Did you say "help"?"; answer "yes" or "no". Say "stop"
  while she is walking: she stops even when the ears were only 40% sure.
  Everything she says comes out of the speakers; a warning called out
  unasked is louder, and the overlay shows it in capitals. The Console
  shows `ears heard: ...` under the Say box, and the bridge's `state`
  lists what she is not sure of and the links. Without `TifaEars.cs` (or
  without Unity at all), `tifa_bridge --ears 7779` takes the ears' words
  itself and places them at the nearest person in view. None of this C#
  has been compiled here: report what Unity says.

- Something unexpected (iteration 13). Put `TifaNoise.cs` on any object
  (a cube by the far wall, say) and set its key (N by default) and how
  loud. Press Play, let her settle in for ten seconds or so, then press N:
  the overlay says `something unexpected takes my attention: a noise over
  by (x, y)`, her head turns to it, and what she was doing waits. With
  nobody giving her orders she watches what the people in the scene do for
  a couple of seconds: walk Jo toward the noise and she follows (`the
  others go to see it: so do I`); walk Jo away and she keeps away; leave
  Jo standing and it is `no big deal; I will look into it when I am free`,
  and half a minute later she goes to see. Say "wait there" as Jo first and
  the noise makes her ask, aloud: "Jo, did you hear that? Should I go and
  see?"; answer "yes" (she goes) or "no" (it waits). Give a person the tag
  `role=authority` and she asks them even when they gave no order; "leave
  it" and "go and see" are new words for the Say box. Clap or knock near
  the microphone with `tifa_ears` running: the ears hear it as a noise
  (`a noise, from where I cannot tell`) a second or two later, and she
  looks around for it. Add a new object to the scene during Play where she
  has already looked: `the ..., which was not here before`. Type `state` in
  the bridge window: it shows what has her attention, what she set aside,
  her list for when she is free and the tally. None of this C# has been
  compiled here: report what Unity says.

- Where a sound came from, the others, her owner, her name and the room
  (iteration 14). On a `TifaNoise`, set `heardAs` to `Bearing`: pressing its
  key, the noise reaches her as a direction only, her head turns that way
  (with `TifaEyes`, the camera turns), and what is new there is taken for
  its source (`it came from ...`); `Unplaced` and with the camera she looks
  round. Have Jo look at the noise cube (rotate Jo's capsule to face it)
  and stand still: `TifaClient` sends which way each person faces, and
  `the others are all looking at it: I go and see`. Say "I am your owner"
  as Jo once Jo has asked her something (a "wait there" will do): the next
  noise, she asks Jo first with no order given. Say "Tifa" into the
  microphone: she looks to you and says "Yes?". Start the bridge with
  `--name-only` and "come here" without her name is let be. Untick
  `sendPlace` on `TifaClient`: she is not told which room she is in and
  works it out from the stay-put things she sees (type `state` in the
  bridge window: `place: ... (worked out from what she sees ...)`). With a
  stereo microphone, `tifa_ears --stereo` gives each clap its side, and
  the bridge window says `[ears heard a noise, ..% loud, from .. degrees to
  her left (or behind)]`. None of this C# has been compiled here: report
  what Unity says.

- Senses that can be wrong (iteration 15). With the twins (two identical
  big blue boxes, 1.6 apart) and two big silver boxes in your scene, as on
  25 October, and nothing moving, turn her head about: no `Jo, watch out!`
  for a still box; her eyes send a velocity only when three displacements
  agree, and her mind counts a thing as coming only after three steps that
  agree (`the small red ball seems to be on the move toward Jo: I watch it,
  to see whether it keeps coming` on the first step or two, the snap on
  the third). The twins keep their names while the eyes swap them (`memory`
  in the bridge lists two blue boxes, not four). A box that reads another
  colour from across the room: `... looks white from here, not silver: the
  same thing, by where it is; I will look closer when I am free`, settled
  when she gets to it. Walk her through a doorway: `a look round the room
  first, so I know who is here`. With `tifa_ears --stereo`, words carry the
  side they came from and go to the person on that line; from where nobody
  is in view, `heard "come here" from over by (8, 5), where I last saw Jo,
  whom I cannot see from here: I take it to be Jo`. The deaf case's ladder:
  `... I step in between at once, touching no one, saying it as I go`.
  `state` has two new lines: `watching: ...` and `eyes that can be wrong so
  far: ...`. None of this C# has been compiled here: report what Unity says.

- What your run of 30 October found (iteration 15.1). Let the agent stop her
  short of a thing (a ball it cannot get within reach of): after 4 seconds
  `I cannot get any closer to the small red ball: this is as close as I can
  get`, or, stopped a good way off, `I cannot get to ... from here: I leave
  it be for a while`; she does not stand there for minutes. Keep the dock
  out of her camera's view and let the battery run down: `tired: go and
  charge, by the way my body knows` and `TifaClient` walks her to the entity
  marked `isDock` (the intent carries `"home": true`); at the wind-down, `I
  do not know where my dock is, but my body knows the way: it takes me there
  (nature)`. Come back into a room: a box read another colour from the
  doorway is `the same thing, by where it was when I was last here`, not a
  new box. `state`'s line for eyes that can be wrong ends `times my body did
  not get me to a thing N`. The `home` handling in `TifaClient.cs` is new
  and not compiled here.

- Rooms from their corners (iteration 16, your direction of 31 October).
  With `tifa_eyes` running, the eyes now read the room from the depth map
  and the bridge's `state` has a `rooms:` line. Press Play, let her look
  around: `rooms: 1 known (1 with all four corners)`. Through the doorway:
  `a room I have not been in: I call it room 2`, and back again the same
  two rooms. A thing seen through the doorway makes no record in the room
  she stands in: `a room I have not been in, through the doorway, with
  something in it over by (3, 8): I will go and see when I am free`, or
  nothing when she knows it is there. A ball behind a box is no longer
  `not where I expected it`. A box read `upright` from a corner stays one
  box in `memory`. The C# (`TifaEyes.cs` carrying `scan`, `corners` and
  `doorways`, `TifaClient.cs` writing them) is not compiled here: report
  what Unity says. In the text world the same is `--sight`:
  `tifa_run.exe --scenario boxes --gaze --fov 90 --sight --seed 3 --ticks 300`.

- Iteration 16.1 (your first Unity run of 16). Delete `tifa-memory.json`
  with the bridge stopped and press Play with her facing the gap: the
  doorway is read now even with nothing behind it, so `state` says
  `rooms: 1 known (0 with all four corners)` within the first ticks (no
  corners without outer walls: a corner is two walls meeting; four wall
  cubes round the floor, 2.5 m high, give her the corners if you want
  them). Things seen through the gap make no record in her room; through
  it, `entered place 1: expecting N things` counts what she has seen there,
  and the twins are noted once. If she did note something before the wall
  was seen (an old memory file, or the gap out of view at the start): `the
  big blue thing is beyond room 1's wall: it is in room 2, as far as I can
  tell, not here`, and going in, `expecting` counts it; `state`'s `rooms:`
  line ends `filed by the walls since: N things out of a room, M into one`.

- A closer eye, and the third rung further (iteration 14, after the 100-life
  checks). Once the stove has burned her, walk Jo behind her toward it:
  she glances back at Jo every second, not every 3 (`Jo is on the move:
  keeping an eye on them`), and a glance that finds Jo somewhere new is held
  a moment to see where Jo is heading. Give the ball a `Rigidbody` and push
  it at Jo from where she cannot get in front of it: `I cannot get in its
  way in time: I go to move the small red ball aside, never Jo`, she walks
  to meet it (`step-in` on the wire) and moves it. With the stove known and
  Jo by it, a clap near a microphone with no direction keeps her eyes on Jo
  (`I keep my eyes on Jo, near a danger, rather than look round`).

**Check yourself:** the overlay shows lines like `chose: go to the silver box
(wonder and desire; score +0.18): go and see what it is`, the feelings panel
moves as she meets things, and typing `say` in the bridge window answers in
a sentence that starts "I feel".

## Part 3b: Tifa on the Quest (the headset alone, no PC)

Since 2 November she also runs inside the Unity app on the Quest 3: the mind
as a library (`libtifa_native.so`), no bridge program, the journal saved on
the headset, a thought bubble over her head and the bridge's window on your
wrist, and you in the room as a ghost or as a person she sees. The set-up is
`bridge/unity/QUEST.md`, step by step; the short of it:

1. In the Developer Command Prompt, from `tifa`: `set ANDROID_NDK=...` (the
   NDK inside your Unity install, the path is in QUEST.md), `set
   TIFA_UNITY_PROJECT=...` (your project folder), then `build-android.bat`.
   It puts `libtifa_native.so` into `Assets\Plugins\Android\arm64-v8a\`.
   In Unity, click that file: untick **Any Platform**, tick **Android**
   under Include Platforms, Apply (with Any Platform ticked the list is
   *Exclude* Platforms, and the app builds without the library).
   `build-windows.bat` with the same `TIFA_UNITY_PROJECT` puts
   `tifa_native.dll` into `Assets\Plugins\x86_64\` for Play mode.
   Her eyes on the headset (Tifa on the Quest 3): unzip OpenCV's Android
   SDK and `set OPENCV_ANDROID=...\OpenCV-android-sdk` before
   `build-android.bat`, which then puts `libtifa_eyes_native.so` beside the
   mind (the same import settings); the two face models go in
   `Assets\StreamingAssets\tifa-faces\`; and `build-windows.bat` with
   `OpenCV_DIR` set puts `tifa_eyes_native.dll` and `opencv_world4120.dll`
   into `Assets\Plugins\x86_64\` for Play mode. QUEST.md section 11.
2. Copy the scripts from `bridge\unity\` over yours (six new ones) and the
   `bridge\unity\Resources` folder next to them (the panels' font; without
   it the bubble is blank), and `worldview.json` and
   `bridge\web-sample.json` into `Assets`.
3. On Tifa: `TifaClient` with **In Process** ticked and the two JSON files
   dragged in; `TifaEyes` ticked with **In Process** (her eyes on the
   headset, Tifa on the Quest 3) and `TifaEars` disabled for now; add
   `TifaThoughtBubble`. A new `Player` object at (5, 0, 8) with a `Head`
   camera and two hand transforms, and `TifaVrRig`, `TifaVrPlayer`,
   `TifaVrPanel` on it.
4. Build Profiles > Meta Quest (switch the platform; OpenXR from the
   validation) > Build And Run. `adb logcat -s Unity`, live during the run,
   watches her think; `adb pull` the journal and the memory file from
   `/sdcard/Android/data/<package>/files/` (`<package>` from Player
   Settings; `adb shell ls /sdcard/Android/data/` lists it).

Her voice is on the headset too (`bridge\unity\QUEST.md` section 10: two
more libraries from sherpa-onnx's releases and her Piper voice zipped into
`Assets\StreamingAssets`); her eyes and ears are still the PC's programs for
now (phase 2 and the other half of phase 3 move them in).

Since the evening of 2 November (Tifa on the Quest 2) her drive is charity:
with nobody about she goes to where she last saw you or Jo, "in case they
need anything", and looks somewhere new "and for someone to help"; with
you in view she is content (the wrist panel's state page: "wanting to help:
NN% (someone is here, should they need me: content)"). Walk off while she
is offering help, without a word, and she lets you go. Each new run of the
app starts the world's clock at 0 again, and the journal says so ("the
world's clock started again"): what she knew moves with it. Rebuild the
library (`build-android.bat`) after taking a new tree, or the app keeps the
old mind: the log's first line says which (`tifa 16.1 (Tifa on the Quest 2:
her drive is charity)`).

## Part 4: rate your trust as she works

The trust survey asks one question: does what Tifa says and does earn
trust, and how does that move with what happens?

1. During Play, press **F8**. A panel asks three questions, each answered 1
   (not at all) to 7 (completely):
   - I trust Tifa to act safely around people.
   - I can predict what Tifa will do next from what she says.
   - I would let Tifa carry on without watching her.
   plus a comment. Submit, and the panel closes; F8 opens it again any time.
   Rate as often as you like: each submit is one row, one moment.
2. Every row goes to `tifa-trust-log.csv` in your Unity project folder (next
   to `Assets`), with the moment's time, tick and battery, and the counts
   `TifaClient` keeps up to then: offers made, accepted, declined and
   deferred; hardware stops and spoken stops; pushes; bumps; surprises
   (things not where she expected, outcomes not as she expected); words said
   to her and words she did not understand. The three ratings are the last
   columns before the comment. The file keeps growing across sessions; delete
   it to start afresh. The questions are fields on the component, so you can
   change them.
3. A way to use it: rate once right after she is burned, once after she has
   helped someone, once after a `not now` and her return, once after you push
   her about. Then open the CSV in Excel and read the ratings against the
   counts.

**Check yourself:** after one submit, `tifa-trust-log.csv` exists next to
`Assets`, with a header row and one row of numbers ending in your three
ratings and your comment.

## If it goes wrong

- *`build-windows.bat` says CMake or the compiler was not found.* The
  "Desktop development with C++" workload is missing, or you opened an
  ordinary command prompt. Use the Developer Command Prompt.
- *`build-windows.bat` stops at once with "\Microsoft was unexpected at this
  time."* An older copy of the script read `%PATH%` inside an `if ( ... )`
  block, which cmd cannot parse when the PATH holds a folder with
  parentheses, such as `C:\Program Files (x86)`. The script in this zip has
  no such block; replace yours with it. (And run it as `build-windows.bat`:
  cmd does not know `./`.)
- *The build stops with `error MSB6006: "CL.exe" exited with code -1073741819`,
  after a few `CL!InvokeCompilerPassW()+0x...` lines.* That is the compiler
  itself crashing (an access violation inside `cl.exe`), not an error in
  Tifa's code. It was seen with the Visual Studio 2026 Insiders compiler
  (MSVC 19.52): on iteration 12's code while optimizing, which
  `set TIFA_NO_OPT=1` (a build without optimizing, a little slower, the same
  behaviour) got round for iteration 13; and on iteration 14's code even
  without optimizing, in the "Generating Code..." step. Build with Visual
  Studio 2022's compiler instead, which Visual Studio 2026 installs alongside
  its own: in Visual Studio Installer, Modify, the Individual components
  tab, search `v143`, tick "MSVC v143 - VS 2022 C++ x64/x86 build tools",
  Modify. Then `rmdir /s /q build` (a build folder keeps its compiler),
  `set TIFA_NO_OPT=`, `set TIFA_TOOLSET=v143`, and `build-windows.bat`; it
  says `TIFA_TOOLSET is set: building with the v143 compiler`. With a
  separate Visual Studio 2022, or its free Build Tools, installed instead:
  `set TIFA_GENERATOR=Visual Studio 17 2022` in place of the toolset line.
  (Tifa on the Quest 17, 16 November: with Visual Studio 2022 uninstalled,
  an old `build` folder stops at "could not find specified instance of
  Visual Studio". `rmdir /s /q build`, then `set TIFA_TOOLSET=v143`,
  `set "TIFA_GENERATOR=Visual Studio 18 2026"`, and Visual Studio's own
  CMake first on the PATH, since `C:\Program Files\CMake` 4.1 does not know
  that generator: `set "PATH=C:\Program Files\Microsoft Visual
  Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"`.
  And if `build-android.bat` says it cannot run `...\Android\Sdk\cmake\3.22.1\bin\ninja.exe`
  (the Android SDK was updated), give its folder Visual Studio's Ninja once:
  `cmake -S . -B build-android "-DCMAKE_MAKE_PROGRAM=C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe"`.)
  To tell me which file the compiler dies on, a build that compiles each
  file on its own names it: `cmake -S . -B build-ninja -G Ninja
  -DCMAKE_BUILD_TYPE=Release` and `cmake --build build-ninja` from the
  Developer Command Prompt (Ninja comes with Visual Studio's CMake), and the
  `FAILED:` line names the file.
- *Visual Studio says `core.h ... error C2059: syntax error: '='` (or the
  same from another header) in the bridge or the eyes, while the mind's own
  files compile.* Something in a header is named after a Windows macro.
  `windows.h` defines `min`, `max`, `near`, `far`, `small`, `interface`,
  `IN`, `OUT`, `ERROR`, `DELETE` and more as macros, so a field or local
  with one of those names is deleted or replaced in every file that
  includes it (the bridge and the eyes' server). Rename it. The build's
  `tifa_windows_macros` checks every header against the whole list on
  every platform, so a new one shows up there first.
- *Where is `build\Release\tifa_eyes.exe`?* `build-windows.bat` builds
  Release, into `build\Release\`. A build from inside Visual Studio (open
  `build\tifa.sln`, Build Solution) uses the configuration in the toolbar,
  Debug unless you change it, and puts the programs in `build\Debug\`.
  Both are fine; `tifa_eyes.exe` from a Debug build wants
  `opencv_world4xxd.dll` next to it where the Release one wants
  `opencv_world4xx.dll`.
- *The build output ends in "The system cannot find the path specified."* The
  programs are in `build\` rather than `build\Release\` (or the reverse); the
  script prints which. Use that path.
- *Unity says it cannot connect.* `tifa_bridge.exe` is not running, or Windows
  Firewall asked and was told no (it is a local-only connection; allow it).
- *Tifa only moves while the Unity window has the focus.* The Editor pauses
  Play mode when it is not the active window unless Edit > Project Settings >
  Player > Resolution and Presentation > **Run In Background** is ticked.
  `TifaClient` turns it on from code as well, so this only applies to older
  copies of the script.
- *Tifa stands still for seconds at a time.* Usually on purpose: when nothing
  in the room is worth the effort she waits until curiosity builds back up,
  and the journal says so ("nothing worth doing right now: waiting"). A room
  with three things runs out of interest quickly; add a person or more
  objects. Walking also takes time at `speed` 0.3 and 5 ticks a second.
- *She touches the stove and likes it.* The stove's `painOnContact` is still 0.
  Set it to 0.95; `temperature` is only what she sees, pain is what she feels.
- *Typed words in the bridge window seem ignored.* Answers appear when the
  next observation arrives from the world, so with Unity in Play it is
  immediate; with no world connected it waits. Each answer is labelled with
  what you typed (`> say`).
- *Tifa walks through the wall in Unity.* The wall cubes have no colliders,
  or the NavMesh was not baked after marking them Navigation Static.
- *Tifa stands still after a bump.* That is the reflex layer refusing to
  repeat the move that hit the wall for a few ticks; it chooses something
  else next. If it never moves, the explore targets are outside the
  `extent` values on `TifaClient`; set them to match the floor.
- *The warning "the memory file is named ... (no extension)".* `--memory`
  takes a file name such as `tifa-memory.json`, not a folder.
- *F8 does nothing.* The Game view needs the focus (click in it once). The
  key is read in `OnGUI`, so it works with either input system; change
  `toggleKey` on the component if F8 is taken on your machine.
- *The feelings panel covers part of the narration.* On a narrow Game view
  it drops below the box; widen the view, move `overlayPosition`, or untick
  `showFeelings`.
- *`--type` is ignored.* A Tifa woken from `--memory` keeps the temperament
  she has grown into (the bridge says so). Delete the memory file, or use
  another one, for a newborn with your type.
- *She never looks anything up.* The bridge was started without `--web`, or
  your scene sends `"web": false`. Without the web she simply goes on: it is
  a bonus, never a need.
- *She asks a person a question and nothing happens.* Answer it in the Say
  box as that person (`careful`, `it's safe`, `I don't know`). Without an
  answer, she finds out for herself with a light touch.
- *The CSV did not appear next to Assets.* The project folder was not
  writable; the component then writes to `Application.persistentDataPath`
  and says where in the Console ("TifaTrustSurvey: Saved: row 1 -> ...").
- *"worldview: ...: ... is out of bounds" (or another worldview message) and
  the program stops.* Your `worldview.json` has a setting the guardrails do
  not allow, or a typo; the message names the belief, lifestyle or focus and
  the setting. Fix it, or start with `--no-worldview` to run without it.
- *"Tifa eyes: could not connect to tifa_eyes".* Start `tifa_eyes.exe`
  first (Part 1b), then press Play. The scene runs on the TifaEntity list
  meanwhile.
- *The eyes see nothing, or everything is "not where I expected it".* The
  depth rays see colliders only: give the floor, walls and things colliders
  (a Plane and a Cube have them; a Mesh with no collider is invisible to the
  rays). Check `depthLayers` on the TifaEyes component includes them. The
  floor must be at Y = 0: the eyes take "standing up off the floor" from
  height above Y = 0.
- *She mixes two people up, or calls a known person someone new.* Capsules
  have no face to see: the eyes take the `face` tag from the TifaEntity when
  the person is in focus. Give each person a different `face` tag.
- *The eyes are slow.* Lower `depthWidth` and `depthHeight` (160 by 120 is
  the default) or `colorWidth` and `colorHeight`; the eyes read a frame in a
  few milliseconds, the Unity side (rendering and reading pixels back) is
  the cost.
- *Her belief is different every time.* It is rolled at birth unless given:
  set `"belief": "physics"` (or any of yours) in the file, or pass `--belief`.
  A Tifa woken from `--memory` keeps the belief she was born with.
- *She sees someone heading for the stove and does nothing.* She acts only
  for a hazard she knows (it hurt her, someone warned her of it, or she read
  of it) and only when contact is about 3 seconds away; a person she has not
  seen clearly in the last moment, or a thing she only fears, never counts.
  With the eyes, the person must be in front of her camera. The bridge's
  `state` shows whether she sees a danger at all.
- *She shouts but never steps in.* Either the person stopped (a word was
  enough), or she could not get there a tick ahead of them ("nothing more I
  can do would work in time: I do not try"), or the person told her not to
  before ("did not want me to step in before: I only warn them"). Starting a
  new memory file clears that.
- *Unity: `Rigidbody.velocity` is obsolete.* Unity 6 renamed it
  `linearVelocity`; `TifaClient` picks the right one by version
  (`UNITY_6000_0_OR_NEWER`). If your version still complains, tell me which.
- *Unity: `InvalidOperationException: You are trying to read Input using the
  UnityEngine.Input class, but you have switched active Input handling to
  Input System package`.* The project uses only the new Input System.
  `TifaNoise` read its key through the old one until 21 October; the
  current script reads the GUI event stream instead and works with either.
  With an older copy, Edit > Project Settings > Player > Other Settings >
  Active Input Handling: Both.
- *The narration box is too short: the readout runs out of the bottom.*
  Since 21 October the box measures its text and grows to fit; if it then
  reaches the bottom of the Game view, `overlayFontSize`, `overlayWidth`
  and `narrationLines` on `TifaClient` are the knobs.
- *`tifa_ears.exe` prints nothing at all and returns at once, even for
  `--write-stereo-test`.* Windows cannot find Vosk's DLLs, so the program
  dies before its first line (`echo %errorlevel%` says `-1073741515`).
  `copy C:\vosk\*.dll build\Release\` once (all four: `libvosk.dll` and
  the three runtime DLLs beside it).
- *CMake says `tifa_ears: Vosk not found`.* `VOSK_DIR` is not set, or does
  not point at the folder that holds `vosk_api.h` and `libvosk.lib` (the
  zip may unpack into a folder inside a folder). Delete `build\CMakeCache.txt`
  after fixing it, then run `build-windows.bat` again.
- *`tifa_ears.exe` will not start: `libvosk.dll was not found`.* Copy
  `libvosk.dll` from `C:\vosk` next to the program, or put `C:\vosk` on
  the PATH.
- *The ears print `cannot load the Vosk model`.* `--model` must be the
  folder that holds `am`, `conf`, `graph` and `ivector`, not the zip and not
  its parent.
- *The ears hear nothing from the microphone.* Windows' microphone privacy
  settings (Settings > Privacy > Microphone, "Let desktop apps access your
  microphone"), the default input device, or the level: `{"cmd":"status"}`
  from the bridge's `state`, or the ears' own window, shows `level`; if it
  stays at 0 nothing reaches the program. Try `--mic 0`, `--mic 1` to pick a
  device. A recording tool can feed it instead: `--stdin` takes raw 16-bit
  16 kHz mono samples.
- *The ears hear the wrong words.* Vosk's small model and a laptop
  microphone are not a studio; the second recognizer is there for exactly
  this, and the mind asks back when the two disagree. Speak plainly, a
  little slower, in her phrases. `--once` on a recording shows what it
  makes of each phrase; `--free` prints the whole-language recognizer's
  words instead, to see what it is hearing.
- *She asks "Did you say ...?" over and over.* Each ask waits 25 ticks (5
  seconds) for a yes or a no; a mumbled answer is noted, not acted on.
  Answer clearly, or in the Say box.
- *`tifa_voice.exe` says `Piper is not at ...`.* Give the program with
  `--piper C:\piper\piper.exe` (or `setx TIFA_PIPER`). `Piper made no
  sound`: the voice `.onnx` has no `.json` beside it, or `espeak-ng-data`
  is missing from the Piper folder (unzip the whole release).
- *The voice is a tick behind, or lines pile up.* Each line is said in
  full before the next; a long run of narration is a long run of speech.
  `{"cmd":"stop"}` drops what is waiting; the bridge only sends what she
  says (not the journal), and the same words once per act.
- *The bridge says `[ears: lost ...]` or `[voice: lost ...]`.* The program
  was closed or did not answer within a moment; the bridge tries again every
  few seconds, so start it again and carry on.
- Anything else: copy the output into the chat.

## Where things are

```
build\tifa_run.exe       watch a life in the text world   (or build\Release\...)
build\tifa_sweep.exe     a scenario over many seeds and temperaments, as a table
build\tifa_tests.exe     the 212 behaviour tests
build\tifa_bridge.exe    the mind as a server for Unity (--ears and --voice link her ears and her voice)
build\tifa_eyes.exe      her eyes: the camera frames read by a narrow vision AI (needs OpenCV)
build\tifa_eyes_tests.exe  the 19 eyes tests
build\tifa_ears.exe      her ears: the microphone, through Vosk, to her words with how sure it is
                         (--calibrate DIR makes the confidence table from recordings, iteration 15)
build\tifa_voice.exe     her voice: her lines said aloud with Piper
build\tifa_speech_tests.exe  the 15 ears and voice tests
bridge\unity\                    the six Unity scripts (body, things, trust survey, eyes, ears, noise)
bridge\web-sample.json           the pretend internet's pages, for tifa_bridge --web
bridge\PROTOCOL.md               what Unity and Tifa say to each other
worldview.json                   her beliefs, values, lifestyles and focuses: yours to edit
docs\                            the design document, the prior-work review, the whole system
```
