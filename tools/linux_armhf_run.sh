#!/usr/bin/env bash
# tools/linux_armhf_run.sh -- one unattended route of the ARMv7 (armhf) null-renderer exe under
# qemu-arm: the PS Vita port's data model (ILP32, ARM EABI alignment) on a desktop, with ASan /
# UBSan when the build has them (the linux-armhf-null-asan preset, CMakePresets.json).
#
# usage (Linux or WSL2; needs qemu-user and the armhf sysroot of g++-arm-linux-gnueabihf):
#   bash tools/linux_armhf_run.sh <route> <build-dir> <gamedir> <retail-dir> [secs]
#     routes:  menu      boot to the main menu, click Quit (BANISHED_AUTOMENU_BUTTON=6)
#              newgame   autostart a new game, pause-menu Quit at frame 600 (as linux_run.sh)
#     <build-dir>   e.g. build/linux-armhf (holds OpenBA and third_party/sdl3/libSDL3.so.0)
#     <gamedir>     a directory to fill and run in (created if absent)
#     <retail-dir>  the player's own install; READ ONLY: its WinData is LINKED into <gamedir>
#                   (rule 1 of AGENTS.md: game data is never copied into the tree)
#
# The exe reads its data beside itself (qemu-user answers /proc/self/exe with the guest's path),
# writes its logs to <gamedir>, and its settings and saves under ~/.local/share/Banished. SDL runs
# with the offscreen video driver and the dummy audio driver: no window, no sound device.
#
# Prints each boot-state change (standalone_boot_state.txt, as tools/boot_state.sh reads it), the
# exit code, the crash / hang logs' presence, the sanitizer reports found, and the qemu process's
# peak RSS (VmHWM). The guest's own peak is below that: qemu adds its translation cache, and an
# ASan build adds the shadow and redzones, so measure memory with a build without sanitizers.
set -u
ROUTE="${1:?route}"; B="${2:?build-dir}"; G="${3:?gamedir}"; R="${4:?retail-dir}"; SECS="${5:-3600}"
SYSROOT="${ARMHF_SYSROOT:-/usr/arm-linux-gnueabihf}"
mkdir -p "$G"
G="$(cd "$G" && pwd)"
cp -f "$B/OpenBA" "$G/OpenBA"
SDLSO="$(find "$B" -name 'libSDL3.so.0' | head -1)"
[ -n "$SDLSO" ] || { echo "[armhf_run] no libSDL3.so.0 under $B"; exit 2; }
cp -fL "$SDLSO" "$G/libSDL3.so.0"
[ -e "$G/WinData" ] || ln -s "$R/WinData" "$G/WinData"

ENVV=(SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
      ASAN_OPTIONS=detect_leaks=0:print_summary=1
      UBSAN_OPTIONS=print_stacktrace=1)
case "$ROUTE" in
  menu)    ENVV+=(BANISHED_AUTOMENU_BUTTON=6) ;;
  newgame) ENVV+=(BANISHED_AUTOSTART=1 BANISHED_PAUSEMENU=600 BANISHED_PAUSEMENU_QUIT=120) ;;
  *) echo "unknown route $ROUTE"; exit 2 ;;
esac
[ -n "${EXTRA_ENV:-}" ] && ENVV+=($EXTRA_ENV)
PROFILE_ARG="${LINUX_PROFILE-/profile:faithful}"

cd "$G" || exit 2
rm -f standalone_{debug,error,crash,hang}.log standalone_boot_state.txt run.out
T0=$(date +%s)
env "${ENVV[@]}" qemu-arm -L "$SYSROOT" -E LD_LIBRARY_PATH="$G" ./OpenBA $PROFILE_ARG > run.out 2>&1 &
PID=$!
echo "[armhf_run] $ROUTE pid $PID env: ${ENVV[*]}"
last=""; peak=0
deadline=$(( T0 + SECS ))
while kill -0 $PID 2>/dev/null; do
  if [ "$(date +%s)" -ge "$deadline" ]; then
    echo "[armhf_run] ALIVE after ${SECS}s: kill -9"; kill -9 $PID; break
  fi
  hwm=$(sed -n 's/^VmHWM:[[:space:]]*\([0-9]*\) kB/\1/p' /proc/$PID/status 2>/dev/null)
  [ -n "$hwm" ] && [ "$hwm" -gt "$peak" ] && peak=$hwm
  line="$(cat standalone_boot_state.txt 2>/dev/null)"
  st="$(printf '%s' "$line" | sed -n 's/.*STATE=\([A-Z_]*\).*/\1/p')"
  if [ -n "$st" ] && [ "$st" != "$last" ]; then
    echo "[armhf_run] $(( $(date +%s) - T0 ))s $line"
    last="$st"
  fi
  sleep 2
done
wait $PID 2>/dev/null; RC=$?
crash=$(stat -c %s standalone_crash.log 2>/dev/null || echo absent)
hang=no; [ -f standalone_hang.log ] && hang=YES
asan=$(grep -c 'ERROR: AddressSanitizer' run.out standalone_error.log 2>/dev/null | awk -F: '{s+=$2} END {print s+0}')
ubsan=$(grep -c 'runtime error:' run.out standalone_error.log 2>/dev/null | awk -F: '{s+=$2} END {print s+0}')
ilp32=$(grep -c '\[ILP32\]' run.out standalone_error.log 2>/dev/null | awk -F: '{s+=$2} END {print s+0}')
echo "[armhf_run] $ROUTE: exit $RC wall=$(( $(date +%s) - T0 ))s crashlog=$crash hang=$hang"
echo "[armhf_run] sanitizer reports: ASan=$asan UBSan=$ubsan ILP32-net=$ilp32 (run.out, standalone_error.log)"
echo "[armhf_run] final: $(cat standalone_boot_state.txt 2>/dev/null)"
echo "[armhf_run] qemu-arm peak RSS (VmHWM): $(( peak / 1024 )) MiB"
# The reports themselves: the game sends stderr (ASan's and UBSan's output) to standalone_error.log.
if [ "$asan" -gt 0 ]; then
  echo "[armhf_run] ---- first ASan report ----"
  grep -h -m1 -A40 'ERROR: AddressSanitizer' run.out standalone_error.log 2>/dev/null | head -40
fi
if [ "$ubsan" -gt 0 ]; then
  # The game's own stderr lines interleave with the stack, so keep only the report lines.
  echo "[armhf_run] ---- UBSan reports (first 5, with stacks) ----"
  grep -h -A40 'runtime error:' run.out standalone_error.log 2>/dev/null \
    | grep -E 'runtime error:|^ +#[0-9]+ ' | head -100
fi
