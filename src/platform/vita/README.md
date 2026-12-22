# src/platform/vita — the PS Vita platform twins

NOT RETAIL. The PS Vita build (VitaSDK, ARMv7-A, ILP32) runs over `src/platform/posix` + `sdl` +
`common`, with the files here replacing their POSIX twins. The design is
`docs/PORTING_VITA_DESIGN.md` (Appendix B); the task list is `docs/PORTING_VITA_TASKS.md`.

## The rule

The Android rule with the suffix `_vita`: `vita/<name>_vita.cpp` replaces `posix/<name>_posix.cpp`
whole; a Vita file with no POSIX twin of the same `<name>` is simply added. `src/diag/vita/` does
the same for `src/diag/posix/`. CMake applies the rule when the VitaSDK toolchain file is in use
(it sets `VITA`; `CMakeLists.txt`). Nothing outside these folders tests for the Vita: a behaviour the
Vita needs is a `Platform::` hook, as for every platform (AGENTS.md §4).

## The files

| File | Replaces | Why |
|---|---|---|
| `allocator_vita.cpp` | `allocator_posix.cpp` | No reserve-then-commit: each engine range is one committed memblock; decommit zeroes |
| `memory_vita.cpp` | `memory_posix.cpp` | Low-memory device; 32 MB allocator ranges; diagnostic pages from a memblock |
| `file_vita.cpp` | `file_posix.cpp` | sceIo for 64-bit seeks (newlib's `off_t` is 32-bit); device paths from drive-less ones |
| `file_rw_vita.cpp` | `file_rw_posix.cpp` | No `flock`; the same sceIo handles as `file_vita.cpp` |
| `file_map_vita.cpp` | `file_map_posix.cpp` | No `mmap`: every caller takes its handle path |
| `sync_vita.cpp` | `sync_posix.cpp` | Event waits re-read their events every 100 ms: pthread-embedded lost a wakeup (a quit hang) |
| `thread_stack_vita.cpp` | (none) | `--wrap=pthread_create`: a thread made without attributes (every `std::thread`) gets 512 KB, not pthread-embedded's 32 KB (VkVita's Cg translator overflowed it) |
| `cond_wait_vita.cpp` | (none) | `--wrap=pthread_cond_wait`: every untimed condition wait returns after at most 100 ms (a spurious wakeup), for every `std::condition_variable` |
| `exit_vita.cpp` | (none) | `--wrap=_exit`: newlib freed its heap while worker threads still ran, and a clean quit left a core dump; the kernel ends the process instead |
| `thread_vita.cpp` | `thread_posix.cpp` | No signals, so no alternate stack; a 1 MB stack floor instead of 2 MB |
| `time_vita.cpp` | `time_posix.cpp` | The process clock; no `clock_nanosleep` |
| `os_vita.cpp` | `os_posix.cpp` | No `/proc`, no dynamic loader |
| `module_vita.cpp` | `module_posix.cpp` | No `<dlfcn.h>`: one statically linked executable |
| `gfx_vita.cpp` | `gfx_posix.cpp` | Nothing to `dlclose` |
| `net_vita.cpp` | `net_posix.cpp` | No system libcurl to open: "not supported" |
| `cpu_vita.cpp` | `cpu_posix.cpp` | Three user cores, no sysfs; the fourth core is never assumed |
| `settings_vita.cpp` | `settings_posix.cpp` | Documents under the run directory; no password database |
| `font_raster_vita.cpp` | `font_raster_posix.cpp` | The fonts come from `app0:fonts/` (the VPK) |
| `window_vita.cpp` | `window_posix.cpp` | One fixed 960×544 surface |
| `display_size_vita.cpp` | `display_size_posix.cpp` | Every Vita screen is 5 in |
| `app_vita.cpp` | `app_posix.cpp` | Run directory, clocks, power tick, newlib heap and main-thread stack sizes |
| `vita_paths.h`, `vita_file.h` | — | Where things live; the handle and the device path |
| `printf_vita.cpp` | — | newlib's printf lacks the C99 `z` / `t` / `j` modifiers: "%zu" printed "zu" and shifted every later argument (a `%s` after it faulted). The printf cores are linked with `--wrap` and get a fixed-up format |
| `gamepad_vita.cpp` | `gamepad_posix.cpp` | The buttons and sticks through sceCtrl, every sample since the last read, so a press shorter than a frame counts (`ext.gamepad`) |
| `launch_vita.cpp` / `.h` | — | The launch file (`BANISHED_*` flags from `ux0:data/OpenBA/launch.txt`, else `app0:launch.txt`) and the Vita's settings.cfg defaults (the phone's rule: a key the file has is never touched) |
| `src/diag/vita/crash_handler_vita.cpp` | `crash_handler_posix.cpp` | No signals: terminate and pure-virtual only |
| `src/diag/vita/boot_state_watchdog_vita.cpp` | `boot_state_watchdog_posix.cpp` | Same state file and budgets; no per-thread stacks |

