# Tifa on the Quest, phase 1: the mind in the headset

Everything runs on the Quest 3: the mind as a library inside the Unity app, no bridge program, no PC once the app is built. In phase 1 she saw the `TifaEntity` list, as the no-eyes mode does on the PC; her voice came the same day (section 10) and her eyes in phase 2 (section 11, 3 November); her ears are phase 3. You watch her as a ghost (fly, unseen) or walk her room as a person she can see. What she thinks floats over her head; the bridge's window is on your wrist; the journal is saved on the headset.

Unity 6000.3 (6.3), Unity's OpenXR plugin, no XR Interaction Toolkit, no Meta classes: the scripts use `UnityEngine.XR` only, so they drop into a project set up like your other Quest projects.

This file was written before the first headset run and brought up to date after it (2 November): the steps below are the ones that worked, section 9 lists what the first run found, so you recognise it if it comes back, and section 10 is her voice (phase 3's voice half, pulled forward the same afternoon).

## 1. Build the library (once per Tifa delivery)

In the Developer Command Prompt for VS, from the `tifa` folder:

```
set ANDROID_NDK=C:\Program Files\Unity\Hub\Editor\6000.3.25f1\Editor\Data\PlaybackEngines\AndroidPlayer\NDK
set TIFA_UNITY_PROJECT=C:\path\to\your\Tifa\Unity\project
build-android.bat
```

That builds `build-android\libtifa_native.so` (arm64) and copies it to `Assets\Plugins\Android\arm64-v8a\` in your project. If the NDK is elsewhere, Unity Hub > Installs > the gear > Add modules shows whether "Android SDK & NDK Tools" is installed; the path above is where it puts them. Unity can be open or closed while it runs; open, it notices the new file by itself.

For Play mode in the Editor (no headset needed; the keyboard stands in), also:

```
set TIFA_UNITY_PROJECT=C:\path\to\your\Tifa\Unity\project
build-windows.bat
```

which copies `tifa_native.dll` to `Assets\Plugins\x86_64\` after the tests.

**The plugin's import settings** (the first run's main fault; read this twice). In Unity's Project window, click `Assets/Plugins/Android/arm64-v8a/libtifa_native.so` once and look at the Inspector:

- **Untick "Any Platform"** at the top. Only then does the list underneath read **Include Platforms**; with Any Platform ticked, the same list is **Exclude Platforms**, and a tick there keeps the library *out* of the build.
- Under Include Platforms tick **Android** only (nothing under Editor or Standalone). Platform settings for Android: CPU **ARM64**.
- **Apply.**
- Check the file Unity wrote: right-click the plugin > Show in Explorer, open `libtifa_native.so.meta` in Notepad. It must say `Android:` then `enabled: 1`, and `Any:` then `enabled: 0`. (`Exclude Android: 1` under `Any:` with `Android: enabled: 0` is the wrong state: the app builds and runs, but without the library; the logcat shows `DllNotFoundException`, `TifaClient` switches itself off, and the journal file holds only its dated header.)

`tifa_native.dll`, if you built it: Any Platform unticked; Include Platforms: Editor (CPU x86_64, OS Windows) and Standalone Windows x86_64; not Android. Apply.

## 2. Scripts and files

Copy every `.cs` in `bridge/unity/` into your project's scripts folder (`Assets/Tifa/`), overwriting the old ones (`TifaClient.cs`, `TifaEyes.cs`, `TifaEntity.cs`, `TifaNoise.cs`, `TifaEars.cs`, `TifaTrustSurvey.cs`) and adding the new ones: `TifaNative.cs`, `TifaVrRig.cs`, `TifaVrPlayer.cs`, `TifaVrPanel.cs`, `TifaThoughtBubble.cs`, `TifaVrUi.cs`, `TifaVoice.cs` (section 10). Copying in Windows Explorer with Unity open is fine: switch back to Unity and it compiles them (watch the Console: 0 errors; two warnings are expected, `XRDevice` is obsolete and the Input Manager deprecation).

Copy the folder `bridge/unity/Resources/` (with `TifaFont.ttf` and its licence) into the scripts folder, so the project has `Assets/Tifa/Resources/TifaFont.ttf`. The folder must be named `Resources`: a Resources folder is always in the build, and the panels load the font from it by name. Unity's own built-in font is stripped from a build when nothing in a scene uses it, and the first headset run's bubble and panel were blank for that reason. (Any `.ttf` works under that name; the one shipped is Lato, under the Open Font License; Unity's URP samples carry a copy too.)

Copy `worldview.json` and `bridge/web-sample.json` into `Assets/` (anywhere; Unity reads `.json` as a TextAsset). They are written to the app's storage at start, so an edit in the project reaches her on the next run.

## 3. The scene

The scene is the one you have (floor, walls, the gap, the twins, the big boxes, the ball, the dock, Jo). Changes:

**Tifa** (the object with `TifaClient` and the `NavMeshAgent`):
- `TifaClient`: tick **In Process**. Memory File Name `tifa-memory.json`. Drag `worldview.json` into **Worldview Asset** and `web-sample.json` into **Web Pages Asset**. Seed, Type, Threat as you like (a newborn only; a woken Tifa keeps hers). Save Journal ticked. Show Narration can stay on (it draws on the flat mirror view, not in the headset). **Fresh Memory**: tick it for one build when you want a newborn next start (it deletes the memory file on the headset before she wakes), then untick it; the same as deleting the file with adb.
- `TifaEars`: unticked in phases 1 to 4; **ticked** since the Quest 5, her ears on the headset's microphone (section 13). `TifaEyes`: unticked in phase 1 (disabled, `TifaClient` sends the entity list); **ticked** since phase 2, her eyes inside the app (section 11).
- Add Component **TifaThoughtBubble** (defaults are fine: its bottom edge 2.15 m over her feet, just over her head, 3 lines with the newest nearest her head, letters 44 mm at 2 m and the bubble growing with your distance so they stay readable across the room, its top never above the story's ceiling less a hand; since Quest 7, it was 2.1 m over her centre and 4 lines before, most of it in the ceiling in the building).
- Add Component **TifaVoice** (section 10; defaults are fine).
- `TifaClient` > Body > **Touch Range** 0.8 is how far her hand reaches beyond her body's edge; the mind is told her reach from her centre (her NavMeshAgent's radius, 0.5, plus it), so a body a metre wide can touch things. Before this she stood 0.85 m from the stove, as close as the NavMesh let her, and the mind (0.8 m from the centre) never let her touch: she went to the stove and the ball by turns for two thousand ticks.

**Player** (new):
- GameObject > Create Empty, name it `Player`, position **(5, 0, 8)**: a few metres from her and out of her way (she starts at (2, 1, 2); a Player at (2, 0, 2) starts inside her, and the first thing you see is the inside of a capsule). Its y is the floor: 0.
- GameObject > Camera, name it `Head`, make it a child of `Player`, position (0, 1.7, 0) (tracking overrides it), tag `MainCamera`, Near 0.05. It keeps the Audio Listener.
- Two empty children of `Player`: `LeftHand` and `RightHand` (optional: a small cube under each, scale 0.03, to see your hands).
- On `Player`, Add Component: **TifaVrRig** (drag `Head`, `LeftHand`, `RightHand` into its fields), **TifaVrPlayer** (Face Name `visitor` or your name in lower case; Body Color; Color Tag the colour word she would see; a photo for the face is optional; **Smooth Turn** ticked, 90 degrees a second; untick it for snap turns), **TifaVrPanel** (Attach To Hand ticked).
- The old `Main Camera` of the scene: disable it (or delete it). One camera, one Audio Listener.

Nothing else moves. The NavMesh stays as baked (the `NavMeshSurface` on the floor); in person mode the player carves it, so she walks round you.

If your avatar shows up pink in the headset, the shader was stripped from the build: Project Settings > Graphics > Always Included Shaders, add `Universal Render Pipeline/Lit` (or `Standard` without URP). The panels use Unity's UI shader, which is always included.

## 4. Project settings that matter here

- **The platform.** Unity 6.3's File > Build Profiles has a **Meta Quest** platform (Android with the Quest's settings). Click it, Switch Platform. If the OpenXR package is not in the project, the Project Validation that opens offers to install it (`com.unity.xr.openxr`) and to fix the rest; take the fixes. Under Project Settings > XR Plug-in Management > OpenXR (the Android tab): **Meta Quest Support** in the feature groups, and the three Touch controller profiles (Oculus Touch, Quest Touch Plus, Quest Touch Pro). Without the profiles the controllers do nothing in the app; the build script checks them before every build (section 20, items 7 and 8). A Tifa project that was a plain Android project before works the same way once switched.
- Player > Other Settings > **Active Input Handling: Both** (or the old Input Manager) if you want the keyboard stand-in in the Editor. The headset itself does not need it. With Both, each build asks "Unsupported Input Handling on Android": **Ignore**; it builds and runs.
- **The package name** (Player > Other Settings > Identification): it names the app's folder on the headset, where the journal and her memory go (section 7). A project made from the URP template keeps the template's own name, `com.UnityTechnologies.com.unity.template.urpblank`, until you change it; `adb shell ls /sdcard/Android/data/` shows what it is.
- Minimum API level: the URP template's 25 is fine (the library is built for 29; the Quest 3 runs Android 14).
- No storage permission: the memory and the journal live in the app's own folder.

## 5. Build and Run

File > Build Profiles > Meta Quest: Run Device your Quest 3 (Refresh if the list is empty; USB debugging on, as for your other project), **Build And Run**, save as `Tifa.apk` in the project folder (replace the old one). The first build takes a few minutes (IL2CPP); later ones about a minute. The app starts on the headset by itself.

The logcat of a good start (`adb logcat -s Unity`, section 7), after Unity's own lines:

```
Tifa: using the NavMeshAgent on this object for navigation.
Tifa: the journal is written to /storage/emulated/0/Android/data/<package>/files/tifa-journal.txt
Tifa: the mind runs in this app (tifa 16.1 (Tifa on the Quest, phase 1.1: the body's reach)); memory in /storage/emulated/0/Android/data/<package>/files
Tifa: no memory to wake from (...): a new Tifa is born          (or: Tifa woke up from ...)
Tifa: her worldview: .../worldview.json (she believes atheism; she lives the stoic way)
Tifa: t=   0  my belief (rolled at birth): ...
Tifa: the pretend internet: 5 pages from .../web-pages.json
Tifa: no eyes (tifa_eyes not running?): sending the TifaEntity list instead.
Tifa: t=   0  new: #0 the small red ball {kind:object, shape:round, color:red, size:0.20}
Tifa: t=   0  new: #1 the silver box {kind:object, shape:box, color:silver, size:0.60}
Tifa: t=   0  chose: look up the silver box ...
```

Two warnings just before them, `Failed to create agent because there is no valid NavMesh`, are harmless: the `NavMeshSurface` adds its data a moment after the agents wake, and they attach to it (she walks: `I cannot get any closer to the hot silver box` follows within seconds). If instead the log shows `DllNotFoundException: tifa_native`, go back to section 1's import settings.

In the Editor: press Play with the headset off (no XR device): the keyboard stands in (WASD move, arrows turn and fly, Tab ghost/person, E next page, R how are you, Q hide the panel), and the panel floats by the camera.

## 6. In the headset

- **A**: ghost (fly, unseen) / person (walk at your real height; she sees `Visitor`, or your face name).
- Left stick: move along where you look. Right stick: turn (smooth, 90 degrees a second; snap turns of 45 degrees if Smooth Turn is unticked); as a ghost, up and down too.
- **X**: next page on the wrist panel (journal, state, memory, sources, worldview, help). **Y**: ask her how she feels. Left grip + Y: save her memory now. Left trigger + Y: sleep (consolidate). **B**: hide and show the panel.
- The thought bubble over her head shows her last three journal lines (four before Quest 7) and, in bold, what she says. Its first line, before her first thought, is `(waking up: the mind is starting)`: if the bubble is blank with no text at all, the font is missing (section 2); if it shows that line and nothing more, the mind is not running (the logcat says why). It grows with your distance (Scale With Distance on the component), so it reads from across the room; up close it is 1.6 m wide.
- What she says you also hear, from where she stands (section 10): a sentence about a second after the bubble shows it, a shout at once over whatever she was saying.

## 7. Logs and memory on the headset

With the headset plugged in (USB debugging on, as for Build and Run). `adb` is in your Unity install: `C:\Program Files\Unity\Hub\Editor\6000.3.25f1\Editor\Data\PlaybackEngines\AndroidPlayer\SDK\platform-tools\adb.exe` (`cd /d` into that folder, or put it on the PATH).

```
adb logcat -c                                                   (clear the buffer first)
adb logcat -s Unity                                             (live: every journal line, prefixed Tifa:; Ctrl+C to stop)
adb logcat -v time -s Unity > logcat.txt                        (the same, into a file; Ctrl+C when done)
adb shell ls /sdcard/Android/data/                              (the package name, if in doubt)
adb pull /sdcard/Android/data/<package>/files/tifa-journal.txt .
adb pull /sdcard/Android/data/<package>/files/tifa-memory.json .
adb shell rm /sdcard/Android/data/<package>/files/tifa-memory.json   (a fresh Tifa next start; or tick Fresh Memory)
adb shell ls -l /sdcard/Android/data/<package>/files/tifa-memory-store   (Quest 6: her store, a file a floor)
```

Since Tifa on the Quest 6 her memory file has her store beside it on the headset's own storage (`tifa-memory-store/`, the bodies of what she knows on floors two or more from hers); a fresh Tifa needs both moved aside (`adb shell mv` the file and the folder). A floor file there that cannot be read is set aside as it is (`floor-N.json.unreadable`, never written over) and what she knew of that floor's things rebuilt from their tags; the state page says `store trouble: ...`.

Watch the log live, during the run: `adb logcat -d` after the fact can come back empty, because the headset's log buffer turns over in minutes and Unity's lines are gone. `<package>` is the Player Settings package name (section 4). The journal file appends across runs with a dated line between them. Her memory is saved when the app pauses (headset off, home button), every 300 ticks, when she sleeps or hibernates, and when the app closes.

## 8. What to try first

1. Ghost. Watch her look around, go to the ball, read the pretend internet, back away from the hot box. The bubble shows it as it happens; the wrist panel's state page shows `rooms: none yet (the eyes have shown me no corner)` (phase 2 gives her the eyes).
2. Press A near her. In the bubble: `new: #N Visitor (person)`. Stand in her way: she routes round you (the obstacle) or stops and says so. Walk off: `Visitor is on the move`.
3. Y: she tells you how she feels, on the panel. Left grip + Y, then quit and start again: `Tifa woke up from ...` in the logcat, and she knows the room.
4. Pull the journal and send it to me, as you did the bridge logs.
5. Her drive is charity (Tifa on the Quest 2, the evening of 2 November; the logcat's first line says `tifa 16.1 (Tifa on the Quest 2: her drive is charity)` when this library is in). As a person in her view, Y: `Being of use is what I want most; Visitor is here, should they need me, so I am content.` Turn ghost and wait out of her sight: in a minute or so `go and find Visitor, in case they need anything` (or Jo), then `Visitor is not where I last saw them` and `look somewhere new, and look for someone to help`. The state page: `wanting to help: NN% (...)`. Each start of the app begins the world's clock at 0 again, and the journal says so (`the world's clock started again (at t=0, after t=2699): what I know by its time moves with it`): before this, a Tifa woken from her saved mind thought everyone had been here a moment ago and never looked for anyone.

## 9. What the first headset run found (2 November), and the fix for each

- **She stood still, turning to face me; the journal file was 30 bytes.** The library was not in the app: the plugin was imported with Any Platform ticked and Android ticked underneath, which is *Exclude* Android. The mind never started; what turned to face you was the bubble's panel. Fix: section 1's import settings, and the `.meta` check.
- **The bubble was blank.** Unity's built-in font is stripped from a build when no scene asset uses it, so the panels drew nothing. Fix: `Resources/TifaFont.ttf` (section 2); the panels fall back to the built-in font and then an OS font, and warn in the log when none is found.
- **A plate in front of my eyes in walk mode.** The avatar's face quad faced the camera (a Quad's front is -Z). Fix: turned round in `TifaVrPlayer.BuildAvatar`; its back face is culled, so your own face is invisible from inside.
- **I started inside her.** The Player and Tifa were both at (2, ·, 2). Fix: the Player at (5, 0, 8) (section 3).
- **Snap turn.** Smooth turn now, 90 degrees a second (`smoothTurn` on `TifaVrPlayer`; untick for snap).
- **`adb pull` said no such file.** The package name was the URP template's, not `com.DefaultCompany.Tifa` (section 4); and `adb logcat -d` after the run was empty, the buffer had turned over (section 7).
- **The text read only up close** (the second run). 30 mm letters at 3 m are half a degree in the eye. Fix: 44 mm, and the bubble scales with your distance (`scaleWithDistance`, natural at 2 m, up to four times); the wrist panel 18 mm on a 0.4 by 0.34 m panel.
- **She paced between the stove and the ball** (the second run, two thousand ticks). Her body is a metre wide and the NavMesh keeps it 0.5 m from everything, so she never came within the mind's 0.8 m of a thing's centre: no touch, "find out for myself" never settled, and desire brought her back to each thing when its leave-be time was up. Fix: the body tells the mind its reach (`body.reach` on the wire: the agent's radius plus `touchRange`), and the mind touches from there. The other half of the pacing is phase 1 itself: without eyes her world is the two things with a `TifaEntity` within 9 m, and no doorways, so there is nowhere else to want; the eyes (phase 2) bring the rooms.
- **Nothing to hear.** Phase 1 had no voice on the headset; section 10 now.

## 10. Her voice on the headset (phase 3's voice half, 2 November)

She speaks through sherpa-onnx's offline text to speech, on the headset, no network, with her Piper voice (`vits-piper-en_US-lessac-medium`: the lessac voice `tifa_voice` uses on the PC, exported for sherpa-onnx; Piper itself does not build for Android). `TifaVoice.cs` on the Tifa object takes everything she says (the reply's `speak`, once per utterance), makes the sound on a worker thread (about a second a sentence on the Quest 3) and plays it from her mouth in 3D; a shout (`loud`) cuts in over whatever she was saying, faster and at full volume; the rest queue up in order. The thought bubble still shows the words.

What goes in the project (done once; the user's project has it):

1. From sherpa-onnx's GitHub releases, `sherpa-onnx-v1.13.7-android.tar.bz2` (43 MB): out of its `jniLibs/arm64-v8a/`, copy **`libsherpa-onnx-c-api.so`** and **`libonnxruntime.so`** into `Assets/Plugins/Android/arm64-v8a/` next to `libtifa_native.so`, and give each the same import settings (Any Platform unticked, Include Platforms Android only, CPU ARM64; section 1). The JNI and C++ libraries in the archive are not needed. (`tar -xjf` works in a Windows command prompt; so does `curl -L -o`.)
2. From the same releases, under the `tts-models` tag, `vits-piper-en_US-lessac-medium.tar.bz2` (67 MB). Make a folder with `en_US-lessac-medium.onnx`, `en_US-lessac-medium.onnx.json`, `tokens.txt` and `espeak-ng-data/` holding only the English part (`phontab`, `phonindex`, `phondata`, `phondata-manifest`, `intonations`, `en_dict`, and the `lang/` and `voices/` folders; the other hundred `*_dict` files are other languages). Zip that folder's contents (the files at the zip's root, not inside a folder: `tar -a -c -f tifa-voice.zip -C voice en_US-lessac-medium.onnx en_US-lessac-medium.onnx.json tokens.txt espeak-ng-data`) and put the zip at **`Assets/StreamingAssets/tifa-voice.zip`** (59 MB). The app unpacks it into its own storage (`.../files/tifa-voice/`) the first time it runs, a few seconds, and again only when the zip's size changes.
3. On Tifa: Add Component **TifaVoice**. Threads 2, Speed 1, Loud Speed 1.15, Volume 0.85, Mouth Height 1.5, Spatial ticked, Min Distance 1.5, Max Distance 30. Its Status field says what it is doing (`unpacking the voice`, `loading the voice`, `ready (22050 Hz)`, or `no voice: ...` with the reason).
4. The build grows by about 85 MB. In the logcat: `Tifa: the voice is unpacked to ...` (first run), `Tifa: her voice is ready (sherpa-onnx, en_US-lessac-medium.onnx, 22050 Hz)`, then `Tifa says (640 ms to make, 2.1 s): Visitor, stop! The hot silver box is dangerous.` for each line, with how long it took to make.

For Play mode in the Editor: the release's `sherpa-onnx-v1.13.7-win-x64-shared-MD-Release-lib.tar.bz2` holds `sherpa-onnx-c-api.dll` and `onnxruntime.dll`; put them in `Assets/Plugins/x86_64/` (Editor and Standalone Windows x86_64 ticked, not Android) and the same script speaks on the PC. Without them it logs `no voice library` once and stays quiet.

Another voice: any `vits-piper-*` model from the sherpa-onnx `tts-models` releases works the same way (the same three names in the zip; set Model File on the component if the `.onnx` has another name). A `low` model is faster and rougher.

## 11. Her eyes on the headset (phase 2, 3 November)

Her eyes run inside the app, as the mind does: `libtifa_eyes_native.so`, the `tifa_eyes` program without its socket (`include/tifa/eyes_c_api.h`; `TifaEyesNative.cs` is its C# side). `TifaEyes` renders her camera, casts the depth and heat rays and builds the same header line as before; the library reads the same bytes and answers the same line the program would. The mind is unchanged. OpenCV comes from its Android SDK, linked into the library (about 13 MB in the app once Unity strips it; the file in `build-android` is 55 MB with its symbols).

What goes in the project (done once; your project has it):

1. **OpenCV's Android SDK.** From OpenCV's releases on GitHub, `opencv-4.12.0-android-sdk.zip` (314 MB; SHA-256 `fd7f2332331b4eb8b67e55137281cfb16823c9399d90deb9cfa3476783b99e35`, as the release page gives it). Unzip it somewhere, for example `C:\opencv-android` (`tar -xf opencv-4.12.0-android-sdk.zip` in a command prompt), and before `build-android.bat` (section 1) add:

   ```
   set OPENCV_ANDROID=C:\opencv-android\OpenCV-android-sdk
   ```

   The script then builds `build-android\libtifa_eyes_native.so` beside the mind and copies both into `Assets\Plugins\Android\arm64-v8a\`. Without `OPENCV_ANDROID` only the mind is built, as before.
2. **Its import settings**, as the mind's (section 1): Any Platform unticked, Include Platforms Android only, CPU ARM64; the `.meta` says `Android:` `enabled: 1` and `Any:` `enabled: 0`.
3. **The scripts**: `TifaEyesNative.cs` (new), `TifaEyes.cs` and `TifaClient.cs` (changed) into `Assets/Tifa/`.
4. **The face models**: make the folder `Assets/StreamingAssets/tifa-faces/` and put in it `face_detection_yunet_2023mar.onnx` and `face_recognition_sface_2021dec.onnx` (the `models` folder the `tifa_eyes` program uses; 39 MB together). On the headset they are copied out of the app into its storage once a build (OpenCV reads a file; a second or two the first time). Without them she sees no faces, as the program without `--models`.
5. **On Tifa**: tick **TifaEyes** (unticked in phase 1). **In Process** ticked (the default; unticked, it talks to the `tifa_eyes` program at Host:Port as before), Face Models Folder `tifa-faces`, Gallery File `tifa-faces.json` (the faces she learns, kept in the app's storage next to her memory). The rest as it was: the camera on her head is made at the start, 640 by 480 colour, 160 by 120 depth and heat, 90 degrees across.

For Play mode in the Editor: `build-windows.bat` with `OpenCV_DIR` and `TIFA_UNITY_PROJECT` set copies `tifa_eyes_native.dll` and OpenCV's `opencv_world4120.dll` into `Assets\Plugins\x86_64\` after the eyes' tests, beside `tifa_native.dll`; give both the same import settings as `tifa_native.dll` (Editor x86_64 Windows and Standalone Windows x86_64, not Android). Copy the DLLs before their `.meta` files: a `.meta` that lands first is deleted by Unity as an orphan. Without the DLLs, `TifaEyes` tries the `tifa_eyes` program at Host:Port, and without that, `TifaClient` sends the `TifaEntity` list and says so.

The logcat of a good start, after the mind's lines:

```
tifa_eyes: faces on (YuNet finds them, SFace tells them apart)
tifa_eyes: no faces known yet (cannot read .../files/tifa-faces.json); they will be kept in .../files/tifa-faces.json
Tifa eyes: inside the app (tifa_eyes 16.1 (Tifa on the Quest, phase 2: her eyes on the headset))
Tifa eyes: frame 1: 2 sightings, 0 corners, 0 doorways; the eyes 0.9 ms, the whole look 355.1 ms; brightness 132 of 255
Tifa eyes: frame 2: ...
```

(those numbers are the Editor's). The first build after the copy also says `Tifa eyes: the face models are copied to .../files/tifa-faces (NNN ms, once a build)`. Every 300 frames (a minute) a `frame N` line says how many sightings, corners and doorways the frame had, the eyes' own time, the whole look's (the head's turn, the render, the read back, the rays and the eyes), and the picture's mean brightness: 0 would mean the camera drew nothing. `Tifa eyes: the tifa_eyes_native library is not loaded: DllNotFoundException ...` means step 2's settings; `no face models (...)` means step 4.

What the first headset runs found (3 November), and the fix for each:

- **A box that became forty things.** A greyish pink box read pink from one side and grey from the other, even up close, and each visit's closer look made a new thing of it (48 new records in 17 minutes, about 40 of them that box). Fix, in the eyes: a colour word that changes when the line between grey and a colour moves a little is doubtful, sent below "seen clearly"; she knows the thing by its place, shape, size and warmth. The next run (26 minutes): 14 new records in all, none of them that box.
- **Unity's "Unsupported Input Handling on Android" question** waits behind the Build Profiles window, and the build sits there until it is answered: **Ignore** (section 4), with "Don't ask again for this session" ticked.
- **The look's cost.** The eyes take 0.3 to 24 ms a frame on the Quest 3 (most often under 10); the whole look (the head's turn, the render and its read back, 19,200 depth rays, the eyes) 10 to 38 ms, on Unity's main thread, five times a second: the headset showed 67 of 72 frames a second on average over 27 minutes (`adb logcat -s VrApi` prints it each second). Smooth enough to watch her; taking the look off the main thread is the next step for it.
- **You are "someone" from the corner of her eye.** Without your face in focus she cannot tell who you are (the body's hints give the face tag only in focus), so she may make a "someone (person)" of you; looked at, you are the Visitor again.

## 12. The building (Quest 4, 3 November)

The user's bigger world, in place of the two rooms: a basement, the lobby, floors 2 to 5 and the roof, made by code when the scene starts, from a seed (the same seed, the same building). Each story is 40 by 24 m, a grid of 4 m cells grown into seven rooms of odd shapes (L, T, Z) with doorways, alcoves and pillars, and a stair core with switchback flights at the north side; about 290 things by room (the lobby's hall keeps the twins, the hot and the cool big silver boxes, the red ball and the noise box), 15 people walking rounds of their floors, now and then a noise at a thing near her. The mind that goes with it knows rooms that are not plain boxes, the perimeter rule, the exploring rule and floors (`tifa-quest-4-notes.md`).

What goes in the project (done once; your project has it):

1. **The library**, rebuilt (`build-android.bat`, section 1): the mind changed.
2. **The scripts**: `TifaBuilding.cs` and `TifaWalker.cs` (new), `TifaClient.cs` and `TifaEyes.cs` (changed) into `Assets/Tifa/`; `Editor/TifaBuildingSetup.cs` (new) into `Assets/Tifa/Editor/`. The building needs the AI Navigation package (`NavMeshSurface`), which the two-room scene's NavMesh already brought.
3. **Tifa > Make the building scene**: copies `Assets/Scenes/SampleScene.unity` to `Assets/Scenes/TifaBuilding.unity`, takes the two rooms' walls, floor and things out of the copy, adds the Building (`TifaBuilding`), sets Tifa's body for it (she works out her rooms herself: `sendPlace` off; the building's extent), and puts the new scene first in the build list (the two-room scene kept, unticked). The two-room scene itself is not changed. Then File > Save Project, so the build list is written.
4. **On the Building**: Seed 4, Story Height 3.5, Stories 5, Basement and Roof ticked, Stairs Open ticked (her body sends her floor and takes her up and down; unticked, the stairs are left out of the NavMesh and she stays on her floor), Start Level 0 (the lobby), People Per Floor 2, Noise Every Seconds 150, Fresh Memory Once ticked (her first run in the building moves `tifa-memory.json` aside as `tifa-memory-before-building.json` and leaves `tifa-building-1.txt` beside it, so it happens once). Base Material: a URP Lit material, so its shader is in the build.

The logcat of a good start:

```
Tifa building: 7 levels, 42 rooms, 297 things, 15 people, 497 colliders; NavMesh in 154 ms; built in 630 ms; stairs open to her
```

Then the mind's lines as before. In her journal: `room 1 is no plain box: it goes round a corner by (24, 12)` (a room she leaves by its doorways only), `part of room 1 is out of sight round there, by (14, 12): more to see, when I get to it` (the perimeter rule), `go and learn the next room` (the exploring rule), and once a floor is done, `go up the stairs and learn the floor above` and `up the stairs, to the floor above (my body's floor 1): a floor I have not been on`.

Her memory fresh by hand (as on 3 November for the floors): stop the app, rename her memory beside itself, start it again.

```
adb shell am force-stop com.UnityTechnologies.com.unity.template.urpblank
adb shell mv /sdcard/Android/data/com.UnityTechnologies.com.unity.template.urpblank/files/tifa-memory.json /sdcard/Android/data/com.UnityTechnologies.com.unity.template.urpblank/files/tifa-memory-before-floors.json
adb shell monkey -p com.UnityTechnologies.com.unity.template.urpblank -c android.intent.category.LAUNCHER 1
```

The journal (`tifa-journal.txt`) is added to, not replaced, so it keeps both lives.

What the headset runs found (3 November), and the fix for each:

- **"I am somewhere else" 243 times** (`Tifa-q4.apk`, the old mind in the building): the old mind took every corner of an L-shaped hall for a new room, 11 rooms of hers for the lobby's 8, and 1,629 "not where I expected it". Fix, in the mind: rooms that are not plain boxes, doorways crossed by her whole way, rooms known by their things (`Tifa-q5b.apk`: about 8 rooms, next to no "somewhere else").
- **People from other floors were "not where I expected"**: the body's hints matched things of any floor by their x and z, so a person upstairs gave a name to a blob downstairs. Fix: the hints and names from her floor only (`TifaEyes.cs`), and her memory fresh once.
- **The basement was a fall**: the fall check took any height a metre below where she started. Fix: a fall is a drop since the last tick.
- **Round things had no collider** (every build since `Tifa-q4.apk`; the logcat said `Can't add component because class 'SphereCollider' doesn't exist!` 36 times): `CreatePrimitive(PrimitiveType.Sphere)` adds its collider by the class's name only, and the build strips `SphereCollider` when no scene uses it (the building scene has no spheres in it until it runs). Her eyes' rays and the NavMesh went through the red ball, the vases, the flasks, the balls and the pigeons, so she never saw them. Fix: `TifaBuilding` adds the collider by its type, which keeps the class in the build (`Tifa-q7.apk`). Two lines of `Can't add component because class 'MeshCollider' doesn't exist!` are left: the lawn's plane and your avatar's face, whose colliders are taken off at once anyway.
- **She never found the stairs** (`Tifa-q5b.apk` to `Tifa-q7.apk`): in two lives her memory held nothing north of the middle of the lobby, where the stair core is. The stairs post stood in the landing's far corner, half a metre from two walls, and her eyes never reported it. Fix: the post in the middle of the landing, in line with the core's doorway, where the text world's stairs stand (22.7, 22.5), left out of the NavMesh (`Tifa-q8.apk`). Not fixed yet: her eyes most likely do not read the core's doorway (0.4 m of wall past it, then a corner), so she takes the core for part of the room in front of it; the same may hide other doorways of the building (the roadmap's open list).

## 13. Her ears on the headset (Quest 5, 3 November)

She hears you through the headset's own microphone, with nothing on the PC: Vosk's Android build with the small English model inside the app (`libtifa_ears_native.so`, the `tifa_ears` program's wire without the socket, `include/tifa/ears_c_api.h`), the same grammar, name rules and calibration table as the program. Your words are yours: as a person in her world (A), said by your body, so she sees who spoke; as a ghost, a voice from where your head is, with nobody there to see, and she goes to look. While she speaks, what the microphone hears is let go as her own voice (and for 0.6 s after), but a stop that is not in her own words.

What goes in the project (done once; your project has it):

1. **Vosk for Android**: `vosk-android-0.3.45.zip` from Vosk's GitHub releases (`alphacep/vosk-api`, v0.3.45), unzipped (`vosk_api.h` and a folder per ABI). The handoff's PC copy is `Downloads\tifa-quest-2\vosk-android\` (only `vosk_api.h` and `arm64-v8a\libvosk.so`).
2. **The library**: `build-android.bat` with `set VOSK_ANDROID=<that folder>` (the PC's `build-quest.bat` sets it) builds `libtifa_ears_native.so` and copies it and Vosk's `libvosk.so` into `Assets/Plugins/Android/arm64-v8a/`. Each needs the import settings of the mind's library (Android only, CPU ARM64): written into their `.meta` files from the eyes' library's, with new GUIDs, on 3 November.
3. **The model**: `Assets/StreamingAssets/tifa-ears.zip` holding the model folder's files at its root (`am/`, `conf/`, `graph/`, `ivector/`, `README`, and `tifa-ears-calibration.json` if you made one): `vosk-model-small-en-us-0.15`, 41 MB zipped. It is unpacked into the app's storage (`files/tifa-ears/`) the first time; a zip of another size replaces it.
4. **The scripts**: `TifaEars.cs` (changed), `TifaEarsNative.cs` (new), `TifaClient.cs`, `TifaVoice.cs`, `TifaVrPlayer.cs`, `TifaVrPanel.cs` (changed) into `Assets/Tifa/`.
5. **On Tifa**: tick `TifaEars` (Source Auto: the headset's microphone on Android, the `tifa_ears` program over TCP in the Editor; Microphone Rate 16000; Let Go Her Own Voice ticked; Check ticked). Its Status says what it is doing.
6. The build grows by about 44 MB.

The logcat of a good start (filter it: with the microphone open the audio system's own lines run to about 17 MB a minute):

```
adb logcat -v time Unity:V VrApi:I AndroidRuntime:E DEBUG:V *:S
Tifa ears: inside the app (tifa_ears 16.1 (Tifa on the Quest 5: her ears on the headset))
Tifa ears: the model is unpacked to /storage/emulated/0/Android/data/<package>/files/tifa-ears
Tifa ears: tifa_ears: listening with Vosk over .../tifa-ears, her words checked against the whole language
Tifa ears: tifa_ears: confidence calibrated by .../tifa-ears/tifa-ears-calibration.json (6 recordings, 1 points)
Tifa ears: asking for the microphone (allow it in the headset)
Tifa ears: listening to the headset's microphone (Android audio input, 16000 Hz; her own voice let go)
Visitor says to Tifa: "tifa follow me" (92% sure)
Tifa ears: tifa_ears: her own voice, let go: "yes come here" (72% sure, while she said "Did you say "come here"?")
```

The first start asks for the microphone in the headset: allow it. **If she hears nothing**, the headset's own microphone switch may be off (quick settings: the microphone icon; or the privacy settings' microphone access). Android then hands every app silence, with no error: `adb shell dumpsys audio` shows her recording `silenced:true` and `mic mute ... from system=true`, and `adb shell dumpsys sensor_privacy` shows the microphone's toggle on (`state_type=1`). Switching it on lets her hear at once, with no restart. Since the build after `Tifa-q9.apk`, `TifaEars` logs "the microphone gives only silence" every half minute while it does, and shows it on the phrase board's page.

**The phrase board** (the wrist panel's "say" page, X once from the journal): 14 lines she understands ("Tifa, come here", "Follow me", "Stop", "Wait", "Careful, that is hot", "It is safe", "Help", "Thank you", "How are you?", "What do you see?", "Who am I?", "I am your owner", "Yes", "No"); the right trigger the next, the right grip the one before, Y says it as you. The page shows her ears' status and what they heard last.

What the first headset run found (`Tifa-q9.apk`, 3 November, 08:08 to 08:22), and what came of it:

- **The headset's microphone was switched off** (above): she heard nothing until you switched it on.
- **She hears and answers**: 12 phrases in four minutes from the microphone and the board ("tifa come here" 46% sure: she asked back; "tifa follow me" 92%; "how are you"; "i am your owner": "I will need to know you a little better first."; "what do you see": "I see the sixth cool big silver box and the silver figure #112.").
- **Your answers over the end of her question were let go as her own voice** ("yes come here" while she asked "Did you say "come here"?", and "yes" twice while she asked whether a box was safe to touch), so her asking back failed. Open (the roadmap's Quest 5 items).
- **As a ghost you are a voice from nobody**: "heard "follow me" ... and nobody I can see there: I go and look who it was", then she lets it go; said near Jo, it is taken as Jo's. Be a person (A) to talk to her.
- **12 NullReferenceExceptions at each start** (`TifaEars.Update` before the microphone's first sound): harmless; fixed for the next build.
- **The floor signs read mirrored** ("LOBBY" backwards from the hall): `TifaBuilding.Sign` turned them half round; fixed for the next build.
- The frame rate with her ears listening: 63 of 72 a second, as before them.

## 14. Her memory in chunks, thinking, the focus stack, exploring (Quest 6, 3 November)

`Tifa-q11.apk` (built on the PC, installed when the user says) carries the Quest 6 mind (`libtifa_native.so`), the eyes that read a doorway beside a corner (`libtifa_eyes_native.so`), the ears with the new questions in their grammar (`libtifa_ears_native.so`), and the phrase board's new lines (`TifaVrPanel.cs`). What to look for:

1. At start, the logcat's `her store: /storage/emulated/0/Android/data/<package>/files/tifa-memory-store (on this device's disk: ...)`; the state page's `memory:` line (all whole in RAM until she has been two floors from something).
2. The stair core's doorway read: through it "a room I have not been in", then the stairs post seen, and once her floor is done `go up the stairs and learn the floor above`. In the earlier runs her eyes never read it.
3. `wanting to explore: NN%` on the state page, rising while nothing new turns up; "nothing new for a while: I want to see more of this place" in the journal.
4. On the wrist panel's say page: "Where is Jo?" and the others. Her answer as last seen ("I last saw Jo in room 3 on the ground floor (the floor below), about 2 minutes ago, ..."), and in the journal "... asked where Jo is", "think about Jo", "what I found: ...", "told ...; back to ...".
5. Two floors up from where she learned things, the state page's `on disk (floors 0)`, and `adb shell ls -l .../files/tifa-memory-store` shows `floor-0.json`.

## 15. The exploring rule as the user wrote it, the eyes' depth the judge, the lawn and the bubble (Quest 7, 5 November)

What the q11 run showed (`runs\logcat-q11-run1.txt`): she stayed in the same area checking the same things over and over. Counted over 3,403 ticks: 138 "X is not where I expected it" (her eyes report 1 to 5 sightings a frame in a room of 35 things, and her view model took everything in front of her as visible, so most of what she called missing was never visible), 118 "check on something familiar", 76 careful checks of the same big box, 9 "a room I have not been in" through a doorway into a room she knew (the hall's edges held the whole lobby), and the green lawn showing through the lobby's stair opening into the basement.

`Tifa-q12.apk` (built on the PC 5 November 06:38, 197,584,036 bytes, MD5 1B23D8194FD5FDE80CDDAECF0634896D; installed when the user says) carries the Quest 7 mind (`libtifa_native.so`: its version line says "Tifa on the Quest 7"), the same eyes and ears as the q11, and three script changes: `TifaBuilding.cs` (the lawn is four strips outside the walls, none under the building), `TifaThoughtBubble.cs` (the bubble's bottom edge 2.15 m over her feet, just over her head; three lines, the newest nearest her head; the top never above the story's ceiling less a hand, so it reads from beside her, not from the floor above; the fields are `bottomOverFeet`, `linesShown`, `ceilingClearance`, renamed so a scene saved with the old values takes the new ones), `TifaClient.cs` (`FeetY` public). What to look for:

1. No green through the lobby floor's stair opening; the lawn outside the walls as before.
2. The bubble just over her head, three lines, readable standing beside her; under the ceiling on every floor.
3. In the journal, far fewer "X is not where I expected it" (none of a thing standing where the depth stops), and none of "check on something familiar" for a thing that has never moved; instead "go and look at X up close" for each thing of the room she has only seen from afar, then "go back to room N through the doorway: more to see there" / "go back to room N: a thing there I have not looked at up close" / "its doorway to a room I have not learned", and once the floor has no lead left, the stairs. The state page's rooms line has "something there my eyes made nothing of N ticks".
4. If she cannot get somewhere: "going round X gets me nowhere: no way round it from here, and I leave Y be a while", "two tries to get a close look at X came to nothing: I let it be", "I have set out to see about X three times and not got there: I let it be": each once, then on to something else.
5. "X is well inside room N's four walls: it is there, not here" when a side room's thing was filed in the hall first.
6. A "check on something familiar" can still come for a thing she has seen move, and the twins count: a sighting of one twin where the other was is the other moved, by her lights. Nothing should be checked that has stood still since she first saw it.
7. Known from the text world, not fixed (the roadmap's open list): the hall that goes round corners can take a side room for one of its parts when she crosses its doorway with her eyes on a thing, so a thing of that side room is filed "in the hall" and found "well inside room N's four walls" later, or never if the side room's walls are not all seen.

## 16. The baseboard rule: the walls read standing on the floor, the room seen through before the way back (Quest 8, 7 November)

What the q12 run showed (`runs\logcat-q12-run1.txt`, a newborn Tifa, 8,756 ticks): the Quest 7 rule held (no checks of still things, 46 looks up close), but her eyes read the twins and the big boxes as walls (`kWall` was 1.6 m, the cubes are 1.6 m, and the head aimed at the floor runs a near thing off the top of the view), so their faces made doorways out in the middle of the hall (about ten lines hugging the boxes' faces, one of them crossed 40 times) and corners pointing at her: 11 rooms named for the hall and its neighbours, 89 records for 25 things, 157 "not where I expected it"; and from every real side room the want to find someone took her straight back to the hall, where everyone stands. The user's direction (`MIDWAY-QUEST-8.md`): the baseboard.

`Tifa-q13.apk` (built on the PC 7 November; `C:\dev\Unity\Tifa\Tifa-q13.apk`; installed when the user says) carries the Quest 8 mind (`libtifa_native.so`, version line "Tifa on the Quest 8"), the Quest 8 eyes (`libtifa_eyes_native.so`: `kWall` 2.3 m, a run of unknown height a wall only when long or filling the view, and the wall runs with what ends each on the reply), the same ears, and two script changes: `TifaEyes.cs` (`walls` copied to the observation; the frame line counts them) and `TifaBuilding.cs` (the layout of every level logged at `Awake`). What to look for:

1. At the start of the logcat, the "Tifa building: layout ..." lines: each level's rooms with their cells and bounds, each doorway with its wall and the rooms it joins, the stubs and pillars. Keep them with the run: her rooms and doorways in the journal are checked against them.
2. "Tifa eyes: frame N: ... K walls": wall runs most frames she faces a wall. No "into the next room by the doorway at (x, y)" in the middle of the hall (the box faces); if the eyes still make one, "a doorway reported at (x, y) stands well inside room 1's walls: not a doorway (something standing in the room)", once per spot.
3. In the hall: "a stretch of room 1's west wall, from (x, y) to (x, y), I have not seen yet: more to see, when I get to it" and "go and see the stretch of this room's wall I have not seen" after the look round, "I am by that stretch ..." / "I have seen that stretch ..." as she goes, "the wall behind the cool big silver box is out of my sight: I will see it when I look at ... up close" for the boxes against the walls, "room 1's wall goes on past (x, y)" at the stubs' ends; then "I have followed room 1's walls all the way round: nothing of its walls is left unseen" and "room 1 is seen through: its walls all round and its N things looked at up close" before the first "go and learn the next room, through the doorway" (the hall is big: this takes a while, and the people in the hall take her eyes meanwhile).
4. In a side room: the look round, its things looked at up close, its wall stretches seen, "room N's east wall has 2 doorways: the one I came in by and 1 more to explore" where a wall has two, "room N is seen through ...", and only then "go back to room 1 through the doorway I came in by: more to see there" (or "go and learn the next room" if the side room has a doorway of its own to a room not been in). No "go and find X, in case they need anything" from a room with a thing not looked at or a stretch not seen.
5. Far fewer rooms of hers (the state page's rooms line; `tifa-memory.json`'s rooms with their `walls`), and fewer "not where I expected it" with them.
6. Known from the text world, not fixed (the roadmap's open list): a careful approach is dropped when the thing goes out of view behind a person (a wall stretch or a look somewhere new takes the tick, and the approach comes back a step later); a doorway crossed from a room where it is not yet linked still makes a new room, so a big floor still gets duplicate rooms, fewer than before.

## 17. Follow through: the stairs to the landing, the walk kept, her rounds when bored (Quest 9, 10 November)

What the q13 run showed (`runs\logcat-q13-run1.txt`, a newborn Tifa, 7 November, two app sessions of 3,251 and 359 ticks): she took the stairs (floors 1, 2 and 3 in the first session) and explored floor 1 well, but stood on the stairs after each climb. The body says she is on the next floor when her feet are 2.5 m up a 3.5 m story (going down, 1 m below the top), partway up the second flight; the climb was done right there (or ran out of its 60 ticks first: chosen at t=1389, the floor changed at t=1457, "nothing worth doing right now: waiting" at t=1450), and from the flight her eyes see nothing of the floor ("room 7 is seen through: its walls as far as I can see them and its 0 things looked at up close"), so she waited there 36 seconds until a noise moved her. Also: a "go and see what it is" given up 26 ticks after setting out, the thing out of view on the way; a walk to a thing never taken up again after look-ups on the way; 40 waits, many with her curiosity at 0.64 to 1.00. The user's direction (`MIDWAY-QUEST-9.md`): be bold, follow through, check it out, then the room and the unexplored first, then, bored, go round what she knows to see what changed.

`Tifa-q14b.apk` (built on the PC 10 November at 05:10, `C:\dev\Unity\Tifa\Tifa-q14b.apk`, after `Tifa-q14.apk` of 05:04 with one more fix; installed at 05:10 and started fresh at 05:21, the q13 run's memory set aside as `tifa-memory-before-q14.json`) carries the Quest 9 mind (`libtifa_native.so`, version line "Tifa on the Quest 9: follow through, the stairs to the landing, the walk kept through a look-up, her rounds when bored"), the Quest 8 eyes and ears, and one script change: `TifaClient.cs` (a walk on her floor goes to that floor's surface, not to the height her feet are at, so the walk off the stairs to the landing goes to the right landing going down as well). What to look for:

1. On the stairs: "up the stairs, to the floor above (my body's floor N)" partway up, and a few seconds later "at the top of the stairs: off them, onto floor N" (going down, "at the foot of the stairs"), with no "nothing worth doing right now" in between: she walks the rest of the flight to the landing, then looks round the stair core and goes out by its doorway.
2. On the way to a thing: "chose: look up X (...): look it up before I try it, on the way (going to Y)" and then on to Y, not a new choice; a "go and see what it is" kept when the thing goes out of her view on the way, and the look when she gets there.
3. Fewer "nothing worth doing right now: waiting (curiosity 0.6 or more)": with a lead left she goes to it; with nothing unexplored left, her rounds.
4. Her rounds, only once nothing unexplored is on offer: "chose: go to X (...): go and see whether X is as I left it", the thing she has not seen for longest first, then "X is as I left it" (or "X is not where I expected it", as before).
5. Taken to another floor with a goal on the one she left (carried, or the body's own way): "what I was doing (...) is on the floor I left: I leave it there".
   On the next floor by the stairs with no climb under way (the body's own way up, as "go and find Jo" took her on 9 November): the same walk off the flight to the landing, and "at the top of the stairs".
6. Known from the text world, not fixed (the roadmap's open list): following through on "go and see what it is" means she handles an unknown hot box sooner (in the danger room's ball case she is burned early in more lives, warier after it, and sees the ball coming at Jo later); the way to the dock round a feared thing, with someone hurt going in and out of view, can take 120 ticks by turns (in one tower life of the text world she never comes to the stair core for it).

## 18. The art, and the body that turns to where she walks (Quest 10, 10 and 11 November)

Every thing, every person and Tifa are drawn in code in the style of the user's MegaVRMan project (`TifaShapes.cs`, `TifaArt.cs`, `TifaLook.cs`, the two toon shaders); her eyes' camera renders without the ink and the drawn faces; every thing keeps its collider. `Tifa > Check the art` (or `-executeMethod TifaArtCheck.Run`, or a file `art-check-request.txt` in the project folder) builds all 102 kinds and writes `art-check.txt`; `TifaQuestBuild.BuildFromCommandLine -tifaApk NAME` builds an APK in batch mode.

What to look for at start, in the log: "Tifa art: her own look, 2.03 m tall", "Tifa art: N of N things stand on the floor under them (within 1 cm)", five seconds in "Tifa art: N of N bodies (the people and Tifa) have their feet on the floor under them (within 2 cm)", and after 30 s and 600 s of walking how much of the time her body faced where she walked (`TifaLook.FacingReport`; 91% within 30 degrees in the q17 run).

## 19. Interesting or noted for later, her eyes at rest, the Input System (Quest 11, 12 November)

`Tifa-q18.apk` (built on the PC 12 November 01:42, installed 01:53 and started fresh; `Tifa-q18-both.apk` is the same build with the old input setting, the fallback if the controllers do not respond).

1. The project's Active Input Handling is "Input System Package (New)" (`ProjectSettings.asset`, `activeInputHandler: 1`; the file from before is beside it as `ProjectSettings.asset.before-input-system`). The controllers are read through `UnityEngine.XR.InputDevices` (`TifaVrRig.ReadControllers`); the editor's keyboard stand-in (WASD the left stick, the arrows the right, Tab A, Q B, E X, R Y) through `UnityEngine.InputSystem.Keyboard`.
2. Her head: `TifaEyes.headRest` (0.7). In the log every 200 looks at a new spot: "Tifa eyes: of her last 200 looks at a new spot her head turned for N; for the other M the focus moved and the head stayed". The q18 run's first 21 minutes: 1,004 turns for 2,200 looks.
3. Her journal: "X is unlike anything I have looked at up close: interesting, a look up close when I can"; "X looks like Y, which I have looked at up close: not interesting now, noted for later"; "nothing like X has been looked at up close after all: a look at it now"; "X matters now: interesting after all"; "stairs up to a floor I have not seen: that interests me more than the rest of this floor. Once this room is done, up I go" (or "this floor first, then the floor above"); "go up to NAME: someone I have not met up close"; "two tries to get up to NAME came to nothing: I let them be"; "nothing unexplored is left on the floors I know: now for the things I noted for later".
4. Two copies of adb on the PC stop each other's server (Unity's console says "Multiple ADB server instances found"): while the editor is open use Unity's own, `Editor\Data\PlaybackEngines\AndroidPlayer\SDK\platform-tools\adb.exe`.
5. The editor's Play mode runs the Windows libraries in `Assets\Plugins\x86_64`, which are of 2 and 3 November: an older mind than the headset's. Nothing copies the Windows build into the project yet.
6. Known, to watch: people her eyes cannot name are "someone", a new record each time, and with people first she goes up to each.

## 20. Her hand reaches what she touches; who she is born as (Quest 12, 12 November)

`Tifa-q19.apk` (built on the PC 12 November 05:24, installed 07:20 and started fresh) and `Tifa-q20.apk` (built 07:42, installed 07:43 and started fresh: the same, with the controllers back; item 7).

1. **Who she is born as** is set on the Tifa object's `TifaClient` in the building scene, in the Inspector: "Mbti Type" (`E85 S85 T85 P85` now: letters by hand, each with how far toward it, 0 to 100; plain `ESTP` is every letter at 100; empty is rolled from "Seed"), "Belief" (`religion` now; one the worldview names: religion, physics, atheism, agnosticism; empty is rolled) and "Lifestyle" (`stoic` now; one the worldview names: stoic, hacker, activist, grunge; set by hand she keeps it, where a life she chose herself may be looked at again in her sleep; empty is her own choice). All three hold for a newborn only: a Tifa woken from her memory keeps who she was, so set her memory aside to see a change (section 7 has the commands). With the editor closed, `Downloads\tifa-quest-2\from-claude\q19b\set-her-type.ps1 -Type "..." -Belief ... -Lifestyle ...` writes the three into `Assets\Scenes\TifaBuilding.unity` (the scene from before is kept as `TifaBuilding.unity.before-q19` beside the project).
2. **Her hand reaches a thing's nearest face**, not its middle (`TifaClient.GapTo`, by the thing's colliders, level). Before, a touch was measured from her middle to the thing's middle: a 1.6 m cube's middle is 0.8 m and her own radius from the nearest spot she can stand on, further than her reach (her radius and "Touch Range", 1.3 m), so no touch of the twins or the big boxes landed. The first time a face is reached whose middle is out of reach the log says so ("Tifa: her hand reached the face of ..."); the first 40 reaches of a run that meet nothing are in the log too ("Tifa: her hand met nothing: ..."), with the distances.
3. In her journal, when a reach still meets nothing three times: "my hand does not reach X from here: I leave it be for a while", and the second time "twice now my hand has not reached X: I let it be".
4. The art check (`art-check.txt`) has seven cases of the reach beside the turn's eight and the rest's ten.
5. To read a run from its logcat: `Downloads\tifa-quest-2\tools\pc\read-run.py <the Unity lines> summary <the logcat>` (where her ticks went, her head, the frame rate), `touches` (reaches that met nothing), `shapes`, `grep`, `count`, `every`, `range`; `read-memory.py <tifa-memory.json> rooms` lists her rooms as she knows them.
6. Known, to watch: on the lobby floor she knew the hall as seven rooms laid over one another (the q18 run); see the roadmap.
7. **If the controllers do nothing in the app** (they work in the headset's own menus): look at the project's OpenXR features first, not at the input setting. The headset hands an app controller data only for the interaction profiles the build asked for, and those are the ticks of section 4 (Meta Quest Support, and the Oculus Touch, Quest Touch Plus and Quest Touch Pro controller profiles), kept in `Assets\XR\Settings\OpenXR Package Settings.asset` (`m_enabled: 1` under each one's name). On 10 November at 22:15 that file was rewritten with every feature off (the PC had locked itself and Unity was closed by its window; what wrote it is not known), and q16, q16b, q17, q18 and q19 all went out with no controllers. How to tell from a run's log: the app's own start-up report says "Features requested to be enabled: (4)" and "Action Sets (3): questtouchpluscontroller, questprotouchcontroller, oculustouchcontroller" when all is well, and "(0)" and "Action Sets: No action sets registered" when not; from q20 the app also says "Tifa VR: the controllers report (...)" once they do, or after ten seconds "Tifa VR: no controller has reported in the first 10 s".
8. **The build checks it now.** `TifaQuestBuild` looks at those four features before every build, switches on any that are off (and saves the settings), writes what it found as the second line of `build-result.txt` ("OpenXR for the headset: 4 of 4 features on (...)", with "switched on now, they were off: ..." if it had to), and refuses to build if one cannot be switched on. The check by itself: the menu `Tifa > Check the headset's OpenXR features`, or with the editor closed `Unity.exe -batchmode -quit -projectPath C:\dev\Unity\Tifa -buildTarget Android -executeMethod TifaQuestBuild.CheckOpenXrFromCommandLine -logFile openxr-check.log` (it writes `openxr-check.txt` beside `Assets`; add `-tifaNoSwitch` to look without changing anything).

## 21. Her body sense; her hand must get there, and she leans in (Quest 13, 12 November)

**`Tifa-q21.apk`** (built 12 November 17:42, 195,969,159 bytes, MD5 C37142C74C1B6DF66CC2A8DB1643CDF7; OpenXR 4 of 4 features on), installed 17:43 on the user's word as a new Tifa (her q20 life is set aside on the headset as `*-before-q21` and is on the PC as `runs\*-q20-run*`). The four scripts compiled at the first try (`tools\pc\cs-check.ps1`: 23 files, 0 errors), and the art check's 17 cases of her arm are as worked out. **The user, 17:54, with the headset on: "ok, i see she touches things now, two thumbs up".**

1. **Her arm is her figure's own.** `TifaClient.ReachFor` works on the measures the art gives her (`TifaArt.BuildBody`): her hips at half her height, her shoulders at 0.78 of it, an arm 0.385 of it to the fingertips. Upright her hand gets about 0.71 m out at shoulder height for a figure of 1.7 m; leaning 35 degrees about the hips, about 0.99 m (her figure in the building is 2.03 m tall: about 0.84 m upright); for a low thing her knees let her hips down (as far as 0.4 of her height by default, so the floor is within her hand). A touch lands only if her hand gets to the thing's surface with the lean the mind asked for. In Quest 12 a touch landed when the surface was within her "Touch Range" of her feet, at any height.
2. **On the Tifa object's `TifaClient`**, in the Inspector: "Feels Body" (on: the body sense is sent and the arm above is used; off: the Quest 12 body, to compare), "Body Height" (0: the drawn figure's), "Max Lean Degrees" (35), "Max Stoop" (0: 0.4 of her height), "Hand Radius" (0.06), "Body Faults" (names of parts that do not answer, to try: `arm`).
3. **What the body tells the mind each tick** (`body.limbs`, `bridge/PROTOCOL.md`): where her hand is and how far out the last reach got, her arm, her lean, how much further a full lean would put her hand toward what she looks at, her balance (1 less 0.4 for a full lean and 0.1 for a full bend of the knees; 0.3 pushed, 0.2 fallen), her motors' effort, and the faults set above. `body.reach` is how far out her hand gets upright toward what she looks at (a thing on a shelf over her head: next to nothing). Her eyes say each thing's `nearest`.
4. **What to look for in the headset.** She walks up to arm's length of a thing's face, not into it. Her figure leans from the hips, bends her knees for a low thing, and her right hand's fingertips go to the spot (`TifaLook.AimArm`). In the log: "Tifa: her hand met X, ... (her arm ... stretched, leaning ..., her knees down ...)" and "her hand met nothing: ...". In her journal: "this is close enough to X: it is within my reach", "my hand got 0.65 out and met nothing: X is further off than it looked. I lean in", "... I step closer", and, out of options, "my hand does not reach X from as close as I can get, even leaning in: I leave it be for a while".
5. The art check (`art-check.txt`) has 17 cases of her arm ("Her own arm": 8 of `ReachFor`, 4 of `ReachOut`, 5 of `AimArm`) beside the rest.
6. Known before the first run: her eye camera stays over her feet when her drawn head leans (so leaning in does not change what she sees); the left arm is never used; the elbow always bends downward.
7. **The first minutes in the log** (`C:\dev\Unity\Tifa\logcat-q21-run1.txt`, 17:43 to 17:46, her ticks 0 to 865, the headset lying unworn): nine touches landed, three of them with her knees a little bent ("her hand met post box (lobby), 0.75 m off (her arm 1.00 stretched, leaning 0.00, her knees down 0.06 m, her hand 0.75 m out and 1.15 m up)"); one reach met nothing and she put it right: "her hand met nothing: twin (lobby) is 0.91 m off (her arm 1.00 stretched, leaning 0.00, ...)", "my hand got 0.84 out and met nothing: the second big blue box is further off than it looked. I lean in", "her hand met twin (lobby), 0.74 m off (her arm 0.70 stretched, leaning 0.46, ...)", "learned: touch the second big blue box, leaning in -> reward +0.40". No exception. The frame rate 60 to 65 of 72, as in q20's log (64.5 against 64.3 on average).

## 22. Touch as a sense, with a push (Quest 14, 12 November)

**Where it stands (12 November, 22:25): compiled, checked, built, and on the headset as `Tifa-q22.apk` since 22:11, a new Tifa.** The scripts went to the PC as `from-claude\q22a` and, with two names changed, `q22b` (five of them: `TifaClient.cs`, `TifaEntity.cs`, `TifaBuilding.cs`, `Editor\TifaArtCheck.cs` and a new one, `TifaTouch.cs`). The C# check found two names already taken: `TifaClient.pushes` (the times her body was moved by something else) and the art check's `Kind`; the new ones are `handPushes`, `handPushesGave`, `handPushesRefused` and `HowItMoves`. Then 0 errors and 49 warnings (48 before; the one more is `Intent.press`, a field the JSON reader fills, like the other 26 of its kind). The art check in batch mode: every part as it should be, the push 27 of 27. `Tifa-q22.apk`: 195,989,459 bytes, MD5 DAA91DA2A4B348FDD9D7607EA9364324, 0 errors, 8 warnings, OpenXR 4 of 4 features on. What the headset showed in her first fifteen minutes is in items 10 and 11.

1. **Her hand feels.** A robot's touch is a force sensor at its wrist (or its arm's motor currents) and its hand's travel from its joints: how hard a thing pushes back, how far it gave. No skin: hardness, texture and wetness are not here. `TifaTouch.cs` is the stand-in for the touch reader and for the body's guarded press; its rules are the text world's (`sim/world.cpp`), so what is measured there holds here.
2. **Every thing has a mass** (`TifaEntity`: Mass, Grip, Rolls, Rocks, Fixed In Place, under "Under a hand"). `TifaBuilding.MakeThing` weighs each thing: its bulk times a density by its shape (a box 90, an upright 70, a flat thing 80, a round one 45 kg a cubic metre of bulk) times 0.4 to 2.5 from a number of its own (`TifaTouch.Hash01`: nothing is drawn from the building's dice, so the building is the one it was), so that two crates need not weigh alike. A round thing, or a trolley, rolls. An upright 1.6 times as tall as it is wide rocks. A boiler, a water tank, a fuse box, an air unit, a washing machine, a dryer, a sink, a stove, a fridge, a planter, a server rack, a post box, a machine, her dock and the stairs are fixed. A mass set by hand in the Inspector stands. A thing somebody put in a scene by hand is weighed when she first pushes it, from its colliders.
3. **The act `push`** (`TifaClient`, beside `touch`): her hand goes out as for a touch (the same arm, lean and knees); on the thing's surface the body presses up to the `press` the mind asked for (0.3 of all her arm can give the first time, 0.7 the second) and stops as soon as the thing has given Give Stop (0.05 m). What it takes: a rolling thing next to nothing; a thing that rocks what tips it at the height her hand meets it; anything else what slides it (Grip times its weight), and never if something is close behind it (`SomethingBehind`: a wall, another thing). A person is refused and counted (`handPushesRefused`).
4. **A thing that gives really moves** (`TifaNudge`, added to it while it moves): it slides 5 cm and stays; it tips about the foot of its far edge and comes back; or it rolls on Roll On (0.9 m), slowing, turning as it goes if it is round, and stops against whatever is in its way (a person: it stops, nobody is hurt, and the log says "rolled up against"). It keeps its collider all the while, so her eyes see it where it is. It stays where it ends up: the scene gets messier as she lives.
5. **What the body tells the mind** (`body.felt`, `bridge/PROTOCOL.md`), in the one observation after a reach: contact; for a push the force (through `TifaTouch.Read`, with the dirt), how far the thing gave, how far it came back, whether it went on, and `weight` with a confidence (0.9 of a thing that gave, 0.6 of one that did not, less the wobble); for a touch a brush (0.02) and no quality. A thing that did not give pushes her back: her balance falls by 0.4 of the force for that observation.
6. **On the Tifa object's `TifaClient`**, in the Inspector under "Her hand feels, and can push": Feels Touch (on; off: the Quest 13 body, to compare: she touches and never pushes), Push Most (100 N: all her arm can give), Give Stop (0.05), Roll On (0.9), and the dirt: Force Noise (0.05: the reader's force wobbles by a twentieth), Force Off (0: try 0.1, a sensor that reads too high), Weak Arm (1: try 0.7, a worn motor).
7. **What to look for in the headset.** After she touches a new thing she puts her hand on it again and presses. A ball rolls away from her and stops; a chair or a small box slides a hand's breadth; a lamp or a plant tips and comes back; a desk, the twins, a fridge stay. In the log: "Tifa: her hand pushed ball (lobby): it rolls on (she pressed up to 0.30 of what her arm has, it took 0.00; 1.3 kg, ...)". In her journal: "chose: push the small red ball gently", "I expect ... to go on from my hand: things like it did", "my hand on ...: it gave at once and went on from my hand: it rolls", "that surprised me: I expected ...", "I keep my hands off ...: Jo is at it", "a look the way ... would go, before I push it", "it does not give to all I will put into it: too heavy for me to move, or fixed where it is".
8. The art check (`art-check.txt`) has 27 cases of the push ("Her hand's push": a thing's own number, what things weigh and which roll, rock or are fixed, what a push takes, the guarded press, the reader and its dice); the numbers wanted were worked out apart, from the same formulas.
9. Known before the first run: a push is the body's own small model, not Unity's physics solver (the building's things are colliders with no rigid body); the floor map (the NavMesh) is not made again when a thing has moved, as it is not when she moves a thing aside (her feet may pass through a ball that has rolled, and round the spot it left); her figure's reach for a push is the touch's (no pressing motion of its own yet).
10. **The first fifteen minutes in the log** (`C:\dev\Unity\Tifa\logcat-q22-run1.txt`, recorded filtered with `adb logcat -v time Unity:V VrApi:I AndroidRuntime:E DEBUG:V *:S`, about 1 MB; 22:11 to 22:27, her ticks 0 to 4,322): "a new Tifa is born", the version line of Quest 14, 297 things and 15 people dressed, "Features requested to be enabled: (4)", "Action Sets (3)", both controllers reported, no exception. Her hand pushed eleven times, seven things; three times a thing tipped and came back, eight times it stayed. The body's lines: "her hand pushed coat stand (lobby): it tips and comes back (she pressed up to 0.30 of what her arm has, it took 0.20; 14.6 kg, her hand 0.58 m out and 1.59 m up, leaning 0.00)"; "her hand pushed twin (lobby): it stays (she pressed up to 0.70 of what her arm has, it took 10.42; 236.1 kg, ...)"; "her hand pushed post box (lobby): it stays (she pressed up to 0.30 of what her arm has, it took more than she has: it is fixed; 23.8 kg, ...)". Her own: "my hand on the second orange figure: it tipped under my hand and came back: it would go over if I pushed further (it took 0.19 of what my arm has: not hard to move, sure 0.83)"; "I expect the third green figure to stay where it is: things like it did (sure 0.38)" and then "that surprised me: I expected the third green figure to stay where it is, and it tipped and came back". Not pushed, by her rules: the hot big silver box (it burned her at her 39th tick), her dock, and two things she was still wary of. Nothing rolled or slid yet. Frames: 63.1 a second of 72 on average (q21's whole run: 63.0 over 5,398 seconds). The app paused at 22:27:00 and closed; her journal and memory of these minutes are in `runs\tifa-journal-q22-run.txt` and `tifa-memory-q22-run.json` (54 records, 12 touched, 7 pushed, each with what her hand learned of it).
11. **Found in those minutes, not fixed: a thing under her feet.** The floor map is a `NavMeshSurface` built from the colliders under `Structure`, and the things are among them, so anything lower than the agent's step height is a bump she can walk onto: a mat, and a 0.4 m box too. Over a thing the map's height is rounded up: her feet (`FeetY`, from the agent) stand 0.15 m above its top (0.55 m over the floor on a 0.4 m box, 0.21 m on a 0.06 m mat; 0.05 m on the plain floor). `Extent` measures a thing from `FeetY`, so the top of a thing she stands on is at -0.15 m, and `ReachFor` needs her knees right down and a lean of 0.9 to get her hand there: "her hand met mat (lobby), 0.00 m off (her arm 1.00 stretched, leaning 0.90, her knees down 0.81 m, her hand 0.00 m out and -0.15 m up)", after three reaches that met nothing. The push after it began its lean again at 0.31, met nothing four times, and she left the mat be ("my hand does not reach the yellow flat thing, leaning in from as close as I can get: I leave it be for a while"): the mind keeps the lean that got her hand there only when the hand was out from her (`limbs_.hand_out > 0` where a reach that landed is kept, `src/mind.cpp`), and here it was 0.00. The same with a 0.4 m box she had walked onto (five reaches for one touch). It was so in q21 too. Proposed, on the user's word: measure a thing's height from what she stands on (a ray down from her, not the agent's height); keep things other than flat ones out of the floor map (a `NavMeshModifier` that marks them not walkable, or carving obstacles that follow a thing that has moved); a thing she stands on does not give to her push; and the mind keeps the lean of a reach that landed at 0.00 m out.
12. `tools/pc/scan-logcat.py <recording> [--pushes]` says a recording in a few lines: the frame rate by process, errors and exceptions, and her hand's touches and pushes by what the thing did. Old recordings and build logs are deleted once read (the brief, rule 12).

## 23. Her head up, a noise from where it came, hold to speak; a thing under her feet (Quest 15, 13 November)

**Where it stands (13 November, 16:15): compiled on the PC (the C# check 0 errors; the art check's every group passes), on the headset as `Tifa-q23.apk` (15:02, the user in it) and, with the floor map put right, `Tifa-q24d.apk` (15:56).** Seven scripts changed (`TifaEyes.cs`, `TifaClient.cs`, `TifaEars.cs`, `TifaVrPanel.cs`, `TifaVrRig.cs`, `TifaBuilding.cs`, `Editor\TifaArtCheck.cs`) and `Editor\TifaQuestBuild.cs` (item 13); none is new. What the q23 run showed: her head 18 degrees below level on average and more than 25 below for 18% of the ticks; the trigger down 5 times, 21 s of the microphone heard; no noise "from where I cannot tell"; "did you hear that" 3 times in a quarter of an hour.

The user's words of 13 November, to the chat's first question: "I have noticed she is looking down most of the time, and just asking if pat said something. If noise is not giving her a sense of direction from where it came from, it should. Also, to speak to her, I not only have the mic on, but need to hold a button on the controller and then a lil popup that says speak on it pops up and i can speak and it will be noise in the sim while i hold it down, when it is not being pressed all my noise into the mic does not happen in the sim." And of the thing under her feet (section 22, item 11): "yeah, i would do those 4 things as well".

1. **Her head up** (`TifaEyes`, under "The head": Head Up, on). Until now her eye camera, 1.9 m up, was aimed at what she looks at 0.4 m above the floor, always: 20 degrees down at four metres, 37 at two, 56 at one, and her drawn head follows the camera. Half her ticks go to looking around and a quarter to walking up to something, nearly all of it within four metres, and a spot she had walked to she looked at between her feet. Now her head has a resting tilt (Rest Tilt, 10 degrees below level: the room, the people in it and the floor from 1.8 m on are in the picture) and leaves it only as far as the look needs:
   * a spot on the floor: the floor there stays in the picture (the mind takes a spot it looks at to be in view);
   * a thing: the floor at its nearest part stays in the picture, a tick ahead of her walk (her eyes measure how far a thing is by its foot, and a thing cut off by the picture's edge is not seen whole);
   * a person: their face, and nothing lower (a person cut off at the knees is still that person to her).
   The head tilts down when that point comes within 15% of the bottom of the picture (Keep Low 0.85 of the half view below the middle) and then puts it at 0.6 (Put Low); it comes back up once it is 8 degrees off what the look needs (Tilt Slack). Across, it rests as since Quest 11. So: 10 degrees down for anything further than 2.2 m, 21 at two metres, 30 at a metre and a half, and 35 to 44 at arm's length from a thing (it was 54 to 60). Untick Head Up for the head of Quest 14.
2. **What is left of looking down, said plainly.** At arm's length from a thing her head still tilts some 40 degrees: her picture is 74 degrees high, and her eyes need the thing's foot in it. Two ways further, both the user's to say: a taller picture for her eye camera (the real camera decides), or a drawn head that takes only part of the camera's tilt, as a person's eyes take the rest.
3. **In the log**, every 200 looks at a new spot: "Tifa eyes: of her last 200 looks at a new spot her head turned for N; ... ; over those T ticks her head was D degrees below level on average and more than 25 below for P% of them (it rests 10 below level)". In the Inspector: Head Tilt, Head Tilt Mean.
4. **A noise from where it came** (`TifaClient`, under "Where your voice comes from": Ear Wobble, 8 degrees). The headset's microphone is yours; your words have come from where you are since Quest 5, but what the ears heard that was not words went to her as "a noise, from where I cannot tell" (one microphone has no direction). Each was something unexpected, and with Pat the authority in the lobby each became "Pat, did you hear that? Should I go and see?": ten times in the seven minutes of 13 November. Now such a noise comes from where you are, as her two microphones would give it: degrees off straight ahead, to her left or right, off by a few degrees on dice of their own, and folded to the front, since a pair of microphones cannot tell front from back (the mind looks one way, then the other: iteration 14's rule). From another floor it is not heard, as your words are not. In the log, the first twenty: "Tifa: a noise from where you are: 40 degrees to her left; her ears say 44 to her left, ahead or behind". Ear Wobble below 0: as before.
5. **Hold to speak** (`TifaEars`, under "Hold to speak": Hold To Speak, on; Talk Button, the right trigger; Release Tail, 0.25 s). The microphone is heard only while the talk button is held, and for a quarter of a second after, so a last word is not cut off. With the button up the ears are fed silence: nothing of your room reaches her world, their clock runs on, and a phrase under way is ended and handed over. Until a controller has reported (both asleep) the microphone stays open, and the log says so, so that nobody is left unable to speak to her. In the Editor without a headset the space bar is the talk button. Untick Hold To Speak for the open microphone of Quest 5 to 14.
6. **The "Speak" sign** (`TifaVrPanel`, under "The "Speak" sign"): a small sign that says "Speak", on your head (0.6 m ahead, a little below where you look), up for as long as the microphone is heard. On the phrase board's page the right grip now chooses the next line (round and round), the trigger being left to talking; the page and the help page say how to speak.
7. **Her soles** (`TifaClient.SolesY`). The floor map carries her a few centimetres over the floor and, over a mat or a rug, 15 cm over its top, so the top of a thing she stood on counted as below her own feet. Her reach is now measured from what she really stands on: a ray down from her, the same as her drawn figure has used since Quest 10 (`TifaArt.FloorUnder`). A mat under her feet is touched upright, her knees down 0.74 m.
8. **Things in her floor map** (`TifaBuilding`, under "Her floor map and the things": Things In Floor Map, Obstacles; Thing Margin, 0.25 m; Remake After Move, 0.1 m). The map's step is 0.75 m, so everything lower was floor to it: she walked onto mats, and onto boxes, chairs, tables, parcels and the coffee machine. Now a thing no taller than the step, other than a flat one (a mat, a rug), is a hole in the map: its own collider is left out of the map and a box where it stands is marked not walkable (a `NavMeshModifierVolume`). The map keeps her body's half metre clear of whatever is not walkable, of such a box as of a wall, so the box is smaller than the thing by that half metre less Thing Margin, and the hole comes out as the thing and about 0.25 m round it (measured on the headset: 0.21 m on average over the 177 low things, 0.48 at most). The map marks the cells of its grid (0.17 m) whose middle lies in the box, so a small thing's box is never narrower than a cell and a half, or the grid misses it. A thing taller than the step is in the map as it always was. **How it got there, plainly**: q23 marked the things themselves not walkable, which with the half metre round each closed off 9 of 43 rooms (all of floor 4 among them); q24's boxes of the thing's size and 0.25 m closed off 10, and its safety net put all 177 back as bumps (the map of q22); q24b shrank the boxes (no room lost, but most small things got no hole at all: the map ran through them); q24d is right for 176 of 177 (one bin, turned 45 degrees, missed the grid), and the source and q25 for all. The safety net stays (`MendTheFloorMap`): the map is first made as before Quest 15, every low thing a bump, to know which rooms cannot be walked to whatever the things are; then with the holes; and where a room more is lost, the low things about it are left as bumps and the log says which. And twice a second the building looks whether a thing has come to rest 0.1 m or more from where the map has it (a push slides it or rolls it on); then the map is made again in the background, so the hole is where the thing is and the spot it left is floor again. In the log: "Tifa building: the floor map has 177 low things as holes (the thing and about 0.25 m round it); no room is lost to them", "Tifa building: ball (lobby) has moved: the floor map is being made again", "the floor map is made again (N ms, in the background; K so far)". Things In Floor Map, Bumps: as before Quest 15.
9. **The floor map's check**, two seconds after the start: "Tifa building: the floor map (things other than flat ones are obstacles: 177 low ones holes the size of the thing, 0 left as bumps): 41 of 43 rooms can be walked to from her dock (not: security office (lobby), studio (floor 5)); 279 of 290 things can be walked up to within her reach (not: ...); N things other than flat ones can be walked onto or into; the map keeps A to B m from the 177 low things that are holes (C on average)". Read it after every start. **Two rooms nothing gets to, older than Quest 15 and found by this check**: the security office in the lobby (its only doorway opens off a dead-end cell of the hall, and the twins stand side by side in that cell's mouth: 1.14 m to pass at either corner, which the map's grid rounds shut for her body of a metre) and the studio on floor 5 (a lamp stands 1.3 m inside its only doorway, in line with it: 1.22 m on either side). The eleven things she cannot walk up to are the things of those two rooms. For each such room the log says at the start where the way from her dock ends and what stands there: "Tifa building: the security office (lobby) cannot be walked to from her dock whatever the low things are (so before Quest 15 too). Its cells: ...; Its doorway to the hall at (16.0, 13.7): in it map, the way ends at (16.0, 11.3); ... (the things within 2.5 m of where that way ends: twin (lobby) at (14.8, 10.0) 1.6 by 1.6, 1.6 tall, 0.6 m off; ...)". Nothing is moved: the twins are the user's, and moving a thing is the user's to say. Before a build, in batch mode with the editor closed: `-executeMethod TifaArtCheck.FloorMapInBatch` writes `floor-map.txt`, the building made once with the things as bumps and once as obstacles.
10. **A thing she stands on does not give to her push** (`TifaClient.StandsOn`: a thing no taller than 0.25 m with her feet within it): "Tifa: her hand pushed mat (lobby): it stays (she stands on it) (..., it took more than she has: her own weight is on it; ...)". The text world's rule too.
11. **In the mind** (`src/mind.cpp`): where her hand met a thing is kept, with the lean that got it there, also when her hand met it 0.00 m out. On the headset this is what lost the push after the touch of the mat she stood on. And that word of her hand is what tells her a thing is under her feet (her eyes cannot see what she stands on): **she steps off a thing before she pushes it** (Claude's reading, built while the user was away: a rule to take out or change). In her journal: "chose: look around over by (14, 18) (wonder and chance; score +0.32): step off the yellow flat thing: I stand on it, and I would push it from beside it", then "chose: push the yellow flat thing gently", "my hand on the yellow flat thing: it gave, and stayed where I pushed it". Without it, a mat she stood on when she pushed it went into her memory as too heavy to move.
12. The art check (`art-check.txt`) has 17 cases of her head's tilt, 10 of her ears' side and 6 of a thing under her feet; the last come out as the q22 run's own lines did (no contact at a lean of 0.69, contact at 0.9 with her knees down 0.81 m and her hand 0.15 m below her feet).
13. **Building with the editor open** (`Editor/TifaQuestBuild.cs`). The open editor looks every second for three files in the project folder: `refresh-request.txt` (it reads the changed scripts in and compiles them; an editor that is not in front does not do that by itself), `build-request.txt` (the APK's name: it builds, and writes `build-result.txt`), `run-request.txt` (a class and a method, such as `TifaArtCheck.Run`: only a static method without arguments of a class whose name begins with Tifa; it writes `run-result.txt`). A build asked of an editor that has not compiled a changed script fails in three seconds ("script class layout is incompatible between the editor and the player"): refresh first, and wait until `Library\ScriptAssemblies\Assembly-CSharp.dll` is new. Two editors open at once write to the same `Editor.log`, so that log cannot say which of them compiled.

## 24. Names, kinds and the study in her sleep (Quest 16, 13 November)

**Where it stands (13 November, 16:15): compiled on the PC at the first go (the C# check 0 errors; the art check's 12 picture cases as they should be), built as `Tifa-q25.apk` (196,173,263 bytes, MD5 026E8ED601D361F8A9290F5B75F94EE4) and installed; not yet run with the user in the headset.** Three scripts change (`TifaEyes.cs`, `TifaClient.cs`, `Editor\TifaArtCheck.cs`); none is new; `TifaBuilding.cs` goes with them for Quest 15's last floor-map fix. **To read in the first run's log**: the version ("tifa 16.1 (Tifa on the Quest 16: names, kinds and the study in her sleep)"); "Tifa eyes: kept picture 1 this run, 0001_....png (W by H pixels of the frame)"; "Tifa's eyes keep no picture of the X: ..."; at her first sleep "Tifa sends picture ... to the reader" and the bridge's "the reader takes her picture ...: N pages"; in her journal the names; and the floor map's line with "0 things other than flat ones can be walked onto or into".

The user's design of 12 November and choices of 13 November are in the repo's roadmap and README ("Tifa on the Quest 16"). What the headset's side of it is:

1. **Her eyes keep pictures** (`TifaEyes`, under "Pictures": Keep Pictures, on). When the mind wishes for a picture (its first close look at a thing: within 2.5 m, in focus), `TifaClient.TakePicture` finds the thing she looks at and `TifaEyes.KeepPicture` cuts the part of her eye camera's frame that the thing covers, with a margin of 0.15 of its box (Picture Margin), and saves it as a PNG in the app's own folder: `Application.persistentDataPath/tifa-pictures/NNNN_the-things-name.png` (on the headset: `/sdcard/Android/data/<the package>/files/tifa-pictures/`). The frame is her own view: no ink, no drawn faces. The file's name goes on the thing's sighting (`picture`), and her mind keeps it on the thing's record.
2. **Never a person, and never with a person in it**: no picture of a person, her dock or stairs; none of a thing that is not whole in her view; none while any person's box in the frame meets the picture's. The log says why for the first ten refusals ("Tifa's eyes keep no picture of the chair: a person is in the picture."); she wishes again at another look.
3. **The reader** is the mind's library itself for now (the bridge's stand-in, `bridge_core.cpp`): asleep on the dock she sends a picture's name (the act `study`; the log: "Tifa sends picture 0012_coat-stand.png to the reader"), and Study Ticks later (8) the stand-in answers with the pretend internet's pages about what the file's name says the picture shows. It cannot see. Its dirt is on `TifaClient` under "The study in her sleep": Reader Wrong 0.1 (its search finds the look-alike: a stove for a cabinet), Stray Page 0.25 (one page about the look-alike among the right ones). Reader Online, off: the house has no Wi-Fi, pictures are kept and wait. No Reader, on: nothing answers (for a real reader later).
4. **What you will see**: her thought bubble says "my eyes kept a picture of the red box, to study when I sleep" by day; on the dock "asleep, I send my picture of the red box to be studied (11 more wait)", "studied my picture of the red box: 3 of 3 sites call it a chair. I will call it the red chair: that is read, not tried or confirmed", and the pages; at waking "in my sleep I studied 14 of my pictures; none waits". From then on she speaks of the red chair.
5. **You can name a thing for her**: stand near it while she looks at it and say (holding the trigger) "that is a chair". Her ears' grammar has "that is a ..." for each of the 67 kinds, and "what is that". Your word stands over what she read; she answers "A chair. I will remember that." Ask "what is that?" and she says what she calls it and on whose word.
6. **The pictures are real files**, kept between runs (the numbers go on from the highest in the folder): they are what the real reader, on the PC, will be given in the next phase. `adb pull` brings them over.
7. **The art check** (batch mode) gains 12 cases: the picture's box in the frame (`TifaEyes.PictureBox`) and its file name (`TifaEyes.PictureName`).

**Her hearing on the headset: the q25 run and `Tifa-q26.apk` (13 November, evening).** The user: "its like she cant hear me unless I am yelling when im like 10 feet away from her, i can speak normal when right up on her ... she keeps double checking a lot". In the five minutes recorded (the talk button down 17 times) her ears were 73 to 98% sure of every phrase and she never asked "Did you say ...?": it was not the confidence floor. Three things were, each with its line in the log:

1. "heard "come here" from over by (20, 14), where I last saw Ann, whom I cannot see from here: I take it to be Ann" (10 of 17 phrases) and "from nobody I can see, and found nobody there: I let it go" (2). She takes words as a person's when she sees that person where the voice came from, and gave herself three ticks to turn and look: 0.6 s here. Now `TifaClient` has **Who Spoke Seconds** (4; the option `who_spoke_ticks`, the seconds times Tick Rate; 0 leaves the mind's three). Wanted in the log: "heard "..." from over by (x, y): I look to see who", then "Visitor said ..." or "Visitor asked me ...".
2. "Tifa: a noise from where you are: ..." (14) and "Visitor, did you hear that? Should I go and see?" (about ten). A few things said in one hold of the button are one utterance to the recognizer, ended only at the pause, and each loud start was handed out as a noise 1.5 s after it. A pending noise now waits for 1.5 s of quiet too (the ears' library; no setting).
3. "Tifa ears: tifa_ears: her own voice, let go: "yes" (100% sure, while she said "Visitor, did you hear that? Should I go and see?")" (6: "yes" three times, "follow me", "come on"). `TifaEars.ByButton` is true while the microphone is behind the talk button, and the ears are then asked with `{"cmd":"heard","button":true}`: what is heard while she speaks is her own voice only if she is saying those very words. With the microphone open (no rig, or no controller has reported) it is as before.

The same run for Quest 16: the version string; no exception; 88 frames a second; "Tifa eyes: kept picture 1 this run, 0001_plant.png (163 by 273 pixels of the frame)" and `0002_ball.png`; no sleep on the dock in those minutes, so no study or name yet. The floor map's line still has "1 things other than flat ones can be walked onto or into (bin (basement))": the least box of a cell and a half did not change it; not understood yet.

## 25. Kinds of things (Quest 17, 16 November)

Nothing changes in Unity: no script, no setting, no file format the scripts read. The mind's library is new (`libtifa_native.so` from `build-quest.bat`). What to look for in the logcat after the first start with it: the version line `tifa 16.1 (Tifa on the Quest 17: kinds of things, and what is worth a second look)`; once, as her memory of before is taken up, `taking up a memory from before I knew kinds, I went over the things I know: N records were copies of a thing I already knew, by its kind and where it is (...)`; then `X: I know it, by its kind and where it is: the same thing, not a new one` where `new: #...` came before, far fewer `is not where I expected it`, and now and then `is one more ...: I have handled 3 of them`. Her memory file gains `"kinds"` and, on a merged copy's record, `"same_as"`; an older build cannot read the merged records back as things (keep the `*-before-q27` files). The kinds are sorted every tick (about a tenth more of the mind's time in the text world; the headset's frame rate is to be read from the first run).

## 26. The rooms of a big hall (Quest 18, 16 and 17 November)

Nothing changes in Unity: no script, no setting, no file format the scripts read. The mind's library is new (`libtifa_native.so` from `build-quest.bat`). What to look for in the logcat after the first start with it: the version line `tifa 16.1 (Tifa on the Quest 18: the rooms of a big hall)`; as her memory is taken up (not passed on to the log: read it from her save at tick 300), `taking up my memory, I went over the rooms I know: N rooms were a room I already knew, by the things in it (...)` (on the PC, her memory of 16 November evening: 10 rooms, 46 to 36); by day `this is room N again: I know it by X and Y where I left them; the room I took for new, room M, was it all along`; in her sleep `in my sleep I went over the rooms I know: ...`; fewer `a room I have not been in: I call it`, and `is not where I expected it` said once for a thing until she sees it again. Her memory file keeps its form: rooms merged are gone from `"rooms"`, and an older build reads it as it is (keep the `*-q27-run1` files in `runs\`).

## q31 (19 November 2026): her picture with her question, and her eyes' matcher

`Tifa-q31.apk` has the Quest 19 mind (her own questions to her advisor) and, on `TifaAdvisor`, two new settings: **Send Picture** (on: the model on the Pi sees, and the picture her eyes kept of a thing goes with her question; switch it off for a model that reads words only) and **Matcher Port** (8082: her eyes' matcher on the Pi, `tifa-eyes`; 0 for none). On `TifaClient` the Quest 19 settings: Understanding, Linger Seconds (60), Ask Wait Seconds (120), Wait Before Hand. The wrist panel's advisor lines say how many questions carried her picture and how many looks her eyes' matcher gave.

On the Pi: `tifa-llm` (llama-server with the vision model and its `--mmproj` file) at port 8080 and `tifa-eyes` at 8082, both with the same key, both started at boot. Away from home the router must forward both ports to the Pi.

`Tifa-q31b.apk` (the same day) is q31 with one fix in the app's scripts: her eyes' matcher is asked about a picture her eyes have just kept, as in q31, and now also about a picture from an earlier run when it goes with a question (in q31 the pictures she already had never got a look). Each picture is sent once a run.

## Not built yet (coming)

Hands that pick things up and throw them, and the expo scene (phase 4). After the Quest 9 (section 17, built: what the next headset run shows of following through), the Quest 8 (section 16, built: what the next headset run shows of the baseboard rule), the Quest 7 (section 15) and the Quest 6 (section 14, built): her own needs thought out the same way (the dock or someone to help on another floor, then the stairs), rooms as chunks inside a big floor, and whatever the headset shows of her exploring (`docs/roadmap-and-open-questions.md`). The city (a bounded cartoon city made by code, with charity's small acts) gave way to the building (section 12) for now.

## q32 (21 November 2026): Wikipedia in her sleep

`Tifa-q32.apk` has the mind of 21 November: asleep she looks up on Wikipedia the names she calls things by, and two stricter rules on her sources (her hand counts only for what tells kinds apart; a name two sources agree on is kept but doubtful when one study disagrees). New settings: on `TifaAdvisor`, **Look Up Wikipedia** (on), **Wiki Fetch Seconds** (20) and **Wiki Read Seconds** (240); on `TifaClient`, **Wikipedia In Sleep** (on) and **Wiki Wait Seconds** (300: how long she waits asleep for one name's article). The headset needs the internet for it, at home or away. Each article is kept in `tifa-wiki/` beside her memory, so a name is fetched once; her memory keeps the names she has read (`wiki_read`).

## q33 (21 November 2026, evening): five names a sleep, and a sleep of eight minutes

`Tifa-q33.apk` is q32 with four changes. Asleep she hands over up to five names a sleep for Wikipedia, one a tick, and the headset reads them one after another (in q32 she waited for each article, and a sleep was over before the first came back). Her charge on the dock is 0.035 a tick (the scene's `TifaClient`, Charge Rate; it was 0.5), so a sleep from the 16% she docks at lasts about 8 minutes, and the five articles are read while she sleeps (about 45 s each). A question of hers asked while the Pi reads an article waits for it, at most **Question Waits For Article** seconds (60, on `TifaAdvisor`), and she waits **Ask Wait Seconds** (now 180, was 120) for an answer. The article reading calls a fridge, a freezer or a sink safe to touch (it said careful). Her version line: `tifa 19.3 (T.I.F.A. q33, ...)`. What to look for in her journal: `asleep, I look up ... on Wikipedia` five times in a row near the start of a sleep; in `tifa-advice.txt`, `Wikipedia's "..." to the Pi, for her`, `Wikipedia read for her (...)` and, by day, `(it waits for the article on ..., being read)` then `her question (...) goes now`; `awake: fully charged` about 8 minutes after `asleep on the dock`.

## q34 (21 November 2026, late evening): her articles first while she sleeps

`Tifa-q34.apk` is q33 with three changes. Asleep, she asks her advisor nothing while the names she handed over to Wikipedia are out (**Articles First Asleep** on `TifaClient`, on; off: in turn, as on q33), so the Pi reads the five articles back to back at the start of her sleep and her questions in her sleep go after them; by day her questions go first as ever. **Question Waits For Article** on `TifaAdvisor` is 90 (it was 60) and **Ask Wait Seconds** on `TifaClient` 210 (it was 180); neither is in the scene file, so these defaults count. Her version line: `tifa 19.4 (T.I.F.A. q34, ...)`. What to look for: in her journal, `asleep, I look up ... on Wikipedia` five times, then no `asleep, I ask my advisor about ...` until the articles are in; in `tifa-advice.txt`, five `Wikipedia's "..." to the Pi, for her` and `Wikipedia read for her (...)` one after another near the start of a sleep, then `she asks (...)`; no `(it waits for the article on ..., being read)` in her sleep.

## q35 (22 November 2026): following until released, and calls from where she sees nobody

`Tifa-q35.apk` is q34c with Quest 20 in her mind (the README's section has it all) and two switches on `TifaClient`, both on
and not in the scene file: **Follow Until Released** (off: `no_follow_hold`, a "follow me" weighed with the rest, as on
q34) and **Answer Calls** (off: `no_calls_answered`, as on q34). Her version line: `tifa 20 (T.I.F.A. q35, ...)`. What
to look for in her journal: `I follow Visitor until they say stop or stay, or I lose them`, `Visitor is out of my sight: I
go where I last saw them`, `there is Visitor again: I keep up with them`, `I cannot see Visitor: I call to them`, `where I
expect Visitor, whom I am following and cannot see from here: I take it to be them`, `I stop following Visitor, as they
asked`, `I have lost Visitor: I let the follow go`; and for a call from across a room `someone is calling me; I go and see
who`, then `it was Visitor who called me`, not `did you hear that? Should I go and see?`. Her tick is a fifth of a second,
so 150 ticks are the 30 s of the user's rule, and 25 the 5 s before she calls out. She cannot follow anyone up or down the
stairs yet: another floor is losing them.

## q36 (23 November 2026): someone's need, answered by what she knows things are for

`Tifa-q36.apk` is q35b with Quest 21 in her mind (the README's section) and one switch more on `TifaClient`, on and not in
the scene file: **Answer Needs** (off: `no_needs_answered`, as on q35b). Her version line: `tifa 21 (T.I.F.A. q36, ...)`.
Try: "I need to sit down", "where can I wash my hands", "it is dark", "I am thirsty", "is there a bin", "where can I hang
my coat". What to look for in her journal: `Visitor needs something for sitting on`, then `there is a chair just here
(...): I go to it, to show Visitor` or `there is a chair in room 5 (...): I take Visitor there`, `Visitor has fallen behind:
I wait for them`, `Visitor has caught up: on we go`, `I show Visitor the ...`; after your "thank you", `... and the ... was
that for Visitor: I know it now`; after your "no", `Visitor did not want ...` and `then there is ...`; `I know of nothing
for what Visitor needs` when nothing she has read fits.

## q41 (25 November 2026): her weighted choice, her eyes' matcher in the headset, and a building that asks

`Tifa-q41.apk` (542,059,676 bytes, MD5 5F0EEFC9725AEEADE1E1C972437F765D, built 25 November 13:15 on the PC) is q40
with the user's four items of 23 November (the README's Quest 25). Her mind's library has one
new switch (her weighted choice); her advisor's library has her eyes' matcher in it; eight Unity scripts change, one
of them new (`TifaMatcher.cs`); the scene itself is not touched (every new setting is a field with its value in the
script, and the new components are added when the app starts).

**In the build that was not before:** `Assets/StreamingAssets/tifa-look/` with `vision_model.onnx` (345,060,583
bytes, the picture half of the Pi's CLIP model), `names.npy` (her 67 names' vectors, the Pi's `names-1bbd5a18643d.npy`),
`names.txt` and `model.txt` (a line a file: its name, its bytes, its MD5). The PC keeps them in
`Downloads\tifa-quest-2\models\tifa-look` (copied from the Pi's `~/tifa-vision`), and `go-q31w.ps1` puts them into
the project. So the APK is about 345 MB bigger than q40's, and the first start after an install copies the model out
of it once, to `<her files>/tifa-look/` (a few seconds; the next starts copy nothing unless `model.txt` has changed).

**The switches** (all on; untick to have q40's behaviour back):

| on what | the field | what it does |
| --- | --- | --- |
| `TifaClient` | Weighted Choice, Choice Warmth (1) | her dice at a decision (`"soft_choice"`, `"soft_warmth"`) |
| `TifaAdvisor` | Look In Headset | her eyes' matcher in her own head, the Pi's only while hers is not ready |
| `TifaBuilding` | People Ask | someone says a need to her every few minutes |

**What to look for in the log** (`adb logcat -s Unity`), in the order it comes:

* `Tifa: the mind runs in this app (tifa 25 (T.I.F.A. q41, 25 November 2026: ...; her weighted choice by dice of her
  own)` and `Tifa: her weighted choice is on: at a decision her dice are thrown over what is worth doing (her warmth:
  1.00 of the usual)`;
* `TifaAdvisor: tifa_advisor 1.1 (...; her eyes' matcher in her own head)`;
* the first start only: `Tifa matcher: 3 of the matcher's files copied to .../tifa-look (... ms, once a model)`;
* `Tifa matcher: her eyes' matcher is in her own head (ready, {"ready":true,"names":67,"runtime":"1.27.1","looks":0},
  opened in ... ms)`. If instead `Tifa matcher: her eyes' matcher is not in her head this run (...)`, the reason is in
  the brackets and she uses the Pi's matcher as before;
* her looks, in `tifa-advice.txt` and on the wrist panel's advisor line (`her eyes' matcher: 12 pictures, 12 looks (12
  in her own head)`): `her eyes' matcher, in her own head, on <picture>: {"name":"chair","sure":0.830,...,"ms":412.0}`.
  The `ms` is the time of one look on the headset: not measured before this build;
* `Tifa building: Zoe asks her: "I need a drink"`, then in her journal `Zoe needs something for a drink` and what she
  does about it, and `Tifa building: Zoe answers her: "thank you" (by them: cup (lobby))` or `"no" (by her: ...)`.

**What to look for in her journal** (`tifa-journal.txt`): `of 5 things worth doing my dice took <this> (19 in 100),
not what weighed most: <that> (52 in 100)` (about one decision in four when she is free, none while someone needs
her); needs heard, things shown, led to and brought (Quest 21 and 22: until now never once on the headset); shut doors
met and opened by their handle long after the first minute.

**In the headset:** the wrist board has six new phrases ("I need to sit down", "I need a drink", "It is dark", "Where
can I wash my hands?", "Where can I throw this away?", "I want to read"). Walking as a person you open a shut door by
walking up to it (it swings away from you); as a ghost you pass through, as before. About a third of the people shut
doors behind them now, so doors keep changing.

**If the frame rate suffers while she looks at things:** a look is two threads of the headset's processor for a part
of a second, on threads of their own. Untick Look In Headset (the Pi's matcher again), or set Threads on
`TifaMatcher` to 1.

Not in q41 (the user's to choose): nobody in the building puts a light out, and she does not put a light on for
herself in a dark room; her three picks of the morning of 25 November (her copies of one thing, people she cannot
reach, spots she gets nowhere toward) are next in the plan, untouched.

## q40 (24 November 2026, night): stairs that get her nowhere, and the stairs called the stairs

`Tifa-q40.apk` is q39 with two fixes from her q39 run (the README's section). The scene and every Unity script are
q39's; only her mind's library changes.

**The stairs loop of the q39 run** (5,032 ticks): from t=2792 to 4181 she chose `go down the stairs: back to the
ground floor (the floor below), to finish what I left there` 47 times, each walk ended 30 ticks later by `I am getting
nowhere toward the third grey figure: I leave it be a while`, and the stairs chosen again in the same tick, until she
was tired at 21%. Her body did not take her toward the stairs (no shut door or bump in her journal: the walk just got
her nowhere). A walk that gets her nowhere marked its spot as looked at, and the stairs' offer never reads that. Now
the stairs she was going to are let be a while, every record of them where they are: 100 ticks the first time (about
20 s), twice as long each time a walk to the stairs on that floor gets her nowhere again, 800 at most; getting off the
floor ends the count. Meanwhile she sees to the rest of the floor.

**The stairs called the stairs.** "The third grey figure" and "the grey figure #300" were her records of the stairs:
her eyes see the stairs' post as an upright grey thing, and a record was named by the word for its shape. Now a record
of the stairs is the stairs (`the grey stairs`; with her two records of one flight, `the first grey stairs` and `the
second grey stairs`).

Also in it (q39b, tests aside): her reflection lane's second job takes up no noted thing she knows by its kind (one
more brown box of four she had handled is not a lead).

Her version line: `tifa 24 (T.I.F.A. q40, ...; stairs that get her nowhere let be, and called the stairs)`.

What to look for in her journal: the stairs by name (`looking at the grey stairs, I recall: ...`, `chose: go down the
stairs ...` with `toss-up: the coin already chose the first grey stairs`); if a walk to them gets her nowhere, `I am
getting nowhere toward the first grey stairs: I leave it be a while` and another goal after it (not the stairs in the
same tick), and if it happens again on the floor, `I am getting nowhere toward ... again (2 times now from this floor):
I leave the stairs be a longer while`. `python3 tools/repeats.py` on the log gives the longest chain (q39's was 47
choices of the stairs in 1,389 ticks).

Not in q40 (from the q39 run, the user's to choose from): `I cannot get to Zoe from here: I leave it be for a while`
and Zoe chosen again at once, 21 times in 456 ticks (a person is not let be); after the stairs loop she went to charge
at 21% and never got to her dock (the body's own way, also by the stairs): she wound down at 8% and hibernated at 4%;
what kept her body from the stairs on that floor is not in her files (the recorder had stopped at t=2354).

## q39 (24 November 2026): a door filed by her eyes, and her reflection lane

`Tifa-q39.apk` is q38 with Quest 24 in her mind (the README's section). The scene and every Unity script but
`TifaClient.cs` are q38's. Two things are in it.

**The bug of the q38 run** (59 minutes 37 s on her own, 17,114 ticks, 47 cards, two sleeps): 207 journal lines of one
thing filed out of her room by its walls and in again by her eyes at every tick, nearly all of them doors (`the fifth
white table is well inside room 26's four walls: it is there, not here` 76 times in 84 s; `the brown flat thing is
beyond room 62's wall: it is in room 22, not here` a tick after she opened it). Her eyes' rule (Quest 22: a thing seen
clearly open or shut is the room's she sees it from) and the walls' rule (the size on record against the room's four
walls) disagreed about a door, and each undid the other's filing at every tick. Now the walls do not file a door out of
the room she sees it in, and a thing she knows again by its kind and place is filed where the walls put it, once. A
switch the walls put in the next room is still filed there, once: read through a doorway, the walls are right about it.

**Reflection Lane** on `TifaClient` (on; off: `Mind::set_reflection` not called, the q38 mind with the fix): thinking
beside what she does, a few small steps a tick (16 records or list entries at most), never holding her. In the q38 hour
493 of her 982 goals were looks around for their own sake, 65 runs of three or more held 45.0% of her awake ticks (the
longest 32 looks, 430 ticks), and of 115 things she put off "for when I am free" 87 were never looked into: not one
goal of hers was a thing from before. The lane's first job is the progress check:

* Four looks around one after another with nothing new (no new thing on record, no new room) and no other goal between:
  she is only looking around. A pass over what she put off begins, a few entries a tick: her list for when she is free
  (the nearest she can set out for on this floor, not only the first on the list), then the things she noted and never
  looked at up close (this room's first; one in another room goes on her list with the reason and is set out for the
  same way). What it finds is taken in at the start of a later tick and checked against what is true then. What she is
  to set out for has a pull of its own, and the choice stays hers: a look around chosen over it passes it over for a
  while.
* While someone is in serious need or something is wrong, a look around is not only a look around (it may find them),
  and the lane keeps out: nothing found, nothing taken up, no rest.
* With nothing left on this floor and something left on another, she wishes to go to that floor; with nothing left at
  all she rests: no look around for its own sake for 100 ticks (about 20 s), twice as long each time while nothing
  changes, 800 at most. Any other goal ends the rest.
* A thing she sets out for six times, each within 60 ticks of the last, without getting there, she leaves for later: it
  goes on her list with the reason and is let be for 300 ticks (twice as long each time it comes to this again). Not a
  person, her dock or the stairs: nothing the lane finds outranks care, a hard rule, a stop or her battery.
* One short line aloud when someone is within hearing, at most once a minute, and not while someone needs her.

Her version line: `tifa 24 (T.I.F.A. q39, ...; her reflection lane, a door filed by her eyes)`. The bridge's first lines
have `her reflection lane is on: a few small steps of thinking a tick, beside what she does`.

What to look for in her journal: `I am only looking around, and nothing here is new: time for what I put off, the
nearest first: ...` followed by `chose: ... go and see about ... from before` and, when she is there, `looked into ...
from before`; `... time for a look at ..., which I noted in ... and never looked at up close` (in another room: then
`go and see about ..., which I noted in ... and never looked at up close from before`); `... and nothing I put off is left on this floor: what is left is on ... . I go there when I
can`; `... and nothing I put off is left: I rest a while`; `I have set out for ... 6 times and not got there: this is
not working. I leave it for later`. Aloud, to whoever is near: `Nothing new here. I will go and see about something I
put off.`, `Nothing new here. I will have a look at ... .`, `Nothing new here. What I put off is on ... .`, `Nothing
new here, and nothing I put off is left. I will rest a while.`, `I keep trying to get to ... and cannot. I will leave it
for now.` What should be gone: a filing line of one door at every tick (`... is well inside room N's four walls: it is
there, not here`, `... is beyond room N's wall`). What should be rarer: long runs of `chose: look around ...` with
nothing between them. `tools/repeats.py logcat-q39-run1.txt` counts all of it from the recorded log (the q38 hour:
`tools/repeats.py logcat-q38-run1.txt`).

Not in q39 (the q38 run's other points, the user's to choose from): white doors taken for tables by their look; "the
dock is not where I expected it" 10 times; stuck 3 times and "cannot get any closer" 5; back through a doorway at once,
32 of 192; "nothing worth doing right now" 150 times; one card of 134.6 s from the Pi.

## q38 (24 November 2026): her advisor's slow lane, and her waits for your answer

`Tifa-q38.apk` is q37 with Quest 23 in her mind (the README's section). The user's q37 run (12 minutes, six cards of 50
to 98 s): "when she uses the advisor, she literally blanks out for a good minute before she listens to other commands".
Her mind ticked 4.8 times a second all through it and her advisor's requests were on a thread of their own, as since
q30; what can hold her is her mind's own design of Quest 19 (one question at a time, up to a minute of standing at a
thing for the answer), and what made her seem deaf in that run was her wait for an answer closing before her voice had
finished the question. Both are changed.

* **Slow Lane** on `TifaClient` (on; off: `no_lane`, the q37 mind) with **Lane Holds** (3): her questions queue in
  `TifaAdvisor` and the Pi answers them one after another while she goes on. She never stands at a thing for an answer
  (Linger Seconds and Wait Before Hand are not used with it), her first touch of a thing not yet answered about is a
  light one, and a thing that finds the lane full is asked about from memory when the lane is empty. The wrist panel's
  advisor line has the lane: `her lane: 2 out now (1 waiting), 5 waited their turn, 3 at most`.
* **Answer Seconds** and **Ask Back Seconds** on `TifaClient` (8 and 8): how long she waits for your answer to "is it
  safe to touch?" and to "Did you say ...?", counted from when her voice has finished the question (`TifaVoice.Busy`,
  the observation's `"speaking"`). They were about 6 and 5 s from the tick she decided to speak.

Her version line: `tifa 23 (T.I.F.A. q38, ...; her advisor's slow lane, her waits for an answer from when her voice ends)`.

What to look for in her journal: `what is ...? I ask my advisor` at one thing after another with no `I stay with ...
while my advisor answers` between them; `chose: touch ... lightly (...): a light touch first: my advisor's word on it is
still on its way`; `my advisor has 3 questions of mine already: ... stays mundane to me for now, and I will ask from
memory when it has time`; `while I go on, I ask my advisor about ..., which I know only by its look: from what I
remember of it`; and when a card comes, `said to Visitor: "I think the third white flat thing is a table. I still have
to research it."` (the thing by the name she had for it, wherever she is). In `tifa-advice.txt`: `(it waits its turn: 1
before it)`, `(2 more waiting)`, and `got no card ...: the lane moves on` when the Pi refused one. After "Visitor, is
... safe to touch?" your "yes it is safe" should be taken as about that thing (`Visitor says ... is safe`) even when she
was still saying the sentence before; `Visitor said "safe", but I do not know about what` should be rare now.

## q37 (24 November 2026): her hand that holds, doors and light switches

`Tifa-q37.apk` is q36 with Quest 22 in her mind (the README's section), built on the PC on 24 November (not installed:
the user said to build it and wait for him to reconnect the headset). The building has doors in half its doorways
(a third of them shut, brown or white), a light switch by each room's first doorway (a quarter of the rooms dark),
and cups and bottles where people eat, drink, read and work; a third of the people shut a door behind them, and anyone
going into a dark room puts its light on (`TifaStates.cs`, new, on dice of its own, so a floor is the floor it was).
Her eyes have a narrow detector for doors (within 8 m) and switches (within 4 m) and read their state clearly up close;
in a dark room she makes out nothing beyond 3 m, and nothing clearly beyond 1.2 m. Her hand holds one thing at a time,
carried before her; a full hand does not touch or push. New switches, on and not in the scene file: **Use Hands** on
`TifaClient` (off: `no_hands`, the q36 mind) and **Doors**, **Lights**, **Cups** on `TifaBuilding`. Her version line:
`tifa 22 (T.I.F.A. q37, ...; her hand that holds, doors and light switches)`.

Try: "I need a drink" by a cafe or a kitchen (`I will bring you a cup.`, then `Here is a cup.` as she sets it down
beside you; too heavy or too big, `It is too heavy for me to carry.` and she shows or leads instead); "it is dark" in
a dark room (`I will put the light on.`, `There, the light is on.`); a shut door on her way. What to look for in her
journal: `... is shut, ahead on my way: I go and open it`, `... opened when I worked its handle: its handle opens it`,
`... is shut, in my way, and my hand is full: I set ... down to open it`, `my hand is free: I open ...`, `the light went
on when I pressed ...: it works the light here` (a switch she did not know, tried once when idle), `I pressed ... and
saw nothing change`, `... slipped from my hand`, `... is too big for my hand`, `... does not come away: it is fixed`.
q37 as built carries the fix of q37b (24 November): a thing she is showing, missed by her eyes the first moment she
looks back at it, is no longer "not where I saw it".

## q35b (22 November 2026): a call gone to all the way, with a look round

`Tifa-q35b.apk` is q35 with the walk to a call's spot kept up till she is there (the README's q35b paragraph); the Unity
script and the scene are q35's. In her first q35 run every call ended "went to see who called me: nobody there" 16 ticks
after she set out, a doorway or two short of the spot. What to look for now: `someone is calling me; I go and see who`,
then `it was Visitor who called me`; at the spot with nobody in sight, `at the spot someone called me from, and nobody in
sight: I look round for them` and only then `went to see who called me, and looked round: nobody there`; on the way,
`whoever is calling me, calling again` (a call again from about the spot), `I am getting no nearer to over by (x, y),
where someone called me from: I try by the doorway at ...` or `I try another way, by ...`, and after three tries `said to
Visitor: "Visitor, I cannot get to you from here."`. Her version line: `tifa 20 (T.I.F.A. q35b, ...)`.

## q42b (25 November 2026, night): Quest 26, her mind only

q42b is q41 with a new `libtifa_native.so` and nothing else: no script of the app changed, and there is no new
switch in the Inspector (the four rules are on; `Mind::set_people_known_again`, `set_needs_end`, `set_call_out`
and `set_spots_let_be` are for the tests and the probes). `Tifa-q42.apk` (built first, never installed) had the
endings of two of the rules wrong (the README's Quest 26 says how): do not install it.

**What to look for in the first q42b run.** In the log: `Tifa: the mind runs in this app (tifa 26 (T.I.F.A. q42b,
25 November 2026: ...; one person, one record, an end to a need nobody can be found for; who and where she cannot
get to, let be)`. In her journal (`tifa-journal.txt`), once, right after `woke from a saved memory`:
`taking up my memory, I went over the people I know: 35 records were copies of someone I already knew, by their
face (Ann 18 times over, Jo 13 times over, ...): each is one person now; 6 needs I held for copies went with
them`. After that: no `N people need help: Ann first, then Ann`; a lead that is kept (`Come with me.` and no
`helping ... can wait: someone needs me` the tick after); `of N things worth doing my dice took ...`;
`<name>: the someone I could not tell a moment ago over by (x, y), now that I see their face: the same person, not
a new one` when someone comes into view without a face first; `called out to <name>: "<name>, I cannot get to you
from here."` and then no goal to them for a while (100 ticks at least, also when she stands within speaking
distance of them); `I leave that spot be a longer while`.


## q43 (26 November 2026, evening): Quest 27, her mind and the bridge's log

q43 is q42b with a new `libtifa_native.so` and nothing else: no script of the app changed, and no new switch in the
Inspector (the six rules are on; `Mind::set_things_known_again`, `set_faces_kept`, `set_strangers_fade`,
`set_nos_kept`, `set_things_wait_longer` and `set_doors_kept` are for the tests and the probes).

**What to look for in the first q43 run.** In the log: `Tifa: the mind runs in this app (tifa 27 (T.I.F.A. q43, 26
November 2026: ...; her copies of the stairs made one, a face kept through gaps, strangers who fade, a no
remembered, longer waits for things, a door kept to while she leads)`. Now in the log and in her journal file, right
after `Tifa woke up from ...`: `woke from a saved memory: ...`, and from her memory after the q42b run `taking up my
memory, I went over the things I know: 11 records were copies of a thing I already knew, by its kind and where it is
(the grey stairs #229 4 times over, ...): each is one thing now`, `taking up my memory, I let go of 5 strangers I
never saw the face of, ...` and `taking up my memory, I went over the rooms I know: 2 rooms were a room I already
knew ...`. After that: no new record of the stairs as she comes to them (`the grey stairs ...: I know it, by its kind
and where it is: the same thing, not a new one`); fewer `new: #N someone (person)`; `<name> said no to <thing> for
that before: I do not take them to it again` when someone asks again for what they turned down; `again (2 times
now): I leave it be a longer while` for a thing she cannot get to; `is out of my sight, and shut as far as I know: I
keep on to it` and `my body finds no way on, and <door> on my way is shut: I go and open it`.

## q43b (26 November 2026, night): the review pass's fix to q43's door rule

q43b is q43 with a new `libtifa_native.so` and nothing else (no script of the app changed): a door she set out to
open and kept to out of her sight, never seen again in its 20 ticks, is left a while as one in her sight is, and
not set out for again at once. In the log: `tifa 27 (T.I.F.A. q43b, 26 November 2026: ...`. What to look for is as
q43's; and at a shut door she cannot get to while out of her sight: `I cannot get to <door> to open it: I leave it
for now`, and no `my body finds no way on, and <door> on my way is shut` again for a while.

## q44 (27 November 2026): Quest 28, her mind and three of the app's scripts

q44 is q43b with a new `libtifa_native.so` and three scripts of the app: `TifaClient.cs` (`AsleepOnDock`),
`TifaStates.cs` (`TifaAskers` asks nobody while she is asleep on her dock: "nobody is asking: she is asleep on her
dock") and `TifaVrPanel.cs` (the six need lines first on the say page). No new switch in the Inspector: the six rules
are on (`Mind::set_needs_wait`, `set_voices_by_spot`, `set_answers_latest`, `set_leads_steady`, `set_still_things`,
`set_read_names_doubted` are for the tests and the probes).

**What to look for in the first q44 run.** In the log: `tifa 28 (T.I.F.A. q44, 27 November 2026: ...; two people at
one spot, a voice by where it came from, a no to the right ask, a steady lead, still things still, a read name
doubted)`. Right after `Tifa woke up from ...`, from her memory after the q43b run: `taking up my memory, I go by what
I saw move: N things I had counted as moving, when my eyes only lost them where they stand, are still things to me
now` (once: the memory is marked), and perhaps more copies made one after it. After that: no `I cannot find them` at a
spot where someone else stands (`but someone else stands there: they may be beside or behind them, so what they
needed stands`); words from out of her sight go to nobody she sees away from where they came from (`I go and look
who it was`); after she shows someone a thing, their "no" is for that thing, not a warning about one she asked about;
leading someone slower than her, fewer `has fallen behind: I wait for them` and `has caught up: on we go`; `I keep
calling it ..., but I am not sure of it now` after a no for a name she read; no ask on the wrist while she is asleep
on her dock; the six need lines at the top of the say page.

## Understanding a sentence (Quest 29, q45; q45c)

`TifaUnderstand.cs` (added beside TifaClient when TifaClient's **Understand Sentences** is ticked and a TifaAdvisor
is there): the sentence the ears' second recognizer heard (`check`) goes to the small model on the Pi
(`tifa-understand`, port 8083, set up by `advisor/understand-setup.sh`), which answers only in her format.

**q45c** (15 December, after his q45 run): no word waits for its meaning. The word goes to her at once with its
sentence (`said`); the meaning follows when it comes, as a heard entry of its own (`"late": true`, PROTOCOL.md), and
her mind takes its need unless her own words already gave it. A meaning that has not come in **Max Wait Seconds**
(10) is let go. The card asks first whether they want something at all (`asks`), lists her 24 needs each with a few
of the ways it is said (`tifa_need_cues_json` from the mind's library), gives a few examples, and has no phrase list
(her ears give the phrase). It is asked with tifa-llm's key, as TifaAdvisor has it (q45 sent none: every request
would have been refused). The model is **Qwen2.5 3B Instruct** since q45c (on the Pi, 66 sentences: the 1.5B made up
needs for 4 of 34 that ask nothing, the 3B for 1, one of her own phrases; about 5 s a sentence, and about 30 s to read
the card the first time after the server starts, which TifaUnderstand's advisor waits for). "stop" is never asked
about. Read-only on the component: asked, answered, needs made out, late, failed, the last sentence and its meaning;
on TifaClient, meanings sent, meanings without a need, meanings not come. Lines in the log: `Tifa understand:
"<sentence>" means asks need for washing hands (5.1 s)` and `Tifa understand: the meaning of "<sentence>" goes to
her after its word (5.2 s)`.

**The building's asks (q45c, the user: "Fix the judge, drop those no's")**: TifaAskers judges what she shows by the
thing she walked up to (the nearest within 1.5 m of where she last walked up to, when that walk was since they asked
and she stands within 3 m of it; a thing within her reach, with no walk, as before), not the nearest thing to her: a plant beside the sink she showed got a "no" before,
and her mind kept it for good. Her memory from before q45c lets go of its no's for washing hands as she takes it up,
once (`taking up my memory, I let go of the no's I held for washing hands (...)`).
