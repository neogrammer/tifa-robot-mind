cmake_minimum_required(VERSION 3.16)
project(tifa LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(WIN32)
  # windows.h (pulled in for sockets) defines min and max as macros, which
  # breaks std::min and std::max everywhere after it. NOMINMAX stops that.
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(MSVC)
  add_compile_options(/W4 /permissive-)
  # getenv and friends are fine here: no "unsafe function" warnings.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
  # A compiler that crashes while optimizing (seen with the VS 2026 Insiders
  # compiler, MSVC 19.52: CL.exe exits with -1073741819): -DTIFA_NO_OPT=ON
  # builds without optimizing. Slower, the same behaviour.
  option(TIFA_NO_OPT "Build without optimizing (a workaround for a crashing compiler)" OFF)
  if(TIFA_NO_OPT)
    string(REPLACE "/O2" "/Od" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
    string(REPLACE "/Ob2" "/Ob0" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
  endif()
  # The same compiler crashed on iteration 14's mind.cpp without optimizing
  # too: build-windows.bat's TIFA_TOOLSET=v143 builds with VS 2022's compiler
  # instead (cmake -T v143), when Visual Studio has it installed.
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    # Each file in a compiler process of its own, in parallel: a faster
    # build, and the crash above happens in the one file instead of the batch.
    add_compile_options(/MP)
  endif()
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Tifa on the Quest (phase 1): the mind and the bridge's core as one shared
# library (tifa_native) that a Unity app loads in process, on the headset
# (Android, arm64) or in the Editor (Windows). TIFA_NATIVE_ONLY builds just
# that and the libraries it needs: no simulator, tests, eyes, ears or voice
# (they are not Android programs). It is on by itself when CMake is given
# the Android NDK's toolchain file (see build-android.bat).
option(TIFA_NATIVE_ONLY "Build only the native library for Unity (Android, or the Editor's DLL)" OFF)
if(ANDROID)
  set(TIFA_NATIVE_ONLY ON)
  # 21 November: her own libraries are linked for 16 KB pages, as newer
  # Android asks (the prebuilt ones beside them are as they come).
  add_link_options("LINKER:-z,max-page-size=16384")
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)  # the static libraries go into a shared one

# The mind: no dependencies, runs anywhere.
add_library(tifa STATIC
  src/core.cpp
  src/personality.cpp
  src/affect.cpp
  src/reflex.cpp
  src/memory.cpp
  src/store.cpp
  src/mind.cpp
  src/persist.cpp
  src/protocol.cpp
  src/words.cpp
  src/feelings.cpp
  src/web.cpp
  src/worldview.cpp
)
target_include_directories(tifa PUBLIC include)

# The headless world.
if(NOT TIFA_NATIVE_ONLY)
add_library(tifa_sim STATIC sim/world.cpp sim/scenarios.cpp)
target_include_directories(tifa_sim PUBLIC sim)
target_link_libraries(tifa_sim PUBLIC tifa)

add_executable(tifa_run sim/run_sim.cpp)
target_link_libraries(tifa_run PRIVATE tifa_sim)

add_executable(tifa_sweep sim/sweep.cpp)
target_link_libraries(tifa_sweep PRIVATE tifa_sim)
endif()

# The sockets the programs talk over (iteration 12): the eyes' server, the
# ears, the voice, and the bridge's links to the last two. No dependencies.
find_package(Threads REQUIRED)
add_library(tifa_net STATIC net/net.cpp)
target_include_directories(tifa_net PUBLIC net)
if(WIN32)
  target_link_libraries(tifa_net PUBLIC ws2_32)
endif()

# The bridge: Unity (or a robot body) talks to Tifa over TCP with JSON lines.
# Its core (everything between a line read and a line answered) is a library
# shared with tifa_native (Tifa on the Quest, phase 1).
add_library(tifa_bridge_core STATIC bridge/bridge_core.cpp)
target_include_directories(tifa_bridge_core PUBLIC bridge)
target_link_libraries(tifa_bridge_core PUBLIC tifa tifa_net Threads::Threads)
if(NOT TIFA_NATIVE_ONLY)
add_executable(tifa_bridge bridge/bridge_main.cpp)
target_link_libraries(tifa_bridge PRIVATE tifa_bridge_core)
if(WIN32)
  target_link_libraries(tifa_bridge PRIVATE ws2_32)
endif()
endif()
# The native library for Unity: libtifa_native.so (Android, Linux) or
# tifa_native.dll (Windows, for Play mode in the Editor). The C API is
# include/tifa/c_api.h.
add_library(tifa_native SHARED bridge/c_api.cpp)
target_link_libraries(tifa_native PRIVATE tifa_bridge_core)
set_target_properties(tifa_native PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
# Only the C API leaves a native library: what it takes in from static
# libraries (her own code, OpenCV, the C++ runtime) stays inside, so her
# two libraries in one app (the mind's and the eyes') never use each
# other's copies. A Windows DLL exports only what is marked, already.
if(NOT MSVC AND NOT APPLE)
  target_link_options(tifa_native PRIVATE "LINKER:--exclude-libs,ALL")
endif()
if(ANDROID)
  target_link_libraries(tifa_native PRIVATE log)
endif()
# The eyes' core (iteration 10; as a library of its own since Tifa on the
# Quest, phase 2): a narrow vision AI that needs OpenCV 4.9 or later (core,
# imgproc, imgcodecs, dnn, objdetect), so the mind keeps no dependencies.
# Point CMake at OpenCV with -DOpenCV_DIR=<OpenCV>/lib/cmake/opencv4 (on
# Windows, the folder with OpenCVConfig.cmake: see GETTING-STARTED-WINDOWS;
# for the headset, OpenCV's Android SDK: <sdk>/sdk/native/jni, see
# build-android.bat). Without it, everything else builds as before.
find_package(OpenCV 4.9 QUIET COMPONENTS core imgproc imgcodecs dnn objdetect)
if(OpenCV_FOUND)
  add_library(tifa_eyes_core STATIC eyes/vision.cpp eyes/tracker.cpp eyes/faces.cpp eyes/wire.cpp eyes/hints.cpp)
  target_include_directories(tifa_eyes_core PUBLIC eyes ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(tifa_eyes_core PUBLIC tifa ${OpenCV_LIBS} Threads::Threads)
  if(MSVC)
    # OpenCV's headers trip /W4 (C4127 in types.hpp, on every file). Headers
    # included with angle brackets (OpenCV's, the standard library's) are
    # external: their warnings are not ours.
    target_compile_options(tifa_eyes_core PUBLIC /external:anglebrackets /external:W0)
  endif()
  # Her eyes as a library for Unity (Tifa on the Quest, phase 2):
  # libtifa_eyes_native.so (Android, Linux) or tifa_eyes_native.dll
  # (Windows). The C API is include/tifa/eyes_c_api.h: the program's wire
  # without the socket.
  add_library(tifa_eyes_native SHARED eyes/eyes_c_api.cpp)
  target_link_libraries(tifa_eyes_native PRIVATE tifa_eyes_core)
  set_target_properties(tifa_eyes_native PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(NOT MSVC AND NOT APPLE)
    target_link_options(tifa_eyes_native PRIVATE "LINKER:--exclude-libs,ALL")
  endif()
  if(ANDROID)
    target_link_libraries(tifa_eyes_native PRIVATE log)
  endif()
endif()

# The ears (iteration 12): a narrow AI that turns sound into her words, a
# program of its own. Vosk (Apache 2.0) does the listening when CMake finds
# it: -DVOSK_DIR=<folder with vosk_api.h and libvosk> (on Windows, the
# unzipped vosk-win64 folder: libvosk.dll, libvosk.lib and vosk_api.h).
# Without it the ears build and serve, but hear only words given in writing.
# For the headset (Tifa on the Quest 5) VOSK_DIR is Vosk's Android build,
# vosk-android-0.3.45.zip unzipped: vosk_api.h, and libvosk.so in a folder
# per ABI (arm64-v8a). Looked for where it is said to be, not under the NDK's
# own folders (NO_CMAKE_FIND_ROOT_PATH).
find_path(VOSK_INCLUDE_DIR vosk_api.h HINTS ${VOSK_DIR} $ENV{VOSK_DIR} NO_CMAKE_FIND_ROOT_PATH)
find_library(VOSK_LIBRARY NAMES vosk libvosk HINTS ${VOSK_DIR}/${ANDROID_ABI} ${VOSK_DIR} $ENV{VOSK_DIR} NO_CMAKE_FIND_ROOT_PATH)
# Sound in and out (WAV files, the microphone) on its own, so the voice,
# which only reads and writes WAV files, carries no Vosk.
add_library(tifa_audio STATIC ears/audio.cpp)
target_include_directories(tifa_audio PUBLIC ears)
target_link_libraries(tifa_audio PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(tifa_audio PUBLIC winmm)  # the microphone (waveIn)
endif()
add_library(tifa_ears_lib STATIC ears/hearing.cpp ears/grammar.cpp ears/vosk_recognizer.cpp ears/server.cpp ears/calibration.cpp)
target_include_directories(tifa_ears_lib PUBLIC ears)
target_link_libraries(tifa_ears_lib PUBLIC tifa tifa_net tifa_audio Threads::Threads)
if(VOSK_INCLUDE_DIR AND VOSK_LIBRARY)
  message(STATUS "tifa_ears: Vosk at ${VOSK_LIBRARY}: the ears listen")
  target_include_directories(tifa_ears_lib PUBLIC ${VOSK_INCLUDE_DIR})
  target_link_libraries(tifa_ears_lib PUBLIC ${VOSK_LIBRARY})
  target_compile_definitions(tifa_ears_lib PUBLIC TIFA_HAVE_VOSK)
else()
  message(STATUS "tifa_ears: Vosk not found (set VOSK_DIR): the ears are built, but hear only words given in writing")
endif()
# Her ears as a library for Unity (Tifa on the Quest 5): libtifa_ears_native.so
# (Android, Linux) or tifa_ears_native.dll (Windows), the ears above behind
# the C API in include/tifa/ears_c_api.h (the program's wire without the
# socket, sound pushed in). With Vosk it listens; without, it takes words
# given in writing only, as the program does.
add_library(tifa_ears_native SHARED ears/ears_c_api.cpp)
target_link_libraries(tifa_ears_native PRIVATE tifa_ears_lib)
set_target_properties(tifa_ears_native PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC AND NOT APPLE)
  # Only the C API leaves it: the standard library's templates its own code
  # makes (a queue of samples) would otherwise be seen from outside too.
  target_link_options(tifa_ears_native PRIVATE "LINKER:--exclude-libs,ALL" "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/ears/ears_native.map")
  set_target_properties(tifa_ears_native PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ears/ears_native.map)
endif()

# Her advisor (the world model, phase 1): a client for the language model on
# the Raspberry Pi 5 (llama-server, the tifa-llm service). On a thread of its
# own it sends what she knows in layers, steadiest first, asks for one
# suggestion at a time, and queues each as it arrives, for the thinker to
# take. No dependencies but the sockets.
add_library(tifa_advisor_lib STATIC advisor/advisor.cpp advisor/understand.cpp)
target_include_directories(tifa_advisor_lib PUBLIC advisor include)
target_link_libraries(tifa_advisor_lib PUBLIC tifa_net Threads::Threads)
# As a library for Unity: libtifa_advisor_native.so (Android, Linux) or
# tifa_advisor_native.dll (Windows). The C API is include/tifa/advisor_c_api.h.
# Her eyes' matcher in her own head (25 November, item 4 of the user's list): the Pi's tifa_eyes.py, step for step
# (the picture padded and resized as Pillow does it, the picture half of the Pi's CLIP model, her names' vectors
# worked out on the Pi), run by the onnxruntime library the app ships with her voice. That library is opened by
# name when the matcher is asked for: nothing of onnxruntime is needed to build this. It lives in the advisor's
# library (the matcher on the Pi was asked through it), as tifa_advisor_look_*: include/tifa/look_c_api.h.
add_library(tifa_look_lib STATIC advisor/look.cpp)
target_include_directories(tifa_look_lib PUBLIC advisor include)
target_link_libraries(tifa_look_lib PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
add_library(tifa_advisor_native SHARED advisor/advisor_c_api.cpp advisor/look_c_api.cpp)
target_link_libraries(tifa_advisor_native PRIVATE tifa_advisor_lib tifa_look_lib)
set_target_properties(tifa_advisor_native PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC AND NOT APPLE)
  # Only the C API leaves it, as with the ears.
  target_link_options(tifa_advisor_native PRIVATE "LINKER:--exclude-libs,ALL" "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/advisor/advisor_native.map")
  set_target_properties(tifa_advisor_native PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/advisor/advisor_native.map)
endif()

if(TIFA_NATIVE_ONLY)
  return()
endif()

add_executable(tifa_ears ears/ears_main.cpp)
target_link_libraries(tifa_ears PRIVATE tifa_ears_lib)

# The voice (iteration 12): her lines said with Piper, a program of its own
# (Piper is GPL-3.0 and is only ever run as a separate program).
add_library(tifa_voice_lib STATIC voice/voice.cpp voice/speaker.cpp)
target_include_directories(tifa_voice_lib PUBLIC voice)
target_link_libraries(tifa_voice_lib PUBLIC tifa tifa_net tifa_audio Threads::Threads)
if(WIN32)
  target_link_libraries(tifa_voice_lib PUBLIC winmm)  # PlaySound
endif()
add_executable(tifa_voice voice/voice_main.cpp)
target_link_libraries(tifa_voice PRIVATE tifa_voice_lib tifa_net)

enable_testing()
add_executable(tifa_tests tests/tests.cpp)
target_link_libraries(tifa_tests PRIVATE tifa_sim)
# Where the sources are, so a test can read bridge/web-sample.json from any folder.
target_compile_definitions(tifa_tests PRIVATE TIFA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME tifa_tests COMMAND tifa_tests)
# The library's test (Tifa on the Quest, phase 1): the C API through the
# shared library, as the Unity app uses it.
add_executable(tifa_native_tests tests/native_tests.cpp)
target_link_libraries(tifa_native_tests PRIVATE tifa_native tifa)
target_compile_definitions(tifa_native_tests PRIVATE TIFA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME tifa_native_tests COMMAND tifa_native_tests)
# The Windows macro rule (iteration 10): every header compiles with the
# Windows macros in force (min, max, near, far, small, interface, IN, OUT and
# the rest of tests/windows_macros_list.h), as a file that includes
# windows.h sees them. Checked on every platform.
add_executable(tifa_windows_macros tests/windows_macros.cpp)
target_link_libraries(tifa_windows_macros PRIVATE tifa_sim tifa_ears_lib tifa_voice_lib tifa_advisor_lib tifa_look_lib)
target_include_directories(tifa_windows_macros PRIVATE bridge)  # links.h (iteration 15)
add_test(NAME tifa_windows_macros COMMAND tifa_windows_macros)
# The ears' and the voice's tests (iteration 12): the parts that need no
# Vosk and no Piper always run; the rest say "skipped" without them (set
# TIFA_VOSK_MODEL, TIFA_EARS_SAMPLES, TIFA_PIPER and TIFA_PIPER_VOICE).
add_executable(tifa_speech_tests tests/speech_tests.cpp)
target_link_libraries(tifa_speech_tests PRIVATE tifa_ears_lib tifa_voice_lib tifa_net)
target_include_directories(tifa_speech_tests PRIVATE bridge)
target_compile_definitions(tifa_speech_tests PRIVATE TIFA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME tifa_speech_tests COMMAND tifa_speech_tests)
# The ears' library (Tifa on the Quest 5): its C API through the shared
# library, as the Unity app uses it; with Vosk, the model and the recordings
# (TIFA_VOSK_MODEL, TIFA_EARS_SAMPLES) it hears what the program hears.
add_executable(tifa_ears_native_tests tests/ears_native_tests.cpp)
target_link_libraries(tifa_ears_native_tests PRIVATE tifa_ears_native tifa_ears_lib)
target_compile_definitions(tifa_ears_native_tests PRIVATE TIFA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME tifa_ears_native_tests COMMAND tifa_ears_native_tests)
# The advisor's tests (the world model, phase 1): the request and the answer,
# the advisor against a stand-in for llama-server on this machine, and its C
# API through the shared library, as the Unity app uses it. With
# TIFA_ADVISOR_LIVE=host:port and TIFA_ADVISOR_KEY_FILE set, the real server
# too.
add_executable(tifa_advisor_tests tests/advisor_tests.cpp)
target_link_libraries(tifa_advisor_tests PRIVATE tifa_advisor_native tifa_advisor_lib tifa_net)
add_test(NAME tifa_advisor_tests COMMAND tifa_advisor_tests)
# Her eyes' matcher in her own head (25 November): the picture made ready as Pillow makes it (checked against
# Pillow's own answers, kept in the test), numpy's file of her names' vectors, the vote, and the C API through the
# shared library. With TIFA_LOOK_DIR (vision_model.onnx, names.txt, names.npy), TIFA_LOOK_RUNTIME (an onnxruntime
# library) and TIFA_LOOK_REFERENCE (tools/look_reference.py's folder: her pictures as pixels and the answers of
# Python's onnxruntime with Pillow, the Pi's own way) the real model too; without them those say "skipped".
add_executable(tifa_look_tests tests/look_tests.cpp)
target_link_libraries(tifa_look_tests PRIVATE tifa_advisor_native tifa_look_lib)
add_test(NAME tifa_look_tests COMMAND tifa_look_tests)

# The eyes as a program of their own (iteration 10), its socket server, the
# synthetic renderer and the tests, on the core above (OpenCV found there).
if(OpenCV_FOUND)
  message(STATUS "tifa_eyes: OpenCV ${OpenCV_VERSION}: building the eyes and their tests")
  add_library(tifa_eyes_lib STATIC eyes/server.cpp eyes/synth.cpp)
  target_link_libraries(tifa_eyes_lib PUBLIC tifa_eyes_core tifa_net Threads::Threads)
  if(WIN32)
    target_link_libraries(tifa_eyes_lib PUBLIC ws2_32)
  endif()
  add_executable(tifa_eyes eyes/eyes_main.cpp)
  target_link_libraries(tifa_eyes PRIVATE tifa_eyes_lib)
  add_executable(tifa_eyes_tests tests/eyes_tests.cpp)
  target_link_libraries(tifa_eyes_tests PRIVATE tifa_eyes_lib tifa_sim tifa_eyes_native)
  target_compile_definitions(tifa_eyes_tests PRIVATE TIFA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME tifa_eyes_tests COMMAND tifa_eyes_tests)
  target_link_libraries(tifa_windows_macros PRIVATE tifa_eyes_lib)
  target_compile_definitions(tifa_windows_macros PRIVATE TIFA_WITH_EYES)
else()
  message(STATUS "tifa_eyes: OpenCV 4.9 or later not found (set OpenCV_DIR): the eyes are not built; everything else is")
endif()