Kept from `posix/` unchanged: `sync_posix.cpp` (pthread-embedded mutexes), `input_posix.cpp`,
`perf_hint_posix.cpp`, `video_interfaces_posix.cpp`, `posix_path.h`; from `src/diag/posix/`:
`hw_watch`, `redzone_alloc`, `sampler` (no-op stubs off Windows).

## Building

With VitaSDK installed (`VITASDK` set, its `bin` on `PATH`) and the submodules checked out:

```bash
cmake -S . -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
```

```bash
cmake --build build-vita -t OpenBA.vpk
```

The renderer is the null backend (`src/render/null/README.md`): the game boots and runs with an empty
screen. The VPK is `build-vita/OpenBA.vpk` (title ID `OPBA00001`, `-DOPENBA_VITA_TITLEID=` to change it). It
carries no game data: copy your own Banished install's `WinData` to `ux0:data/OpenBA/WinData`. Logs and
`standalone_boot_state.txt` are written to `ux0:data/OpenBA`. Fonts are read from `ux0:data/OpenBA/<face>.ttf`
when the VPK has no `fonts/` folder.

## Paths

The engine never sees a device name. `Platform::App::EnterRunDirectory` changes into
`ux0:data/OpenBA`, and every path the platform layer hands the engine is drive-less
(`/data/OpenBA/...`): newlib resolves those against the working directory's drive, and
`file_vita.cpp` prefixes `ux0:` itself for sceIo. `vita_paths.h` has the layout and the reason
(`System::Filename` reads a `:` near the front of a path as a drive or package marker).

## What is verified, and what is not

- Every `sce*` function, constant and struct used here was checked against vita-headers
  (`c00157c`), and every newlib behaviour relied on against vitasdk/newlib (`2e42829`): the
  `chdir` / drive-less path resolution (`sys/vita/fs.c`), `rename` replacing its destination
  (`sys/vita/syscalls.c`), the 32-bit `lseek`, the `_newlib_heap_size_user` heap
  (`sys/vita/sbrk.c`), `getpid`.
- These files are built with VitaSDK and run on a real Vita: the game boots, generates a world and
  runs the stress town (`docs/PORTING_VITA_TASKS.md` V2, V3).

## The unit tests on the device

`unit` builds for the Vita with the same `_vita` twins, and `OPENBA_VITA_UNIT_VPK=ON` makes
`OpenBAUnit.vpk` (title ID `OPBA00003`, "OpenBA Unit Tests"; `tests/unit/vita/unit_vita_start.cpp`):

```bash
cmake -S . -B build/vita-unit -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DOPENBA_VITA_UNIT_VPK=ON
```

```bash
cmake --build build/vita-unit -t OpenBAUnit.vpk-vpk
```

It runs every test with no screen output and exits to LiveArea. The results are in
`ux0:data/OpenBA/unit.log` (one line per test, then the summary and the skips), with free main
memory, CDRAM and PHYCONT at start and at exit; stderr is in `unit_stderr.log`.
- Assumptions marked `[H: ...]` in the files are to be measured on the device: the newlib heap
  size, the stack sizes, file times being UTC.
