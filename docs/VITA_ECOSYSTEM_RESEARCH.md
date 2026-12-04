# OpenBA on the PS Vita: ecosystem research

NOT RETAIL. Research only: nothing in OpenBA's source was changed for this document.
It feeds [`PORTING_VITA_DESIGN.md`](PORTING_VITA_DESIGN.md) (the design) and
[`PORTING_VITA_TASKS.md`](PORTING_VITA_TASKS.md) (the work list). It records what other Vita projects already
solved, which of it OpenBA can reuse, and what it changed in the design.

Evidence tags are the design document's: **[F]** fact from a source read here, **[S]** OpenBA source finding,
**[M]** measured, **[A]** assumption, **[H]** hypothesis.

All repositories were cloned read-only into `/home/user/ext/`, outside the OpenBA tree, on 2026-12-03.
Shallow clones (`--depth 1`): the commit is the head of the default branch on that day. Nothing was built or run
from them. No precompiled binary was downloaded.

## Scope: what this research was for

The design already has a compatibility matrix (§4), a VkVita matrix (§7), a memory budget (§10), a benchmark matrix
(§16) and a roadmap. It was based on OpenBA's own source, Android measurements, VitaSDK headers, VkVita and
CapUnlocker. This pass asks a narrower question: **what do other shipped Vita ports know that the design does not?**

The brief asked for five new documents. Four of them (a compatibility matrix, an optimisation plan, a benchmark
plan and a dependency audit) would mostly repeat sections that already exist in the design, and two copies would
drift apart. So this document holds the new evidence: the repository table, the per-subsystem reuse matrix and
the recommendations. The design document's sections were corrected and extended in place:

| Requested document | Where it lives |
|---|---|
| `VITA_ECOSYSTEM_RESEARCH.md` | This file |
| `VITA_COMPATIBILITY_MATRIX.md` | §2 below (subsystem × Vita project), with design §4 and §7 |
| `VITA_OPTIMIZATION_PLAN.md` | Design §9, §10, §11, Appendix B.6, plus §5 below |
| `VITA_BENCHMARK_PLAN.md` | Design §16, including the profiling workflow added from this research |
| `VITA_DEPENDENCY_AUDIT.md` | Design §4, plus the licence findings of §1.2 below |

## 1. Repositories inspected

### 1.1 Inspection table

