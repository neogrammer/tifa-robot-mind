#!/bin/sh
# Makes the sample recordings the ears' speech test listens to (iteration 12),
# with Piper: a few of her phrases, something that is none of them, her name
# (iteration 14), and three phrases in one file. Then:
#   TIFA_VOSK_MODEL=<model folder> TIFA_EARS_SAMPLES=<out folder> ./build/tifa_speech_tests
# usage: make-ears-samples.sh <piper program> <voice .onnx> <out folder>
set -e
PIPER=$1; VOICE=$2; OUT=$3
[ -n "$OUT" ] || { echo "usage: make-ears-samples.sh <piper> <voice.onnx> <out folder>"; exit 2; }
mkdir -p "$OUT"
say() { echo "$2" | "$PIPER" --model "$VOICE" --output_file "$OUT/$1.wav" >/dev/null 2>&1; }
say careful-that-is-hot "careful, that is hot"
say stop "stop"
say help-me-please "help me please"
say the-weather-is-lovely-today "the weather is lovely today"
say come-here-tifa "come here Tifa"
# Her name (iteration 14): alone, and before a phrase.
say tifa "Tifa"
say tifa-come-here "Tifa, come here"
# Three phrases in one recording, a second of silence between them.
python3 - "$OUT" <<'PY'
import sys, wave
out = sys.argv[1]
def read(p):
    w = wave.open(p); d = w.readframes(w.getnframes()); r = w.getframerate(); w.close(); return d, r
parts = []
rate = 16000
for name in ("stop", "careful-that-is-hot", "help-me-please"):
    d, rate = read(out + "/" + name + ".wav")
    parts.append(d)
silence = b"\x00\x00" * rate
w = wave.open(out + "/three.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
w.writeframes(silence.join(parts)); w.close()
# What three.wav holds, for tifa_ears --calibrate (iteration 15): a .txt
# beside a WAV lists its phrases, one a line, where the name cannot.
open(out + "/three.txt", "w").write("stop\ncareful, that is hot\nhelp me please\n")
PY
echo "made the ears' samples in $OUT"
