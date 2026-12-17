#!/bin/bash
# Measures q44 (before the hackathon) against q45h (Quest 29) with the five Quest 29 probes, the same rows as
# HACKATHON.md. Run from the repository root:  bash tools/run-probes.sh
# Needs git, cmake, ninja and a C++17 compiler. Results go to probe-results/<version>/.
set -euo pipefail
R=$(pwd); W="$R/.probe-work"; mkdir -p "$W"
for v in q44 q45h; do
  [ -d "$W/$v" ] || git worktree add -f "$W/$v" "$v" > /dev/null
  B="$W/$v/tifa/build"
  cmake -S "$W/$v/tifa" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
  ninja -C "$B" libtifa.a libtifa_sim.a > /dev/null
  for p in homeprobe paceprobe attnprobe budgetprobe lifecount; do
    g++ -std=c++17 -O2 -I"$W/$v/tifa/include" -I"$W/$v/tifa/sim" "$R/tools/probes/$p.cpp" \
      "$B/libtifa_sim.a" "$B/libtifa.a" -o "$B/$p"
  done
  O="$R/probe-results/$v"; mkdir -p "$O"; cd "$B"
  ./homeprobe 1 8                                > "$O/home.txt"
  ./homeprobe 1 16 4000 300 30 --stairs-work     > "$O/stairs.txt"
  ./homeprobe 1 16 4000 300 30 --free            > "$O/free.txt"
  ./paceprobe 1 8                                > "$O/pace.txt"
  ./attnprobe 1 20 600 30                        > "$O/attn.txt"
  ./budgetprobe 1 12 6000 40                     > "$O/budget.txt"
  ./lifecount 1 6 6000                           > "$O/life.txt"
  cd "$R"; echo "$v done: probe-results/$v"
done
