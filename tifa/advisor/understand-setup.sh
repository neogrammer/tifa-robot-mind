#!/bin/bash
# Quest 29 (14 December 2026): T.I.F.A.'s understanding server on the Pi 5, beside tifa-llm. A small instruct model
# behind llama-server on port 8083, with the same API key as tifa-llm. Since q45c (15 December) Qwen2.5 3B Instruct,
# Q4_K_M, about 2.1 GB (licence qwen-research): on the Pi, 66 sentences with the q45c card, the 1.5B made up needs for
# 4 of 34 that ask nothing, the 3B for 1; the 3B takes about 5 s a sentence, and about 30 s to read the card the first
# time after it starts. It turns one sentence into her format (advisor/understand.h); tifa-llm (the 8B, the slow lane)
# is not touched: this script never stops, restarts or changes it. (On a Pi set up by q45's script, q45c's
# understand-get-3b.sh and understand-use.sh did the same: the 3B downloaded, the unit pointed at it.)
#
# Run it on the Pi as cidpi:   bash understand-setup.sh
# It: finds the llama-server binary tifa-llm uses (from its service file), downloads the model into ~/tifa-understand/
# (skipped when it is there), writes /etc/systemd/system/tifa-understand.service (asks sudo for that), starts it, and
# times one sentence. To undo: sudo systemctl disable --now tifa-understand; rm -r ~/tifa-understand.
# The router: forward 8083 as 8080 and 8082 are, only if she is to reach it from outside the house.
set -euo pipefail

DIR="$HOME/tifa-understand"
MODEL_URL="https://huggingface.co/Qwen/Qwen2.5-3B-Instruct-GGUF/resolve/main/qwen2.5-3b-instruct-q4_k_m.gguf"
MODEL="$DIR/qwen2.5-3b-instruct-q4_k_m.gguf"
KEY_FILE="$HOME/llm-bench/tifa-llm.key"
PORT=8083

SERVER=$(systemctl cat tifa-llm 2>/dev/null | sed -n 's/^ExecStart=\([^ ]*\).*/\1/p' | head -1)
if [ -z "$SERVER" ] || [ ! -x "$SERVER" ]; then
  SERVER=$(command -v llama-server || true)
fi
if [ -z "$SERVER" ]; then
  echo "I cannot find llama-server (not in tifa-llm's service, not on the PATH). Set SERVER=/path/to/llama-server and run again."
  exit 1
fi
echo "llama-server: $SERVER"

mkdir -p "$DIR"
if [ ! -s "$MODEL" ]; then
  echo "downloading the model (about 2.1 GB) ..."
  wget -q --show-progress -O "$MODEL.part" "$MODEL_URL"
  mv "$MODEL.part" "$MODEL"
fi
ls -l "$MODEL"

KEY_ARG=""
[ -f "$KEY_FILE" ] && KEY_ARG="--api-key-file $KEY_FILE"

sudo tee /etc/systemd/system/tifa-understand.service > /dev/null <<UNIT
[Unit]
Description=T.I.F.A. understanding (a small model: one sentence into her words)
After=network-online.target

[Service]
User=$USER
ExecStart=$SERVER -m $MODEL --host 0.0.0.0 --port $PORT -c 2048 -t 2 --parallel 1 $KEY_ARG
Restart=on-failure
Nice=5

[Install]
WantedBy=multi-user.target
UNIT
sudo systemctl daemon-reload
sudo systemctl enable --now tifa-understand
echo "waiting for it to load ..."
for i in $(seq 1 90); do
  if curl -s "http://127.0.0.1:$PORT/health" | grep -q ok; then break; fi
  sleep 2
done

# One sentence, timed (the key read from its file, never printed).
AUTH=()
[ -f "$KEY_FILE" ] && AUTH=(-H "Authorization: Bearer $(cat "$KEY_FILE")")
START=$(date +%s%N)
curl -s "${AUTH[@]}" -H "Content-Type: application/json" "http://127.0.0.1:$PORT/v1/chat/completions" -d '{
  "messages":[{"role":"system","content":"You turn one sentence said to a robot into her words. Choose only from the lists."},
              {"role":"user","content":"The person said: \"where can I wash my hands\""}],
  "max_tokens":80,
  "response_format":{"type":"json_schema","json_schema":{"name":"card","schema":{"type":"object","properties":{
    "asks":{"type":"boolean"},
    "need":{"type":"string","enum":["for sitting on","for washing hands","for washing clothes","none"]},
    "negated":{"type":"boolean"},"thing":{"type":"string","maxLength":40}},
    "required":["asks","need","negated","thing"],"additionalProperties":false}}}}' | head -c 400; echo
END=$(date +%s%N)
echo "one sentence: $(( (END - START) / 1000000 )) ms (the first is the slowest)"
echo "tifa-understand is running on port $PORT. Two of the cores are its own (-t 2), so tifa-llm keeps the rest."