| Repository | Access | Commit (date) | Source inspected | Relevant files and functions | Licence | Relevance to OpenBA |
|---|---|---|---|---|---|---|
| [DrDecki/VkVita](https://github.com/DrDecki/vkvita) | OK | `a20c565` (2026-11-17) | Yes, the parts the design uses | `src/vkv_draw.c` (instancing loop), `vkv_shader.c` (`vkv_load_cached`, GXP cache `%08x_v/f.gxp`), `vkv_image.c:331` (`sceGxmTextureInitSwizzled` / `Linear`), `vkv_swapchain.c:142` (`sceGxmDisplayQueueAddEntry`), `vkv_spirv*.c`, `vkv_spirv_cg.c`, `vkv_spirv_lower.c`, `tools/spirv2cg.c`, `tests/spirv/difftest.py`, `tests/host/mock_sce.c` | **GPL-3.0-or-later** (every `src/` file's SPDX line; README "License") | High: bring-up renderer and the SPIR-V → Cg translator |
| [DrDecki/vkQuake2-Vita](https://github.com/DrDecki/vkquake2-vita) | OK | `b476126` (2026-11-18) | Partial: `vita/` | `vita/sys_vita.c:43-44` (160 MiB newlib heap, 8 MiB main stack), `:458-461` (clocks 444/222/222/166), `snd_vita.c:89` (audio thread priority `0x10000100`), `vita/host/mock_port.c` + `build_host.sh` (Vita API mock for building on a PC), `boot_vita.c` | GPL-2.0 (Quake II) | Medium: the reference VkVita client; host-mock pattern |
| [Rinnegatamante/vitaGL](https://github.com/Rinnegatamante/vitaGL) | OK | `a226645` (2026-11-30) | Partial: memory, shader cache, display, debug | `source/utils/mem_utils.c:438` `vgl_mem_init` (pools in CDRAM, USER_RW, PHYCONT, CDIALOG with `sceClibMspace`), `custom_shaders.c:2125` (GXP cache keyed by xxHash, `%s/v/%02X/%016llX.gxp`), `gxm.c:284,617` (`sceDisplayWaitVblankStartMulti`), `gxm.c:365-380` (Razor capture, `sceRazorGpuCaptureEnableSalvage`), `debug.c` (Razor live metrics, DevKit only), `utils/texture_swizzler.cpp` | LGPL-3.0 (`COPYING.LESSER`) | Medium: memory-partition and shader-cache patterns; not a renderer for OpenBA |
| [TheXTech/TheXTech](https://github.com/TheXTech/TheXTech) | OK | `1cfbec4` (2026-11-30) | Partial: Vita build and platform files | `cmake/vita_buildprops.cmake` (`ATTRIBUTE2=12`), `cmake/package_vita.cmake` (`vita_create_self … UNSAFE`, `vita_create_vpk`), `src/core/vita/vita_memory.h` (`sceLibcHeapSize`, `_newlib_heap_size_user` = 120 MiB each), `src/control/joystick.cpp:902` (`sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON)`), `lib/AppPath/private/app_path_vita.cpp`, `.github/workflows/vita-ci.yml` (VitaSDK container CI) | GPL-3.0 (some libraries dual MIT) | Medium: CMake and CI pattern for a cross-platform C++ engine |
| [isaacgravenor/source-vita](https://github.com/isaacgravenor/source-vita) | OK | `b161253` (2023-11-16) | Partial: searched for Vita code | **No Vita-specific code outside its SDL submodule** at this commit (no `__vita__` / `__psp2__` in engine or game; `wscript` has no Vita target). Built on the TF2 2018 leak | Source SDK licence over **leaked** code | **None. Do not copy from it** (leaked Valve code). The Source port that actually runs on the Vita is a different repository (below) |
| [Rinnegatamante/vitaET](https://github.com/Rinnegatamante/vitaET) | OK | `c87991d` (2021-07-22) | Partial: `src/psp2/`, `Makefile` | `src/psp2/sys_main.c:42` (158 MiB newlib heap), `:558-561` (clocks), `:565-579` (checks `ur0:data/libshacccg.suprx`, shows `sceMsgDialog`, exits), `:586` (game on a 2 MiB-stack thread), `:545` (`sceKernelPowerTick` keeps the screen awake), `psp2_snd.c:43-77` (raw `sceAudioOut` thread), `Makefile:28-43` (`-ffast-math`, `ATTRIBUTE2=12`) | GPL-3.0 | Medium: start-up checks and user messaging |
| [zm2283145/VitaDebugger](https://github.com/zm2283145/VitaDebugger) | OK | `75432c0` (2026-09-21) | Partial: README, `profiler/` | `profiler/include/vitaprofiler.h` (`vp_zone_begin/end`, `vp_frame_mark`, `vp_counter`, `vp_vita_capture_memory`, `vp_vita_capture_thread`), `profiler/src/vitaprofiler_vita.c` (`sceKernelGetFreeMemorySize`, `sceKernelGetThreadStackFreeSize`), `vitaprofiler_gpu.h` (CPU-side GXM hooks; explicitly *no* GPU timestamps); Perfetto / Chrome-trace export | **None for the project** (README: "a project-wide license has not been selected … do not assume redistribution rights"); `deploy/` has its own | Medium as a **design reference** and an external tool; **not vendorable** |
| [Rinnegatamante/ViBeS](https://github.com/Rinnegatamante/ViBeS) | OK | `4039852` (2022-12-11) | Yes (one file) | `main.c:53` `sceDisplaySetFrameBuf_patched` (frame time = interval between flips via a taiHEN hook), min/max, on-screen graph | GPL-3.0 | High as an **external** retail tool: frame pacing measured outside the game |
| [Grarak/psp2-tooling](https://github.com/Grarak/psp2-tooling) | OK | `3f24c15` (2026-11-21) | Partial | `profile/sampler/psp2prof.c` (whole-system PC sampler through CoreSight `DBGPCSR` on cores 0-2), `pgo/build-profile-rt.sh` + `InstrProfilingPlatformVita.c` (clang PGO runtime for the Vita), `razor/` (Razor GPU live metrics and `.sgx` captures), `RETAIL.md` | GPL-3.0 | High for profiling, **but** it needs DevKit firmware modules that the user must decrypt and supply themselves (3.65 only). Not part of the default workflow |
| [GrapheneCt/CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) | OK | `5698ad6` (2021-11-16) | Yes | `main.c` (`isIllegalAffinity_patched`, offsets `0x114C`, `0x628A` / `0x6222`) | MIT | Plan B of design §9 |
| [tubero64/awesome-playstation-vita](https://github.com/tubero64/awesome-playstation-vita) | OK | `6db0f07` (2025-07-07) | Yes (a list) | Pointed to IOStaging, LowMemMode, ThreadOptimizer, PSVshellPlus, StorageMgr, yamt | none | Discovery only |
| [vitasdk/vita-toolchain](https://github.com/vitasdk/vita-toolchain) | OK | `ae84811` (2026-11-23) | Partial | `cmake_toolchain/vita.cmake` (`vita_create_self`, `vita_create_stubs`, `vita_create_vpk`), `vita.toolchain.cmake` (Release `-O3`; no CPU flags: the compiler's defaults target the A9), `src/vita-mksfoex/vita-mksfoex.c:64-71` (**`ATTRIBUTE2` defaults to `MEM109`**) | MIT-style (`COPYING`) | High: the build path |
| [Rinnegatamante/SDL-Vita](https://github.com/Rinnegatamante/SDL-Vita) | OK | `c3422d2` (2021-02-22), branch `sdl12_gl` | Partial | SDL **1.2** with a GL backend | LGPL-2.1 | **None**: OpenBA uses upstream SDL3, which carries Vita backends |
| [vitasdk-softfp](https://github.com/vitasdk-softfp) | Org reachable (`buildscripts` HEAD `75e0a52`) | — | No (org listing blocked: GitHub API 403) | Soft-float VitaSDK, for loading **prebuilt Android `.so`** (armeabi-v7a is softfp) | — | **None**: OpenBA is built from source → hard-float VitaSDK |
| [Yannis100/vita-port-skill](https://github.com/Yannis100/vita-port-skill) | OK | `8a0a851` (2026-11-18) | Yes: `references/runtime.md`, `measurement.md`; `assets/cpu_placement.{hpp,cpp}` | `cpu_placement.cpp` `probe_fourth_core()` (affinity request then read-back; logs `0x80000025` when absent); runtime §2 (memory modes and heap sizes of shipped ports), §5c (census, 4th core, measured), §6 (clocks, 2-vblank 30 FPS cap), §7b (SD I/O patterns), §10 (32-bit audit), §12-13 (Source/HL2 port) | MIT | High: the most measured notes found; the probe is directly reusable |
| [metalsyntax psvita-porting-wiki](https://metalsyntax.github.io/psvita-porting-wiki/) ([repo](https://github.com/metalsyntax/psvita-porting-wiki)) | OK | `b4af16e` (2026-11-15) | Yes (docs) | `docs/14-base-guide-gl33ntwine.md` (memory partitions: CDRAM 112, USER_RW 256→365, PHYCONT 26 1 MiB-aligned, CDLG ~8.77, cached vs uncached; param.sfo `ATTRIBUTE2`) | MIT + CC-BY-4.0 | Medium: memory facts, cross-checked against the vita-toolchain source |
| [GrapheneCt/LowMemMode](https://github.com/GrapheneCt/LowMemMode) | OK | `2a4b084` (2020-04-20) | Yes | Hooks SceShell's memory-budget check so *another* app can launch while a big-memory app is suspended | MIT (per README; no file) | **None** for OpenBA itself |
| [GrapheneCt/ThreadOptimizer](https://github.com/GrapheneCt/ThreadOptimizer) | OK | `db8ec09` (2020-08-15) | Yes | Hooks `sceKernelCreateThreadForUser` to rewrite priority / affinity of **closed** games' threads per a config | MIT | **None**: OpenBA owns its thread creation (the reason the plugin exists does not apply) |
| [GrapheneCt/PSVshellPlus](https://github.com/GrapheneCt/PSVshellPlus) | OK | `b70f1c7` (2023-05-05) | Partial | Kernel `clock.c` (`scePowerSetGpuClockFrequencyInternal`, a 500 MHz CPU profile); HUD with FPS, CPU load per core, memory | MIT | External tool: per-core load and memory HUD on retail |
| bythos14/IOStaging | **Not accessible**: `git clone` asks for credentials (private, renamed or deleted) | — | **No** | Only a [GameBrew listing](https://www.gamebrew.org/wiki/List_of_Vita_plugins) (v1.0, 2023-10-24, "improves sequential I/O speeds") | unknown | **Unverified.** No conclusion about its mechanism or benefit is drawn |
| LargeVegetable/source-engine (branch `vita`) | Not cloned; known **only** through vita-port-skill `runtime.md` §12-13 | — | **No** | Multi-pool memory, engine thread with an 8 MiB stack, render thread on its own core, data-driven Vita config | (leaked-code base) | Reference only, second-hand. Not copied, not cited as inspected |

### 1.2 Licence findings that change the design

1. **VkVita is GPL-3.0-or-later, not MIT.** The repository's `LICENSE` is GPL-3.0, and every `src/*.c` carries
   `SPDX-License-Identifier: GPL-3.0-or-later`. Earlier versions of the design said "MIT"; that was wrong and is
   corrected. OpenBA is GPL-3.0 (`LICENSE`), so vendoring the translator **is still allowed**: GPL-3.0-or-later code
   may be combined into a GPL-3.0 program. The `THIRD_PARTY_NOTICES.md` row must say GPL-3.0-or-later.
2. **vitaShaRK** (which VkVita and vitaGL use to call `libshacccg.suprx`) is **LGPL-3.0** (VkVita README). Linking it
   statically needs the same relink offer as wmadec (AGENTS.md §6).
3. **VitaDebugger has no project licence.** Use it as a tool and as a design reference; copy nothing.
4. **source-vita is leaked Valve code.** Nothing from it may enter OpenBA, not even "as a reference" in a comment.
5. CapUnlocker, vita-port-skill, ThreadOptimizer, LowMemMode, PSVshellPlus and the wiki are MIT; vita-toolchain is
   MIT-style. Small pieces (for example the fourth-core probe pattern) can be adapted with attribution.

## 2. OpenBA subsystem × Vita ecosystem matrix

What OpenBA has [S], what blocks it on the Vita, who solved it already [F], and the recommendation.

| Subsystem | OpenBA today | Vita incompatibility | Existing Vita project | Reusable | Modification | Performance note | Recommendation |
|---|---|---|---|---|---|---|---|
| **Graphics** | 12-class companion seam; DX11, Metal, Vulkan backends (`src/render/`) | No Vulkan driver; GXM only | VkVita (Vulkan 1.0 over GXM), vkQuake2 (client), vitaGL (GL over GXM) | VkVita as a dependency for bring-up | Vulkan "1.0 path" (design §7) | VkVita: one GXM draw per instance (`vkv_draw.c`) | Bring-up on VkVita; **ship native GXM** in `src/render/gxm/` on the existing seam (no new abstraction) |
| **Shaders** | Retail DXBC → SPIR-V at load (dxbc-spirv), cached | GXM wants Cg-compiled GXP; compiler is Sony's `libshacccg.suprx` | VkVita `vkv_spirv_cg.c` + `vkv_spirv_lower.c`; `tools/spirv2cg.c` (host build); `tests/spirv/difftest.py` (renders SPIR-V vs translated Cg on lavapipe and compares pixels) | **Translator: vendor (GPL-3.0-or-later). Difftest method: adapt** for Experiment 1 | SPIR-V rewrites for failing constructs | Compile once, cache | Reuse the translator and its difftest; cache GXP per user like vitaGL / VkVita |
| **Shader cache** | Derived-data cache (`src/ext/derived_cache/`), keyed by DXBC hash + converter fingerprint | Path and format | vitaGL `custom_shaders.c:2125` (xxHash, 256 sub-directories), VkVita `vkv_shader.c:80` | Pattern | Key = DXBC hash + translator version + `libshacccg` version | Avoids minutes of compile at boot | Keep OpenBA's cache; add sub-directory fan-out (FAT directories slow down with many files [A]) |
| **Textures** | BC1/3/4 from packages; decoded or transcoded per backend; `ext.texture_quality` | None for BC (GXM UBC1-5); power-of-two rule | VkVita `vkv_image.c:331` (swizzled when allowed); vitaGL `texture_swizzler.cpp` | Pattern | Upload BC as UBC; swizzled layout | Swizzled sampling is faster than linear [A] | Native BC, swizzled; Vita quality tiers |
| **Audio** | SDL3 audio, `audio_feed.cpp`; xWMA decoded with wmadec | None with SDL3's Vita backend | vitaET / vkQuake2: raw `sceAudioOut` thread at priority `0x10000100`, 64 KiB stack | No (SDL3 covers it) | Decode one-shots on demand (design §10) | Audio thread sleeps in `sceAudioOutOutput` | Keep SDL3. Pin the SDL audio thread to the core Plan A gives it |
| **Input** | SDL3 events; engine joystick channel unused | Enter button is Circle on Japanese consoles | TheXTech `joystick.cpp:902` (`sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON)`) | Pattern | `ext.gamepad` swaps ✕/○ from the system setting | — | Add the enter-button swap to design §12 |
| **Filesystem** | `Platform::File*`, map with handle-read fallback | No `mmap`; `app0:` read-only; card ~10 MB/s [vita-port-skill §7b, unmeasured here] | VitaKotor2 patterns via vita-port-skill §7b: `sceIoPread`, RAM caches, saved read-ahead index | Patterns | Vita file twin uses `sceIoPread`; package directory cached in RAM | Seek-heavy reads are the cost | Handle reads with `sceIoPread`; measure (U11) |
| **Memory** | Retail allocator over 512 MB reserve/commit ranges | No user reserve/commit; MAIN 256 MiB default | vita-mksfoex `ATTRIBUTE2` (MEM109 → 365 MiB); vitaGL `vgl_mem_init` (PHYCONT 26 MiB, CDIALOG ~8.77 MiB as extra pools); kubridge `MemReserve/Commit` (3.60/3.65 offsets only) | Pattern | Allocator seam over committed memblocks; optional PHYCONT/CDLG pools | Use `USER_RW` (cached) for CPU data | **MEM109 + memblock ranges**; do **not** depend on kubridge |
| **Threading** | `Platform::Thread*`, roster from physical cores | Affinity, priority, stack size only through `sceKernelCreateThread` | vita-port-skill `cpu_placement.cpp` (census, placement, 4th-core probe); KOTOR II pinning and GL worker (skill §5b) | **Probe: adapt (MIT)** | Vita thread twin with explicit mask, priority, stack | KOTOR II: record on the game thread, replay on its own core = OpenBA's `ext.render_pipe` | Plan A pinning (design §9.5); probe-then-use the 4th core |
| **Synchronisation** | `Platform::` mutex/event/semaphore; spin-then-block in places | Priority scheduler: spinning starves a same-core peer | vitaGL `sceKernelLwMutex` / `sceKernelCreateSema`; pthread-embedded works | Pattern | LwMutex for mutexes, EventFlag / Sema for events | Block quickly | Short spins only; never spin across cores pinned to one mask |
| **Timers** | `Platform::Time` | — | `sceKernelGetProcessTimeWide` (µs), used by every port | Direct | — | — | Process clock for frame and sim timing |
| **Compression** | Custom LZ, pure C | None | — | — | — | Pure CPU; runs on load threads | Unchanged |
| **Asset loading** | Package reads, decode-ahead, async create | Slow card, 3 cores | VitaKotor2 (skill §7b) saved read index: title load 34 s → 24 s | Pattern | Record the first boot's read order, replay as read-ahead | Biggest load-time lever after caching | Phase 5 experiment, measured first |
| **Save games** | Field-by-field serializer, retail format | Card wear; suspend mid-write | THUG (skill §7): saves apart from data | Pattern | `ux0:data/OpenBA/Documents/Banished/Save/` kept apart from `WinData/` and `cache/` | — | As design §15; temp file then rename |
| **Logging** | `printf` stripped; stderr lines ship | Each line is a card write | HL2 port: deep logging behind a flag, rotated boot logs (skill §13) | Pattern | — | — | Keep OpenBA's rules (AGENTS.md §3); rotate `logs/` |
| **Lifecycle** | `Platform::App*` hooks | Suspend/resume; screen dimming; missing `libshacccg` | vitaET `sys_main.c:545` (`sceKernelPowerTick`), `:565-579` (`sceMsgDialog` when `libshacccg.suprx` is missing) | Pattern | Vita app twin: power tick while running; system dialog for fatal set-up errors | — | Adopt both |
| **Build** | CMake + Ninja; four CI jobs | VitaSDK toolchain, VPK packaging | vita-toolchain `vita.cmake` macros; TheXTech `package_vita.cmake` + container CI | Direct (toolchain), pattern (CI) | `cmake/vita.toolchain.cmake` include; a VitaSDK container job | — | Copy the *pattern*, not TheXTech's flags (`-ffast-math` is wrong for OpenBA) |
| **Host testing** | Linux `unit` | Vita APIs absent on a PC | vkQuake2 `vita/host/mock_port.c`; VkVita `tests/host/mock_sce.c` | Pattern | A small `sce*` mock so `src/platform/vita/` compiles and unit-tests on Linux | Catches platform-twin bugs without a console | Add to Phase 2 |

## 3. Rendering research: what the three routes already demonstrate

| Capability | A. VkVita (+ OpenBA Vulkan) | B. Native GXM | C. vitaGL |
|---|---|---|---|
| Shipped client | vkQuake2 (Vulkan renderer, 4x MSAA) | SDL3 `render/vitagxm` (2D), every vitaGL-based port underneath | Dozens of ports (Quake II GL, Halo CE, KOTOR II, HL2) |
| Shader path | SPIR-V → Cg (in-repo translator) → GXP | Whatever the backend chooses: **reuse VkVita's translator** | GLSL → Cg (vitaGL's own) → GXP |
| GXP cache | `vkv_shader.c` (hash → file) | Own (OpenBA's derived cache) | `custom_shaders.c` (xxHash, fan-out) |
| Instancing | Emulated, per-instance draw (`vkv_draw.c`) | `sceGxmDrawInstanced` [F, `gxm.h`] | Depends on GL path |
| Texture layout | Swizzled when the usage allows (`vkv_image.c:86-90`) | Free choice | Swizzler in `utils/` |
| Memory pools | VkVita memory types over memblocks | Free choice | `vgl_mem_init`: CDRAM, RAM, PHYCONT, CDLG pools |
| Frame pacing | Display queue (`sceGxmDisplayQueueAddEntry`) | Same API | `sceDisplayWaitVblankStartMulti(interval)` |
| GPU profiling | — | Razor capture works on retail (vitaGL `HAVE_RAZOR`: loads the capture module, `sceRazorGpuCaptureEnableSalvage`) | Same; live metrics need a DevKit (`HAVE_DEVKIT`) |

Conclusions, unchanged in direction from the design but now better supported:

- **No new abstraction.** All three routes plug into OpenBA's existing companion seam; vitaGL would need a GL
  backend OpenBA does not have, so it stays out.
- **Reuse, concretely:** VkVita's translator and difftest (GPL-3.0-or-later), vitaGL's cache layout and memory-pool
  idea (pattern only: LGPL code is not copied), VkVita's swizzle rule.
- **The KOTOR II measurement supports `ext.render_pipe`'s design on the Vita**: recording API work on the game
  thread and replaying it on another core took the game thread from ~8 ms to ~4.5 ms of GL work per frame
  (vita-port-skill §5b, second-hand). OpenBA already splits main thread and emit thread that way.

## 4. CPU, threads and the fourth core

Findings that refine design §9:

1. **The fourth core is detected by trying.** There is no query API. Ask for `USER_0 | SYSTEM`, read the mask back,
   restore it. Without a plugin the call returns `0x80000025` (`SCE_KERNEL_ERROR_ILLEGAL_CPU_MASK`) and the mask
   stays `0x70000`, measured on hardware by the vita-port-skill author (`cpu_placement.cpp` `probe_fourth_core`, MIT).
   The arm with CapUnlocker active is still unmeasured there. OpenBA's `cpu_vita.cpp` adopts this probe and logs the
   raw numbers.
2. **Threads are unpinned unless pinned** (main thread mask `0x70000` measured). Every OpenBA thread gets an explicit
   mask, and a census (a registry, because the Vita cannot enumerate threads) is logged at boot.
3. **Priorities:** user range about 64-191, lower is higher; shipped ports run game threads at 64-127 and audio one
   step above default (`0x10000100` in vkQuake2 and vitaET). [F, second-hand for the range]
4. **ThreadOptimizer and LowMemMode are not useful to OpenBA:** they exist to change closed games and the shell. OpenBA
   sets its own thread attributes.
5. **Clocks:** every inspected port sets **CPU 444, bus 222, GPU 222, crossbar 166 MHz**
   (`vkquake2-vita/vita/sys_vita.c:458-461`, `vitaET/src/psp2/sys_main.c:558-561`). The design said only CPU 444;
   the GPU and bus clocks matter for a GPU-heavy forest view. 500 MHz CPU needs a kernel plugin (PSVshellPlus) and
   is not assumed.
6. **`-ffast-math` is common in Vita ports** (TheXTech `CMakeLists.txt:357`, vitaET `Makefile:29`). OpenBA must
   **not** use it: it breaks bit-identical simulation (design §5.5).

The recommended architecture is unchanged: three-core Plan A, a probed Plan B, no dedicated simulation thread
separate from the main thread (the simulation and draw preparation stay on core 0, as retail orders them), the
path worker kept, a fork-join pool for loads only, and background asset creation.

## 5. Memory and storage

Facts gathered [F unless noted]:

| Pool | Size | Source |
|---|---|---|
| MAIN (`USER_RW`), default | 256 MiB | wiki `14-base-guide`; vita-port-skill §2 |
| MAIN with `ATTRIBUTE2` MEM29 / MEM77 / **MEM109** | 285 / 333 / **365 MiB** | `vita-mksfoex.c:64-66` (bit values); sizes from the wiki and skill |
| `vita-mksfoex` default | **MEM109** (`g_defaults`, line 71) | vita-toolchain `ae84811`. Set it explicitly anyway: older tools default differently [A] |
| PHYCONT | 26 MiB, 1 MiB-aligned, cached or uncached | wiki; vitaGL `mem_utils.c:424,477` |
| CDIALOG | ~8.77 MiB, usable when the app shows no common dialog at that time | wiki; vitaGL `mem_utils.c:483` |
| CDRAM | 112 MiB (16 MiB reserved) | wiki |

So an application can reach roughly **365 + 26 + 8 ≈ 399 MiB** of main memory plus 112 MiB CDRAM, if it manages
PHYCONT and CDLG pools itself, as vitaGL does. The design's budgets (§10.3) assumed 365 MiB at most; the
Aggressive column now has headroom.

What shipped ports do with it (second-hand, vita-port-skill §2 and §12): newlib heaps of 120-232 MiB, plus a
separate arena for large blocks (HL2: 72 MiB for allocations ≥256 KiB via `sceClibMspaceCreate`; KOTOR II: 64 MiB of
8 MiB segments). OpenBA's engine allocator already separates large ranges, so the Vita seam is: a modest newlib
heap (C++ runtime and third-party code), the engine allocator's ranges as committed memblocks, and the save/load
buffers fixed at start.

Storage:

- The memory card reads about **10 MB/s**, seek-heavy [vita-port-skill §7b; unmeasured here, U11].
- **IOStaging could not be inspected** (repository not public). Its claimed benefit, faster sequential reads, is what
  OpenBA's read-ahead gives in its own code, without a dependency. Do not depend on it. If a player installs it,
  the read benchmark (U11) shows the difference.
- StorageMgr / yamt (SD2Vita mounting) are the player's choice; OpenBA only needs `ux0:` to resolve.

## 6. Benchmarking and profiling: which tools work where

| Tool | Hardware | Extra requirement | Measures | Use for OpenBA |
|---|---|---|---|---|
| OpenBA's own instruments (SIMPROF phases, `[Stress::hash]`, frame-time lines, boot memory lines) | Any | None | Sim phases, hashes, frame times | **Primary.** Already the desktop and Android method |
| ViBeS (GPL-3.0, `ViBeS.suprx`) | Retail | taiHEN (homebrew needs nothing else) | Frame time between flips, min/max, graph | External check of pacing that the game cannot fake |
| PSVshellPlus (MIT) | Retail | Kernel + shell plugins | FPS, **per-core CPU load**, memory | Core-placement checks, Plan A vs B |
| VitaDebugger profiler (`libvitaprofiler.a`, no licence) | Retail 3.65 | Link the library; TCP on a private LAN | Zones, counters, frame marks, memory and thread snapshots → Perfetto | **Not linked into OpenBA** (no licence). Its trace format is the model for an OpenBA zone export, written independently |
| VitaDebugger GDB stub | Retail 3.65 | Kubridge | Breakpoints, faults, memory | Crash debugging in development builds only |
| vitaGL-style Razor capture (`sceRazorGpuCaptureEnableSalvage`) | Retail | Razor capture module available | GPU frame capture after a crash | Optional GPU debugging |
| psp2-tooling `psp2prof` (CoreSight PC sampling, all cores), Razor live metrics, clang PGO | DevKit, or retail 3.65 with `retail-cp` | **DevKit firmware modules decrypted by the user**; PCH-2000 tested | True CPU hotspots, GPU counters, PGO profiles | Advanced, optional. Never required by the build or the docs' gates |
| Vita3K (emulator) | PC | — | Draw counts, correctness | Shapes and correctness only: "do not quote a Vita3K timing win" (vita-port-skill `measurement.md` §1) |

**CPU-, GPU- or memory-bound?** On the device:

- **CPU-bound:** the main-thread frame time exceeds 33 ms while the render thread waits.
- **GPU-bound:** the render thread waits on GXM notifications, or the display queue backs up.
- **Memory-bound:** `sceKernelGetFreeMemorySize` falls, or the allocator's largest-free-block heartbeat shrinks.

All three come from OpenBA's own lines. ViBeS and PSVshellPlus cross-check from outside the game.

## 7. Reuse versus rewrite

| Project / component | Classification | Note |
|---|---|---|
| VkVita library (bring-up renderer) | **Directly reusable** (as a dependency, GPL-3.0-or-later) | Phase 3 only |
| VkVita `vkv_spirv*.c`, `vkv_spirv_cg.c`, `vkv_spirv_lower.c` | **Adaptable with minor changes** (vendored, GPL-3.0-or-later) | Hosted build already exists (`tools/spirv2cg.c`) |
| VkVita `tests/spirv/difftest.py` method | **Adaptable** | Basis of Experiment 1's correctness half |
| vita-toolchain CMake macros | **Directly reusable** (it is the SDK) | Do not duplicate them |
| SDL3 Vita backends (already in `third_party/SDL`) | **Directly reusable** | Audio, joystick, touch |
| vita-port-skill `probe_fourth_core` | **Adaptable** (MIT, a dozen lines) | Attribute in the file header |
| vitaGL memory pools, shader cache layout | **Architectural reference** (LGPL; not copied) | |
| vkQuake2 / VkVita host mocks | **Architectural reference** | Write OpenBA's own minimal mock |
| TheXTech build and CI | **Architectural reference** | Not its `-ffast-math` |
| vitaET start-up checks | **Architectural reference** | Power tick, libshacccg dialog |
| ViBeS, PSVshellPlus | **Benchmarking reference** (external tools) | |
| VitaDebugger | **Benchmarking reference** (no licence) | |
| psp2-tooling | **Benchmarking reference** (needs DevKit modules) | |
| CapUnlocker | **Optional runtime dependency, never required** | Plan B |
| vitaGL as a renderer | **Unnecessary** | |
| SDL-Vita (SDL 1.2), vitasdk-softfp, LowMemMode, ThreadOptimizer | **Unnecessary** | |
| source-vita | **Incompatible** (leaked code; no Vita port at the inspected commit) | |
| IOStaging | **Unverified** (not accessible) | |

## 8. Final recommendation

### 8.1 The ten most valuable projects for OpenBA

1. **VkVita**: bring-up renderer, SPIR-V → Cg translator, translation difftest.
2. **vita-toolchain**: the build (`vita.cmake`, `vita-mksfoex` memory mode).
3. **vita-port-skill**: measured runtime notes and the fourth-core probe.
4. **SDL3 (Vita backends)**: input, touch, audio, already vendored.
5. **vkQuake2-Vita**: the one real VkVita client; heap, stack, clocks and host-mock patterns.
6. **vitaGL**: memory pools (PHYCONT/CDLG), GXP cache, Razor hooks, as references.
7. **CapUnlocker**: the fourth core, Plan B.
8. **ViBeS**: external frame-time measurement on retail.
9. **TheXTech**: CMake/VPK/CI layout of a cross-platform C++ engine.
10. **vitaET**: start-up checks and user messaging.

### 8.2 The five optimisations to do first

1. **The extended memory mode and a memblock-backed allocator seam** (MEM109; PHYCONT/CDLG pools only if measured necessary).
2. **Clocks at 444 / 222 / 222 / 166** at boot, logged with the `scePowerGet*` read-back.
3. **Explicit thread placement with a census and the fourth-core probe** (Plan A; Plan B when the probe passes).
4. **Native instancing and swizzled BC textures** in the GXM backend (the VkVita gap).
5. **Package I/O with `sceIoPread`, a RAM package directory and recorded read-ahead**, measured first.

Rendering-profile work (view distance, shadows) and NEON culling follow, by measurement (design §11, Appendix B.6).

### 8.3 Architecture summary

- **Graphics:** VkVita for bring-up; native GXM on OpenBA's companion seam for release; VkVita's translator vendored.
- **CPU and threads:** three cores pinned (main + sim + draw preparation; render emit; path worker, audio and
  loading). A probed fourth core for path search, loading, audio decode and save compression. Two vblanks per
  frame for a steady 30.
- **Memory:** MEM109; engine allocator ranges as committed memblocks; modest newlib heap; fixed save buffers; BC
  textures kept compressed with quality tiers; one-shot sounds kept as xWMA.
- **Profiling:** OpenBA's own instruments first; ViBeS and PSVshellPlus as outside checks; psp2-tooling only for
  developers who have the DevKit modules.

### 8.4 Existing code to reuse

VkVita (bring-up library, translator, difftest), the vita-toolchain macros, the SDL3 Vita backends, the
vita-port-skill fourth-core probe (adapted), dxbc-spirv and the rest of OpenBA's current pipeline.

### 8.5 Components that must be written for OpenBA

- `src/platform/vita/*`: the platform twins.
- `src/render/gxm/`: the GXM backend.
- `src/render/null/`: the null backend.
- The ILP32 changes.
- `ext.gamepad` and the Vita UI scale.
- `ext.vita_profile`.
- The memblock allocator seam.
- The package read-ahead.
- A small `sce*` host mock for Linux CI.
- The shader census tool (Experiment 1).
- The headless simulation benchmark (Experiment 2).
- VPK packaging with OpenBA's own LiveArea art.
