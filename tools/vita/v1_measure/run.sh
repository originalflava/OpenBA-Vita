#!/usr/bin/env bash
# tools/vita/v1_measure/run.sh -- docs/PORTING_VITA_TASKS.md V1-4: the backend's counters in the S1 / S4 / S7
# views (README.md here). Runs inside the openba-v1measure image (this folder's Dockerfile):
#   run.sh <build dir> <retail dir> <out dir> [scene...]      scenes: s1 s4 s7 (default all three)
# Each scene is one tools/linux_run.sh route on lavapipe under Xvfb, FAITHFUL profile, the stress defaults'
# world (medium map, seed 31337). The Vulkan backend prints its frame lines at frame 1 and every 300 frames
# (draw.cpp DrawLogFrame); summary.txt collects them per scene. Everything written is derived from the
# player's data and stays out of the tree.
#   S1  a new game at the founding town (the default camera)
#   S4  the stress town, 150 citizens (tools/stress_run.sh's defaults otherwise)
#   S7  a new game, the camera pinned far out over the forest beside the town (V1_S7_PIN overrides)
set -u
B="${1:?build dir}"; R="${2:?retail dir}"; OUT="${3:?out dir}"; shift 3
SCENES="${*:-s1 s4 s7}"
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../../.." && pwd)"
G=/tmp/v1_gamedir
mkdir -p "$OUT"
bash "$ROOT/tools/linux_gamedir.sh" "$B" "$G" "$R" || exit 1
WORLD="BANISHED_SEED=31337 BANISHED_MAP_SIZE=medium BANISHED_DIFFICULTY=easy BANISHED_CLIMATE=fair"
QUIT="BANISHED_PAUSEMENU=1000 BANISHED_PAUSEMENU_QUIT=120"
S7_PIN="${V1_S7_PIN:-town,220,0.6}"   # camera_input.cpp: town[,dist[,yaw]]
for s in $SCENES; do
  case "$s" in
    s1) route=world;  env="$WORLD $QUIT" ;;
    s4) route=stress; env="BANISHED_STRESS_CITIZENS=150 BANISHED_STRESS_SETS=1 BANISHED_STRESS_SPEED=10 BANISHED_STRESS_FRAMES=1000 BANISHED_STRESS_INTERVAL=300" ;;
    s7) route=world;  env="$WORLD $QUIT BANISHED_CAMERA_PIN=$S7_PIN" ;;
    *) echo "unknown scene $s"; exit 2 ;;
  esac
  echo "== $s ($route): $env"
  LINUX_NO_AUTOPAUSE=1 EXTRA_ENV="$env" xvfb-run -a -s "-screen 0 1280x720x24" \
    bash "$ROOT/tools/linux_run.sh" "$route" "$G" "$OUT/$s" "${V1_SECS:-3600}"
  tail -1 "$OUT/$s/route.txt"
done
{
  for s in $SCENES; do
    echo "== $s"
    grep -h "\[Vulkan\] frame=" "$OUT/$s/standalone_error.log" "$OUT/$s/standalone_debug.log" 2>/dev/null
    grep -h "\[startTown\]\|\[Stress\] citizens\|ALLOCSTATS" "$OUT/$s/standalone_error.log" 2>/dev/null | head -5
  done
} > "$OUT/summary.txt"
cat "$OUT/summary.txt"
