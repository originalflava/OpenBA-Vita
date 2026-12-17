# OpenBA on the PlayStation Vita: feasibility study and engineering design

NOT RETAIL. A design document, not a status page: nothing described here is built yet.
Companion task list: [`PORTING_VITA_TASKS.md`](PORTING_VITA_TASKS.md). Evidence from other Vita projects' source, and
the reuse and licence findings: [`VITA_ECOSYSTEM_RESEARCH.md`](VITA_ECOSYSTEM_RESEARCH.md).

Investigated against OpenBA `main` at `fc75705` (2026-12-03, release line v1.0.4, CMake `VERSION 1.0.4`),
VkVita `a20c565` (2026-11-17), vkQuake2-vita (DrDecki, `main`), vitaGL `a226645` (2026-11-30),
vita-headers (`main`), CapUnlocker (GrapheneCt, `main`), SDL3 as pinned in `third_party/SDL` (`829a65d`).

## How to read this document

Every claim carries one of these tags. Where a number has no tag it is a budget or a target, not a fact.

| Tag | Meaning |
|---|---|
| **[F]** | Confirmed fact from an external source: a vendor header, a library's own source or documentation |
| **[S]** | Source-code finding in the OpenBA tree (file and line given) |
| **[M]** | Measured in this investigation (method given) or measured by an existing OpenBA document (cited) |
| **[A]** | Engineering assumption: reasoned, not measured; says what would change it |
| **[H]** | Unverified hypothesis: plausible, needs the named experiment before anything relies on it |

What was measured in this investigation (no Vita hardware was available; the session ran on a 4-core x86-64
Linux container):

1. **ARMv7 compile probe [M].** Every OpenBA translation unit under `src/` (1,539 compile entries, from the
   Linux `compile_commands.json`) compiled with `arm-linux-gnueabihf-g++ 13.3 -mcpu=cortex-a9 -mfpu=neon
   -mfloat-abi=hard -mthumb -fsyntax-only`. That compiler has the same ILP32 / AAPCS-VFP data model and the same
   Cortex-A9 target as VitaSDK's `arm-vita-eabi-gcc`; it differs in the C library (glibc, not newlib), so it
   proves the C++ and the data model, not the Vita libc. The 66 vendored C / C++ translation units
   (dxbc-spirv, wmadec, FreeType) were probed the same way.
2. **ARMv7 unit-test run [M].** The whole `unit` target cross-built for ARMv7 hard-float with the x64 layout pins
   disabled for the experiment only (a forced include turning `static_assert` into a no-op; never proposed for
   the tree), then every one of the 2,598 tests run in its own `qemu-arm` process. Results in §5.4.
3. **Source audits [S]** listed in each section, and the existing Android / desktop measurements already in the
   tree (`docs/android/P13_*.md`, `perf/baselines/*.csv`), which are the only real performance data on ARM that
   exist for OpenBA today.

What could not be measured: anything on a real Vita (CPU time, GPU time, memory, shader compilation), anything
that needs the retail data (no `WinData/*.pkg` was available, by design: OpenBA ships none). Those are the
first experiments of the roadmap (§20).

---

## 1. Executive feasibility verdict

**Question: can OpenBA realistically be ported to the PS Vita as a playable Banished experience at a stable
30 FPS?**

**Short answer: a recognisable, playable, save-compatible Banished on the Vita is realistic. A locked 30 FPS
for the whole game is not supported by the evidence. A locked 30 FPS for small and early-mid settlements is
plausible but unproven, and needs a native GXM renderer plus a Vita render profile to get there. Large
late-game towns will not hold 30 FPS at 1x speed on the Vita's CPU; there the game degrades gracefully: the
simulation slows below real time and stays correct.**

The reasoning, in order of how much it decides:

1. **The code ports. This is the good news, and it is measured.** The engine was written as x64-layout-faithful C++,
   but it no longer *depends* on that layout at run time: virtual calls are ordinary C++ dispatch
   (`src/engine/object/VSlot.h` says so), the package and save formats go through a field-by-field binary
   serializer (`src/engine/io/Serializer.h`), and raw byte blobs hold only plain data (vertices, PCM, pixels). The
   ARMv7 compile probe found that apart from the x64 layout `static_assert`s, **only 3 real portability defects
   exist in 1,539 translation units** (§5). The unit tests then *ran* on ARMv7 under emulation:
   2,170 of 2,598 pass, and every failure that was read is a layout check, a slot-decoding defect, or one
   identified ILP32 class: collection cores with a fixed 8-byte element (§5.4).
   The x64 layout pins (7,945 `static_assert`s in `src/`) need a mechanical, reviewable change. About 420
   already-tagged raw casts need reading (§5.4.2). That is work, not a rewrite.
2. **The CPU is the hard limit, and the gap is large.** The Vita's Cortex-A9 cores run at 444 MHz for homebrew.
   OpenBA's own phone measurements on a Galaxy S10 (Cortex-A76 at ~2.2-2.4 GHz) put the main thread at
   **5.6 ms per frame in a small 1x town and 14.3 ms in the 800-citizen stress town** [M, `P13_PROFILE.md` §3, §8].
   An A9 at 444 MHz is roughly **12-20x slower** single-threaded than that A76 [A, §9.1]. Projected without
   Vita work, a small town's main thread is ~70-110 ms per frame: **9-14 FPS**, before any optimisation. Getting
   to 33.3 ms needs a 2.5-4x cut in per-frame CPU work, from culling scope, instanced drawing, a native GXM
   renderer and core placement. None of it may change simulation results. That is a real engineering effort,
   and a reasonable target for small and medium towns; it is not available for an 800-citizen town.
3. **The simulation is already decoupled from rendering, and that is what makes graceful degradation free.**
   `Engine::MainLoop::Frame` is a fixed-timestep accumulator: one simulation step is 1/60 s, a frame takes at
   most 1/15 s of steps, and anything beyond is dropped [S, `src/engine/engine/engine.cpp:196-197`,
   `mainloop_frame.cpp:293-310`]. At 30 FPS a frame runs exactly two steps; the simulation keeps its intended
   tick rate and its exact behaviour. When the Vita cannot keep up, the game runs slower than real time but
   *identically*, which is what a city builder should do. Speeds 5x / 10x will be "as fast as the Vita can"
   in all but the smallest towns.
4. **Memory is the second hard limit and is not yet measured.** OpenBA's arm64 Android build holds ~190 MB of
   CPU memory at the main menu and ~265 MB in the stress town, plus GPU memory [M, `P13_PROFILE.md` §6]. The
   Vita gives an application 256 MiB of main RAM by default and **365 MiB in the MEM109 memory mode** (the
   `param.sfo` `ATTRIBUTE2` value `vita-mksfoex` writes by default), plus about 26 MiB PHYCONT, ~8.8 MiB CDLG and
   112 MiB CDRAM [F, `vita-mksfoex.c:64-71`, porting wiki; research §5]. Free memory at run time is still to be
   measured (U4). ILP32 halves every pointer, GXM samples the
   retail BC textures natively (no RGBA8 decode), and 44 MB of decoded sound can stay compressed. A balanced
   budget closes on paper (§10), but it has to be measured on the device in Phase 2 / 5.
5. **Graphics: native GXM, not VkVita, for the shipped renderer.** VkVita is real and impressive (Vulkan 1.0
   subset, vkQuake2 runs on it), and OpenBA's Vulkan 1.1 path is close to what it offers. But VkVita emulates
   instancing with **one `sceGxmDraw` and one uniform upload per instance** [F, `vkvita/src/vkv_draw.c`], records
   then replays every command on the CPU at submit, and does copies and blits on the CPU. Banished's forests are
   instanced. On a CPU-bound target those costs land on the critical path. A native GXM backend implementing
   OpenBA's existing 12-class companion seam (the same seam DX11, Metal and Vulkan implement) is about the
   size of the Metal backend (6,000 lines) and can use `sceGxmDrawInstanced` and precomputed draws. VkVita
   stays useful twice: as the **fastest route to a first image** (Phase 3) and as the source of an
   **SPIR-V to Cg translator** (GPL-3.0-or-later, compatible with OpenBA's GPL-3.0) that the GXM backend reuses
   (§6, §8).
6. **Shaders are the riskiest unknown.** OpenBA ships no shaders: it converts the player's retail DXBC at load
   (DXBC → SPIR-V with dxbc-spirv). The Vita adds SPIR-V → Cg → GXP, and the Cg compile needs Sony's
   `libshacccg.suprx`, which the player extracts themselves (as every vitaGL port already requires). Compiled
   GXP can only be cached on the player's own memory card, never shipped (AGENTS.md §1). Whether every retail
   shader survives the SPIR-V → Cg translation (integer ops, bit casts, varying counts, the shadow comparison)
   cannot be known without the retail data. It is the **first** experiment (§20) because it can be run on a PC.
7. **The fourth core helps but must not be required.** Ordinary homebrew gets three cores; the fourth is
   reserved for the system and is unlocked only by a taiHEN kernel plugin (CapUnlocker or ReSys12) [F]. The
   design works on three cores and gives the fourth to background work (path search, asset creation, audio,
   save compression) when it is present (§9).

**What would make this verdict wrong, either way:** the Phase 6 sim benchmark (ms per simulation step on the
Vita for 50 / 150 / 300 / 800-citizen saves) and the Phase 3 draw benchmark (main-thread draw preparation and
GXM submission time for a forest view). If the measured A9 factor is nearer 10x than 20x, medium towns are
safe; if it is above 20x, only small towns are. Nothing in this document guarantees a citizen count before
those two numbers exist.

**First Vita measurement (2026-12-16) [M]:** the 150-citizen stress town ran on a PS Vita (three cores, null
backend) at **5.5 ms per simulation iteration** (about 4.0 ms without the once-a-frame interface phase): under
G3's 8 ms line, so the 30 FPS track stands for the simulation (provisional: `PORTING_VITA_TASKS.md` V3-5). The
same run confirms the other half of the prediction above: **draw preparation costs 81–97 ms of main-thread CPU
per frame** before anything reaches a GPU. Draw preparation, not the simulation, decides the Vita's frame rate
(§9.2).

### 1.1 The hardest obstacles, ranked

| # | Obstacle | Why it is hard | Mitigation | Residual risk |
|---|---|---|---|---|
| 1 | **CPU throughput** (Cortex-A9 @ 444 MHz) | 12-20x slower per core than the measured phone; draw preparation alone is several phone-milliseconds | Core placement, GXM instancing, Vita render profile (view distance, shadow budget), cache-friendly culling; never simulation changes | **High**: large towns stay below 30 FPS |
| 2 | **Retail shaders through SPIR-V → Cg → GXP** | Unknown constructs; runtime compiler needs the player's `libshacccg.suprx`; compile time on device | Offline audit on PC first; per-shader rewrite passes (the tree already has `shader_rewrites.cpp`); on-card GXP cache | **High until Experiment 1 runs** |
| 3 | **Memory** (≈256-365 MB main + ≈112 MB CDRAM) | Android CPU-side footprint already ~190-265 MB at 64-bit | ILP32 pointer halving, compressed audio, native BC textures, Vita texture quality, allocator sized for the device | **Medium**: needs device measurement |
| 4 | **The x64 layout pins** | 7,945 `static_assert`s plus layout checks in unit tests; maintainers rely on them | One macro, applied mechanically, keeps every pin on LP64 and turns allocation-size pins into `<=` checks on ILP32 (§5.3) | **Low** technically, **medium** socially (needs maintainer buy-in) |
| 5 | **No reserve/commit virtual memory** | Engine allocator reserves 512 MB ranges and commits pages on demand | Vita allocator seam over fixed memblocks; range size is a platform parameter | **Low** |
| 6 | **Native GXM backend effort** | New renderer, ~6-9k lines | Port the Metal backend's structure; reuse `src/render/common` | **Medium** (effort, not feasibility) |

### 1.2 The smallest experiment that would prove the project viable

**A two-part go / no-go, both runnable before any Vita renderer exists:**

- **Experiment 1 (PC, one or two days, needs the player's own data):** a host tool that pushes every retail
  shader through the chain DXBC → SPIR-V (OpenBA's existing converter) → Cg (VkVita's `spirv2cg`, GPL-3.0-or-later) and
  reports per shader: success, the constructs that failed, varying and texture-unit counts. **Pass = every
  shader translates, or every failure is in a known rewrite class.**
- **Experiment 2 (Vita, the real proof):** a headless `OpenBA` build for the Vita (null render backend, Appendix B.9)
  that mounts the player's `WinData`, loads one reference save per size class (50, 150, 300, 800 citizens),
  runs 3,600 simulation steps with no rendering, and prints: **ms per simulation step**, peak heap, and
  `[Stress::hash]`-style world hashes that must equal the same run on desktop. **Pass = hashes equal (ARMv7
  correctness and save compatibility proved) and a 150-citizen step under 8 ms on one core** (two steps per
  frame then leave ≥17 ms for draw preparation on the main thread).

If both pass, the project is viable and the remaining risk is effort. If Experiment 2 shows a 150-citizen
step above ~12 ms, 30 FPS is out of reach for anything but founding towns, and the project should target
"playable at 20-30 FPS" instead. That is still worth shipping, but it is a different promise.

---

## 2. Hardware constraints

| Item | PCH-1000 / PCH-2000 | Tag | Consequence for OpenBA |
|---|---|---|---|
| CPU | 4x ARM Cortex-A9 MPCore, ARMv7-A, Thumb-2, VFPv3, NEON | [F] | ILP32; NEON is 64/128-bit SIMD without AArch64's horizontal ops; no FMA in VFPv3 (helps determinism) |
| Clock | CPU 333 MHz default, 444 MHz max for applications; every inspected port sets **CPU 444 / bus 222 / GPU 222 / crossbar 166 MHz** | [F] vita-headers `power.h:197-224`; `vkquake2-vita/vita/sys_vita.c:458-461`, `vitaET/src/psp2/sys_main.c:558-561` | Set all four at boot, log the `scePowerGet*` read-back; 500 MHz needs a kernel plugin and is not assumed |
| Cores usable by an application | 3 (`SCE_KERNEL_CPU_MASK_USER_0..2`); the 4th (`..._SYSTEM`, 0x80000) is the system's | [F] `psp2/kernel/cpu.h:17-23` | 3-core baseline; 4th core only via a kernel plugin (§9) |
| L1 / L2 cache | 32 KB + 32 KB L1 per core; shared L2 | [F] for A9 L1; [H] L2 size: verify on device | Cache-miss-bound code (the entity walk, the gather) suffers more than ALU code |
| Main RAM | 512 MiB physical. Application: 256 MiB default; 285 / 333 / **365 MiB** with `ATTRIBUTE2` MEM29 / MEM77 / MEM109; plus PHYCONT 26 MiB (1 MiB-aligned) and CDLG ~8.8 MiB as separately allocated pools | [F] `vita-mksfoex.c:64-71`; porting wiki `14-base-guide`; vitaGL `mem_utils.c:438-506` | §10 budget; measured at boot with `sceKernelGetFreeMemorySize` |
| Video RAM | 128 MB CDRAM; ≈112 MB available to an application | [F] physical; [A] share | Textures, render targets, vertex/index buffers, GXM parameter buffer |
| GPU | PowerVR SGX543MP4+, tile-based deferred | [F] | MSAA is cheap on-tile; overdraw cheap after HSR; alpha-tested foliage defeats HSR and is expensive |
| GPU API | `sceGxm`: Cg-family shaders compiled to GXP, no compute, one colour output | [F] vita-headers `gxm.h` | No compute (ASSAO stays off); no MRT |
| Texture formats | UBC1-5 (BC1-5), PVRTC, ETC1, depth `D16` / `DF32M` / `X8U24` sampleable | [F] `gxm.h:485-495, 664-865` | Retail BC1/BC3/BC4 sample without transcoding; power-of-two sizes |
| Instancing | `sceGxmDrawInstanced`, `SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT/32BIT` | [F] `gxm.h:933-934, 1638` | Native backend can batch trees and citizens |
| Display | 960x544, 60 Hz | [F] | 30 FPS = every other vblank, 33.33 ms |
| Storage | `ux0:` memory card / SD2Vita; FAT-style; no `mmap` | [F] | `Platform::FileMapOpen` falls back to handle reads (it already can, Appendix B.3) |
| Audio | `sceAudioOut` ports, 48 kHz | [F] SDL3 `SDL_vitaaudio.c` | SDL audio works; one-shot decode policy changes (§10) |
| Input | D-pad, 2 sticks, face buttons, L/R, Start/Select, front touch, rear touch | [F] SDL3 `SDL_vitatouch.c` | Controller-first scheme (§12) |

---

## 3. Source-code architecture analysis

### 3.1 Size and layout [S]

`src/` holds 1,398 `.cpp` files and ~760,800 lines including headers:

| Tree | What | Vita relevance |
|---|---|---|
| `src/engine/` | The ported `Runtime-x64.dll`: object model, IO, packages, serializer, allocator, UI, audio, input, collections, graphics scene | All needed. Platform-free except through `Platform::` seams |
| `src/game/` | `Application-x64.exe`'s logic: components, AI, dialogs, world generation | All needed. Pure C++ |
| `src/ext/` | `fix.*` / `ext.*` rows (≈100 directories) | Most portable; several are desktop or phone UI; some are performance work the Vita needs |
| `src/render/common/` | Backend-neutral render code (49,400 lines) | Kept |
| `src/render/{dx11,metal,vulkan}/` | Three backends behind one seam | Vulkan is the reference for a GXM backend |
| `src/platform/{win,posix,darwin,android,sdl,common}/` | Whole-file platform twins and shared SDL code | New `vita/` set |
| `src/app/`, `src/diag/` | Launcher, options, harnesses | Kept; two diag files need ARMv7 arms |
| `third_party/` | SDL3, FreeType, Vulkan headers, VMA, dxbc-spirv, SPIRV-Headers, wmadec (FFmpeg WMAv2 extract), imgui | Every one compiles for ARMv7 (§4) |

### 3.2 The seams a port plugs into [S]

1. **Platform seam.** `src/platform/common/platform_*.h` declares free functions in namespace `Platform`
   (file, file mapping, threads, sync, time, memory, input hooks, display, settings, CPU, net, perf hints,
   pick-file, app lifecycle). A platform is a set of whole-file twins chosen by CMake; no `#if` in app /
   game / engine (AGENTS.md §4). Android is the precedent for a non-desktop platform: 14 files, 2,338 lines,
   over the shared POSIX and SDL files.
2. **Renderer seam.** `src/engine/video/CompanionData.h`: twelve `Video::*Data` classes (DeviceData,
   ContextData, ImageBufferData, IndexBufferData, VertexBufferData, ConstantBufferData, RenderBufferData,
   VertexLayoutData, VertexProgramData, PixelProgramData, RenderStateData, VideoProgramData), 112 virtual
   slots in all, shaped like the retail D3D11 plugin. Everything above it (passes, shadow maps, draw order, MSAA
   policy) is engine code. A backend is `src/render/<name>/` with `backend.cmake` and
   `render_backend_<name>.cpp`, chosen by `BANISHED_RENDER_BACKEND`.
3. **Extension seam.** `src/ext/<id>/` rows with a class (A/B/C), a settings switch and a Names entry. Any
   Vita-only behaviour that retail lacks (controller scheme, Vita render profile, compressed one-shot audio)
   is an extension or a platform twin, never `#if __vita__` in game code.
4. **Thread roster.** `src/platform/common/cpu/roster.h`: every thread count derives from the physical cores
   in the process mask (render thread at n ≥ 3, path workers, cull helpers, fork-join workers).

### 3.3 The frame [S]

```
Engine::MainLoop::Frame                         src/engine/engine/mainloop_frame.cpp
  accumulator += elapsed; clamp to 1/15 s        (retail; at most 4 steps)
  while accumulator >= 1/60 s:                   fixed-step loop
     Input::Device::Update, audio channel sweep
     UpdateLoop::Update  -> GameUpdateLoop::Update   src/game/Game/gameupdateloop.cpp:876-990
        for iteration in 0 .. speedMultiplier-1:     speed 1/2/5/10... = that many sim iterations per step
           RegionPairCache::Expire, AnimationManager::Update (root-only on all but the last),
           EntityList::Update (component ticks; ext.walk_batch variants), Calendar, Weather,
           CitizenList::Update, ...
  UpdateLoop::Draw  -> scene cull + gather + sort (main thread)
  ext.render_pipe: the render thread emits the previous frame's packet to the API
```

Consequences:

- **Simulation cost per second is fixed by game speed, not frame rate**: 60 steps x speed iterations per
  second. 30 FPS rendering means 2 steps per rendered frame; nothing about the simulation changes.
- **Retail behaviour when the CPU cannot keep up**: the accumulator clamp drops time. The game runs slower than
  real time, deterministically per step. This is the built-in graceful degradation for the Vita; it needs no
  new code.
- The main thread does simulation *and* draw preparation serially; only the API emission is on the render
  thread (ext.render_pipe). That serial pair is the Vita's critical path (§9).

### 3.4 Data flow from the player's files [S]

`WinData/*.pkg` (retail packages) → `IO::PackageFile::ReadPackfile` (directory) → `IO::CompressedStream`
(custom LZ, `System::Compression::Decompress`, 72 retail instructions, pure C) → the field-by-field
`IO::Serializer` / `BinaryReader` → typed resources. Shaders arrive as SM4 DXBC and are converted at load by
the backend (Vulkan: `src/render/vulkan/shader_convert.cpp` with dxbc-spirv) and cached per user in the
derived-data cache (`src/ext/derived_cache/`). Sounds are xWMA, decoded by the FFmpeg WMAv2 extract.
Packages are mapped with `Platform::FileMapOpen` when the platform can, otherwise read through a handle
(`src/engine/io/filesystem_openfile.cpp:338`): the Vita takes the handle path.

---

## 4. Dependency audit

Classification: **Supported** = already works on the Vita as is; **Port** = needs a Vita port (exists upstream
or small); **Replace** = use VitaSDK functionality instead; **Remove** = not built on the Vita;
**Custom** = new code needed.

### 4.1 Vendored and system dependencies

| Dependency | Use in OpenBA | ARMv7 compile [M] | Vita classification | Notes |
|---|---|---|---|---|
| SDL3 (`third_party/SDL`, `829a65d`) | Window, events, audio, touch, threads helpers | n/a (C, upstream has Vita) | **Supported / Port** | Upstream SDL3 has Vita video, audio, joystick, touch, thread, timer, filesystem, power, sensor drivers [F, `CMakeLists.txt:2955-3035`]. No Vulkan on Vita without VkVita's patch [F, `vkvita/docs/SDL3.md`]; a GXM backend owns GXM itself, so SDL video must not start a GXM renderer (`vita_gxm` 2D renderer off) |
| FreeType (`third_party/freetype`) | UI font rasterisation | 9/9 TUs OK | **Supported** | Plain C |
| wmadec (FFmpeg n8.1.3 WMAv2 extract, LGPL) | xWMA decode | 14/14 TUs OK | **Supported** | LGPL linking: the Vita has no dynamic libraries for homebrew in practice; static link needs the relink offer (AGENTS.md §6: object files on request) |
| dxbc-spirv (MIT) | DXBC → SPIR-V at load | 43/43 TUs OK | **Supported** | Runs once per shader, results cached |
| SPIRV-Headers, Vulkan-Headers | Headers | n/a | **Supported** | Note: on 32-bit, non-dispatchable Vulkan handles are `uint64_t` (see §5.2 defect 2) |
| VulkanMemoryAllocator | Vulkan backend allocator | compiled in the probe | **Supported** (VkVita route only), **Remove** (GXM route) | Must be configured for Vulkan 1.0 on VkVita (no `vkBind*Memory2`) |
| Dear ImGui (`third_party/imgui`) | Tweak overlay (diagnostic) | compiled | **Remove** from release builds | Desktop debugging aid |
| airconv (DXMT, dlopened, LGPL) | Metal shader conversion | not built | **Remove** | Metal only |
| llvm15_arm64 | Metal tooling | not built | **Remove** | macOS only |
| C++ standard library | `std::thread` (18 files), `std::condition_variable` (12), `thread_local` (16), 64-bit atomics (19), `std::filesystem` (5, all in `ext/custom_maps`), `std::locale` (7) | glibc libstdc++ OK | **Port (verify)** | VitaSDK's GCC ships libstdc++ over newlib + pthread-embedded; `std::thread`/`mutex` are used by other ports [A]. `std::filesystem` on newlib is the most likely gap: replace those five uses with `Platform::` directory calls |
| POSIX: `pthread_*` (1 file), `dlopen` (1 file) | Thread naming, optional libraries | | **Replace / Remove** | Thread creation goes through `Platform::Thread*`; `dlopen` path not built |
| `mmap` | Package / cache mapping | | **Replace** | Not available; handle path exists already |
| Network (`ext.update_check`) | Release check | | **Remove** | Not on the Vita |

### 4.2 Platform-specific code in the tree

| Area | Files | Vita classification |
|---|---|---|
| `src/platform/win/*` | Win32 seams | **Remove** (not built) |
| `src/platform/darwin/*`, `src/render/metal/*` | macOS | **Remove** |
| `src/platform/android/*`, `src/diag/android/*`, `android/` (Gradle) | Android | **Remove**; reference for lifecycle, low-memory defaults, first-run data copy |
| `src/platform/posix/*` | Linux/macOS twins over POSIX | **Port**: most map onto newlib (`file_posix`, `file_rw_posix`, `time_posix`, `sync_posix`, `thread_posix`) but the Vita twin set should call `sceIo*`/`sceKernel*` where newlib is slow or absent (Appendix B) |
| `src/platform/sdl/*` | SDL-based window, input, audio, cursor, touch | **Supported** with a Vita input layer on top (§12) |
| `src/render/dx11/*` | D3D11 | **Remove** |
| `src/render/vulkan/*` | Vulkan 1.3 + 1.1 path | **Port** for the VkVita bring-up only (§6.1) |
| `src/diag/posix/*` crash handler | x86-64 register dump (`REG_RIP`…) | **Custom**: Vita crash dumps come from the system's own `.psp2dmp`; the handler compiles out |
| `src/diag/stress_harness.*` | `__rdtsc` | **Port**: ARMv7 arm (PMU cycle counter is not user-readable by default; use `sceKernelGetProcessTimeWide`) |

### 4.3 x86 / AArch64-specific code [S]

| File | What | ARMv7 today |
|---|---|---|
| `src/engine/volume/frustum_cull.h:33-37` | SSE2 box test; NEON arm only for `__aarch64__` | Falls to scalar; an ARMv7 NEON arm is a perf task |
| `src/engine/system/parallel_for.cpp:28-61` | MXCSR / FPCR propagation to workers | Falls to no-op; ARMv7 needs FPSCR (`vmrs`/`vmsr`) to propagate rounding / flush modes: **correctness task** |
| `src/engine/graphics/draw_sort.cpp:21, 512` | `_mm_getcsr` flush-to-zero probe | Scalar arm exists |
| `src/engine/crt/msvc_libm.cpp:17-34` | SSE2 conversions in the MSVC libm reimplementation | Portable arm exists; bit-exact results are the point (§13) |
| `src/engine/graphics/skin_memo.cpp:22-42` | `__rdtsc` | Portable arm exists |
| `src/engine/object/VSlot.h:24-36` | Itanium member-pointer decoding, ARM variant only for `__aarch64__` | **Defect**: 32-bit ARM uses the ARM variant too (§5.2 defect 3) |
| `CMakeLists.txt:101-104` | `-mms-bitfields` on every non-Windows target | **Defect**: x86-only GCC option; `arm-vita-eabi-gcc` rejects it (the tree has no bit-fields; drop it for ARM GCC) |
| `ext.*` prefetch / `__aarch64__` arms (P13 work) | ARM64-tuned prefetch distances | Generic arms run; ARMv7 retuning is perf work |

### 4.4 Minimum subset to get the game running

Engine, game, `render/common`, a renderer backend, `platform/{common,sdl}` + the new `platform/vita`, `app`,
FreeType, wmadec, dxbc-spirv (+ SPIR-V → Cg, §8), and the extension rows that are default-on in the faithful
profile (fixes). Everything else is opt-in: start the Vita on the **faithful profile** (all class A/B/C rows
off) to measure the port itself, then enable rows one by one by measured benefit (the existing stress
methodology, `perf/README.md`).

---

## 5. ARMv7 compatibility report

### 5.1 Data model [S, M]

`src/engine/abi.h` asserts the data model every pinned layout assumes:

| Assertion | x86-64 | ARMv7 AAPCS (arm-vita-eabi) | Matters for |
|---|---|---|---|
| `sizeof(void*) == 8` | yes | **no (4)** | Every layout pin with a pointer |
| `int` 4, `short` 2, `long long` 8, `float` 4, `double` 8, `bool` 1 | yes | yes | |
| `alignof(int64_t) == 8`, `alignof(double) == 8` | yes | **yes** (AAPCS aligns 64-bit types to 8; i386 would not) | ARMv7 keeps retail's 8-byte field alignment |
| `char` signed | MSVC yes; built with `-fsigned-char` | ARM default unsigned; `-fsigned-char` already passed off Windows | |
| little-endian | yes | yes (the Vita is little-endian) | Save and package formats need no byte swapping |

**Endianness, `double` layout, alignment of 64-bit fields and signed `char` all match.** Only pointer width differs.

### 5.2 The compile probe, by category [M]

1,539 entries (OpenBA's `src/` translation units in the OpenBA and `unit` targets), 1,242 with at least one
error. Every error but the three defects below is an x64 layout `static_assert`:

| Error class | Count | Cause |
|---|---|---|
| `static_assert` failures (x64 layout pins, repeated per TU through shared headers) | 49,181 plain + ~60,000 with messages | `sizeof` / `offsetof` pinned to retail x64 values |
| **Defect 1**: `x86intrin.h` not found | 44 TUs, one header | `src/diag/stress_harness.h:104` includes it without an arch guard (its `.cpp` twin has one). Masks nothing else: re-probed with a shim, no further errors |
| **Defect 2**: `redefinition of VideoVulkan::ShareGpuData::Handle(VkImage)` | 2 | On 32-bit targets non-dispatchable Vulkan handles are `uint64_t`, so overloads on two handle types collide. Real 32-bit bug in the Vulkan backend (VkVita route only) |
| **Defect 3**: `REG_RIP`, `REG_RSP`… / `mcontext_t::gregs` | 1 TU | x86-64 crash handler (`src/diag/posix/`). Compiles out on the Vita |
| Generated-header artefacts (`openba_build_info.h`, one include path) | 2 | Probe artefacts (not generated before the probe), not defects |

The vendored C/C++ (66 TUs) compiled with no error. Nothing in `src/game/` failed for any reason other than
layout pins. There is no x86 inline assembly, no SSE without a portable arm (except the diag header), no
`long`/`wchar_t` in pinned layouts (enforced by `tools/abi_audit.py`).

### 5.3 What the layout pins are, and what to do with them [S]

Three kinds, with different meaning on ILP32:

1. **Pure layout documentation** (`offsetof(X, f) == 0x48`): proves the struct reproduces retail's MSVC x64
   bytes. Since dispatch is native C++ and serialization is per field, nothing at run time depends on the
   numbers. On ILP32 they are false and irrelevant.
2. **Allocation-size pins** ("the factory asks MemAlloc for 0x58"): retail-faithful code calls
   `MemAlloc(0x58, …)` with a literal and placement-news the class into it. The tree has **1,284 literal
   `MemAlloc(0x…)` sizes** [S]. On ILP32 every class is the same size or smaller (pointers shrink; 64-bit fields
   keep their alignment), so the literal over-allocates: safe, slightly wasteful. The right ILP32 check is
   `sizeof(T) <= literal`.
3. **Stride and blob assumptions**: places that use a literal size as an element stride or copy length.
   The audit found **2 literal-stride loops** (`src/engine/collection/array.cpp:1632, 2027`) and
   **17 literal-length `memcpy`/`memset`** sites (e.g. `array.cpp:1140`, `video/context_ctor.cpp:230,249`).
   Each needs reading: a literal length over a struct whose ILP32 size is smaller writes past the object.
   These are the only places where ILP32 can corrupt memory silently.

**Proposal (needs maintainer agreement before anything lands):**

- One header, `src/engine/abi_pin.h`, defines `RT_PIN_LAYOUT(expr, msg)` = `static_assert(expr, msg)` when
  `sizeof(void*) == 8` and nothing otherwise, and `RT_PIN_ALLOC(T, n)` = `static_assert(sizeof(T) == n)` on LP64
  and `static_assert(sizeof(T) <= n)` on ILP32.
- A reviewed codemod (a script whose diff is reviewed; AGENTS.md style rules forbid hand `sed -i`, not a
  generated, reviewed diff) rewrites the 7,945 sites; it changes no line's meaning on any current target, so
  the four CI checks stay green. Done in slices per directory to keep reviews small.
- `abi.h` keeps every LP64 assertion under `#if` on pointer size and adds the ILP32 set
  (`alignof(int64_t) == 8` must still hold, which is what rules out i386 and keeps ARMv7).
- The 19 stride / blob sites are converted to `sizeof`-based code with an LP64 `static_assert` that the
  `sizeof` equals retail's literal: identical bytes on x64, correct on ARMv7.
- Unit tests that check layout at run time (`*_abi_test.cpp`) become LP64-only (the runner skips them with a
  reason on ILP32, as `skip` already exists in `tests/unit/unit.h`).
- `tools/abi_audit.py` gains an ILP32 rule: no `uintptr_t` / pointer arithmetic that assumes 8.

### 5.4 The unit tests on ARMv7 [M]

See §5.4.1 for the numbers (filled from the per-test run). What it shows: the engine's pure logic (math,
serializer, compression, collections, erosion, the xWMA float-to-s16 conversion with 14,961,521 values
checked and 0 mismatches) **runs correctly at ILP32 on a Cortex-A9 instruction set**, and the failures are the
layout tests of §5.3 plus the VSlot defect.

#### 5.4.1 Results [M]

Method: the `unit` binary cross-built for ARMv7 hard-float (Thumb-2, Cortex-A9, NEON) with the layout pins
disabled by a forced include. Each of the 2,598 test names was run as `qemu-arm ./unit --filter <name>` in its
own process, so a crash in one test cannot hide the others. The x64 baseline is the same tree built natively
(Linux, GCC): **0 failures, 20 skips** (skips are tests that need game data or a repository-root working
directory).

| Outcome on ARMv7 | Tests | What they are |
|---|---|---|
| Pass | **2,170** (83.5%) | Everything that tests behaviour rather than bytes: math, serializer, compression, collections, path search, erosion (including the parallel stress), xWMA float→s16 (14,961,521 values, 0 mismatches), the stress/hash helpers |
| Fail, message names a layout (`sizeof`, `offsetof`, offsets, "compiler slot -1") | 343 | The run-time twins of §5.3's pins. Expected; become LP64-only |
| Fail, other assertion | 19 | Read one by one, below |
| Crash: SIGSEGV | 56 | 49 are `*_slot_order_*` / `*_slot*_` tests that call through a slot index from `CompilerSlotOf`, which returns −1 on ARMv7 (defect 4, below). The rest are listed below |
| Crash: SIGABRT | 5 | 3 layout or slot tests; 2 `ext_package_cache` tests throw `std::bad_alloc` |
| Crash: SIGILL | 5 | All slot-order tests: a jump through the −1 slot lands on non-code. Not an instruction-set problem |

**Defect 4 (found by this run) [S, M]:** `src/engine/object/VSlot.h:24-36` decodes an Itanium member-function
pointer with an ARM branch only for `__aarch64__`. 32-bit ARM uses the same ARM encoding (virtual flag in the
`adj` word), so on ARMv7 it falls to the x86 branch and returns −1. Fix: `#if defined(__aarch64__) || defined(__arm__)`.
It affects tests and diagnostics that check slot order; production dispatch is native C++ and does not call it.

**The 19 "other" failures and 7 non-slot crashes, read individually:**

| Test(s) | Cause | Class |
|---|---|---|
| `b39_*_ctor_makes_retails_stores` (8), `GeometryBatchRawByte_CopyKeepsTheByte`, `array_filename_spec_is_the_copy_ctor_shape` | Check bytes at retail x64 offsets inside a constructed object | Layout test: LP64-only |
| `statusbar_icon_click_after_last_citizen_removed` | `Array<T>::Remove` calls `rtcoll::ArrayRemove8`, retail's 8-byte-element core, over an `InternalPtr` that is 4 bytes on ILP32. With the pins on, `static_assert(sizeof(T) == 8)` at `Collection.h:615` **refuses to compile**, as it should | **Real ILP32 work**: element-width cores (below) |
| `set_ported_width8_*`, `set_ported_width48_*` (4 crashes) | Retail AVL-set cores with node field offsets fixed for x64 (`Collection.h:1011` table: width 0x8 → node 0x28 …) | **Real ILP32 work**: same class |
| `draw_sort_*` (7) | Sort keys and the memo pack pointer bits and assume 64-bit pointers ("high pointers") | Real ILP32 work, render-side; [H] small |
| `ext_package_cache_*` (2 aborts) | `std::bad_alloc` in the round trip | **Not yet diagnosed**: a 32-bit size computation is the likely cause [H]; first item of task V2-6 |
| `review_ub_mesh_node_init_zeroes_parent`, `ui_update_events_*` (2), `ui_c1_clipregion_contains_*`, `ui_c3_editelement_update_*` | Construct objects through retail-offset helpers or slot calls | Layout or slot test [H]; confirm after defect 4 is fixed |

**What this proves:** no test of pure behaviour failed on the ARMv7 instruction set. **What it does not prove:**
anything about the Vita's libc, memory, or speed (qemu user mode on x86), or the parts of the game the unit
suite does not cover. Experiment 2 covers those.

#### 5.4.2 The existing `CAST-OK` taxonomy is the ILP32 audit list [S]

The tree already tags every reviewed raw cast with a reason (`// CAST-OK: <class>`). Those tags are a ready
work list for ILP32, far more precise than a grep for literals:

| Tag | Sites | ILP32 meaning |
|---|---|---|
| `elem_stride` | 158 in 43 files | Erased collection cores with a fixed element width (`ArrayFind8`, `ArrayRemove8`, the AVL widths). Where the element is a pointer or a pointer-holding class, the width changes on ILP32: give the core a width parameter or a 4-byte twin. `static_assert(sizeof(T) == 8)` guards most call sites already, so the compiler finds them once the pins are real again |
| `ptr_int` | 139 | Pointer ↔ integer casts. Each must use `uintptr_t` and must not assume 8 bytes |
| `alloc_header` | 65 | Allocator / array headers addressed by offset: check offsets against the ILP32 header |
| `string_header` | 24 | Same, for strings |
| `byte_io` | 62 | Byte views of serialized data: fixed-width, expected to be safe [H] |
| `user_data` | 21 | Opaque user-data slots: check the slot width |
| `vslot` | 12 | Virtual-slot decoding: defect 4 |
| `crash_walk`, `pe_walk`, `win` | 168, 16, 60 | Windows crash dumping and PE parsing: not built on the Vita |

So the ILP32 change has two layers. The 7,945 pins are mechanical (§5.3). The ~420 tagged casts in the first
six rows need reading. That is days of review, not months.

### 5.5 Floating point and determinism [S, A]

- Retail is MSVC x64 SSE2 scalar math. OpenBA builds with `-ffp-contract=off` [S, `CMakeLists.txt:87-98`] and
  reimplements MSVC's libm bit-exactly (`src/engine/crt/msvc_libm.cpp`), which is why worlds hash identically
  across Windows, Linux, macOS (arm64) and Android (arm64) today ([WorldHash], `fix.stable_order`).
- ARMv7 scalar float/double on VFPv3 is IEEE-754 with round-to-nearest; Cortex-A9 has no fused multiply-add
  (VFPv4 adds it), so contraction cannot change results even by accident [F].
- **NEON is not IEEE**: it always flushes denormals to zero [F]. GCC does not auto-vectorise float code onto
  NEON without `-funsafe-math-optimizations`; OpenBA must keep that flag off, and any hand-written NEON must
  stay out of simulation paths (culling and rendering only).
- `parallel_for.cpp` must propagate FPSCR to workers on ARMv7, as it propagates MXCSR / FPCR elsewhere.
- [H] Bit-identical worlds on ARMv7 are expected from the above; Experiment 2 verifies it with world hashes.

### 5.6 Threads, atomics, stacks [S, F, A]

- 64-bit atomics on ARMv7-A are lock-free (`LDREXD`/`STREXD`) [F]; `std::atomic<int64_t>` is used in 19 files.
- Thread stacks: the fork-join pool asks 256 KB per worker [S, `parallel_for.cpp`]. Vita threads take an
  explicit stack size at `sceKernelCreateThread`; the main thread's is set with `sceUserMainThreadStackSize`
  (vkQuake2 uses 8 MB [F, `vkquake2-vita/vita/sys_vita.c:44`]). Deep recursion exists in world generation and
  A*; start at 1 MB for the main thread and measure high-water marks (`sceKernelGetThreadInfo`).
- `thread_local` (16 files) needs the toolchain's TLS support; verify in Phase 2.

---

## 6. Graphics backend comparison

### 6.1 A. VkVita (Vulkan 1.0 subset over GXM)

**What it is [F]:** a static library implementing 143 Vulkan 1.0 entry points plus 3 KHR aliases, written for
vkQuake2 (which runs at "60 FPS almost everywhere" with 4x MSAA on it). SPIR-V is translated to Cg and compiled
at run time with `libshacccg.suprx` (or GXP files are shipped). GPL-3.0-or-later (every `src/` file's SPDX line). Self-described as experimental, with no
releases ("whatever is on `main` is the current build"), and written with Claude.

**What OpenBA would need from it:** OpenBA's backend targets Vulkan 1.3 and has a **1.1 path** for old drivers
(`src/render/vulkan/vulkan11.h`): render passes instead of dynamic rendering, `vkCmdPipelineBarrier` instead of
synchronization2, fences instead of timeline semaphores, strides in the pipeline key. That path is close to
VkVita's 1.0 subset; the gaps are small at the API level (§7).

**Where it falls down for this game:**

1. **Instancing is emulated** with one `sceGxmDraw` plus a full uniform re-feed per instance
   [F, `vkv_draw.c:457-497`]. Banished draws trees, rocks, and citizens instanced; a forest view is thousands of
   instances. On a 444 MHz CPU that is the frame budget gone.
2. **Command buffers are recorded then replayed at submit** (`vkv_replay.h`); uniform buffers are read on the
   CPU and copied into GXM default uniform buffers per draw. A second CPU pass over every draw.
3. **Copies, blits and mip generation run on the CPU** at submit; GPU→host barriers wait for the GPU.
4. **Shadow comparison is done in the shader with nearest filtering only** (no filtered compare); retail uses
   a linear comparison sampler (`D3D11_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR`, `dx11/imagebufferdata.cpp:355`).
5. **One colour attachment per subpass, no compute, no storage images, array views collapse to layer 0**:
   only ext.ambient_occlusion uses those, and it stays off.
6. **Maturity**: one author, no releases, one real client. A bug in it is a bug OpenBA has to fix upstream.

**Verdict:** viable for **bring-up** (Phase 3: the first image, proof of the shader chain on device, a
correctness reference) with modest changes to the Vulkan backend. Not the shipped renderer.

### 6.2 B. Native GXM backend

A new `src/render/gxm/` implementing the twelve companion classes directly on `sceGxm`, modelled on
`src/render/metal/` (the from-scratch backend: pipeline cache keyed on a state descriptor, retire pool for
in-flight resources, shader cache keyed on DXBC hash + converter fingerprint).

Retained from OpenBA unchanged: everything in `src/render/common/` (passes, shadow maps, draw ordering,
batching, texture quality, BC decoders not needed), the engine's scene / cull / sort, the derived-data cache,
the DXBC → SPIR-V converter and SPIR-V rewrites.

Per area:

| Area | GXM approach |
|---|---|
| Vertex / index buffers | `sceKernelAllocMemBlock` (CDRAM for static, `USER_RW_UNCACHE` / `MAIN_PHYCONT_NC` for streamed), mapped with `sceGxmMapMemory`; dynamic `Lock`/`Unlock` as a per-frame ring with GXM notifications as fences |
| Textures | `sceGxmTextureInitSwizzled` / `Tiled` for static textures (faster sampling than VkVita's linear layout), UBC1/3/4 used as is; power-of-two retail sizes; Vita texture quality drops top mips at load (`ext.texture_quality` already exists) |
| Shaders | DXBC → SPIR-V (existing) → Cg (VkVita's translator, vendored, GPL-3.0-or-later) → GXP (`libshacccg.suprx` via vitaShaRK) → cached on `ux0:` keyed like the Metal cache; `sceGxmShaderPatcher` for vertex-format and blend patching |
| Constant buffers | Uniform buffers (`sceGxmSetVertexUniformBuffer`, up to 14) for large blocks (bone palettes); default uniform buffer for small per-draw data |
| Depth | `S8D24` depth-stencil surfaces; scene depth kept on-tile (no store) unless a pass reads it |
| Shadow maps | Render to a `D16` or `DF32M` depth surface, sample as texture; filtered comparison via a 2x2 manual PCF in the shader [H] if GXP has no hardware compare (verify); resolution from the Vita render profile |
| Transparency / alpha blend | GXM blend info patched into the fragment program (`SceGxmBlendInfo`) |
| Alpha-tested foliage | `discard` in GXP; expensive on a TBDR (defeats HSR); a Vita profile can lower tree density at distance (render only, never simulation) |
| Terrain | Retail meshes as they are; `ext.terrain_batch` / `ext.fancy_terrain` stay off until measured |
| Water | Retail water pass (reflection target at a reduced size in the Vita profile) |
| Trees, rocks, citizens | **`sceGxmDrawInstanced`** with an instance stream; `sceGxmPrecomputedDraw` for static batches |
| UI | Retail sprite batches, same path |
| Render targets | `sceGxmCreateRenderTarget` per size; colour surfaces in CDRAM; MSAA 2x/4x on-tile (cheap on SGX) |
| Presentation | `sceDisplaySetFrameBuf` on a 2- or 3-buffer queue, flip every 2nd vblank for 30 FPS |

**Advantage over VkVita:** no API translation layer, no record-replay pass, native instancing, swizzled textures,
precomputed draws for static geometry, direct control of memory types and of the parameter buffer. **Cost:** a
new backend (estimate 6,000-9,000 lines, from the Metal and Vulkan backends' sizes) [A].

### 6.3 C. vitaGL

**What it is [F]:** an OpenGL / GLES-style driver over GXM (`Rinnegatamante/vitaGL`) with a GLSL → Cg
translator, a fixed-function emulation, many performance switches (`INDICES_SPEEDHACK`, `SHARED_RENDERTARGETS`,
`HAVE_TEXTURE_CACHE`), and a large catalogue of shipped ports. It also needs `libshacccg.suprx` for runtime
shader compilation.

**Fit with OpenBA:** poor. OpenBA has **no OpenGL backend** and no GLSL: its shaders are DXBC converted to
SPIR-V. vitaGL would mean a fourth API backend (GL) plus a SPIR-V → GLSL step (SPIRV-Cross, a new dependency)
plus vitaGL's GLSL → Cg translator: two translations where GXM needs one. It inherits OpenGL's state-machine
overhead on a CPU-bound target. Its strengths (fixed function, GL compatibility for existing ports) are
irrelevant here.

### 6.4 Recommendation

| Criterion | VkVita | Native GXM | vitaGL |
|---|---|---|---|
| Technical feasibility | High (1.1 path close; shader chain shared) | High (well-documented API, many ports) | Medium (new GL backend + extra translation) |
| Performance (CPU-bound target) | **Low** (per-instance draws, replay, CPU copies) | **High** | Medium-low |
| Implementation effort | **Low** (weeks) | Medium-high (months) | High |
| Feature compatibility | Medium (no filtered shadow compare, no instancing) | High | Medium |
| Long-term maintainability | Low (external, experimental, single author) | Medium (in-tree, OpenBA owns it) | Medium (mature external) |

**Recommended: a hybrid in time, not in the shipped binary.**

1. **Phase 3 uses VkVita** with the existing Vulkan backend (1.1 path plus a small "1.0 path") to get a first
   image, prove the shader chain on the device and produce reference frames. It costs weeks, not months, and
   everything it proves (shader translation, cache, formats) carries over.
2. **The shipped renderer is native GXM** (`src/render/gxm/`), using VkVita's SPIR-V → Cg translator as a
   vendored library. VkVita remains a debug backend while GXM catches up, then is retired or kept as an
   optional `BANISHED_RENDER_BACKEND=vkvita` build.

If Phase 3 measurements show VkVita's overhead is small for OpenBA's actual draw stream (for example, if
instance counts per draw are low), stop at VkVita and save the GXM effort. That is a measured decision point
(task R-7).

---

## 7. VkVita feature compatibility matrix

**Corrected by the first device run: `docs/VITA_LIMITS.md` §2** (row 18: a BGRA vertex colour exists and
broke the UI; row 20: VkVita samples no depth format at all; plus per-draw uniform copies and VMA's block size).

Against OpenBA's Vulkan backend as built today. "Path" = which OpenBA path uses it. Status per the request:
Supported / Supported with limitations / Requires modification / Unsupported / Not yet verified.

| # | OpenBA use | Path | VkVita implementation [F, `docs/COVERAGE.md`, `src/vkv_dispatch.c`] | Status | Action |
|---|---|---|---|---|---|
| 1 | Instance ≥ 1.1 (`device.cpp:261-305` rejects a loader below 1.1) | both | 1.0 subset; `vkEnumerateInstanceVersion` present | **Requires modification** | A "1.0 path" flag: accept 1.0 when the 1.1 path's needs are met |
| 2 | Dynamic rendering (`vkCmdBeginRendering`, 11 sites) | 1.3 | absent | **Supported via the 1.1 path** | 1.1 path makes render passes (`vulkan11.cpp`) |
| 3 | Render passes / framebuffers (1.1 path) | 1.1 | up to 8 subpasses, 1 colour + 1 depth each; render area always whole framebuffer | **Supported with limitations** | Check no pass uses a partial render area |
| 4 | synchronization2 (`vkCmdPipelineBarrier2`, `vkQueueSubmit2`) | 1.3 | absent | **Supported via the 1.1 path** | |
| 5 | Pipeline barriers (1.0) | 1.1 | layout transitions are no-ops; GPU→host waits for the GPU | **Supported** | |
| 6 | Timeline semaphores (`vkWaitSemaphores`, `vkGetSemaphoreCounterValue`) | 1.3 | missing | **Supported via the 1.1 path** (fences) | VkVita caps fences at 512 |
| 7 | Dynamic vertex strides (`vkCmdBindVertexBuffers2`) | 1.3 | absent | **Supported via the 1.1 path** | |
| 8 | `VK_KHR_push_descriptor` | both, optional | absent | **Supported via fallback** (pooled sets, `pipelines.cpp:885`) | |
| 9 | Descriptor sets: 2 sets (`pipelines.cpp:876`), UBO / dynamic UBO, combined image samplers | both | up to 4 sets; 16 texture units per stage, shared across sets | **Supported with limitations** | Keep binding numbers unique across sets (VkVita rule) |
| 10 | Push constants (present + tweak overlay only) | both | 128 bytes | **Supported** | |
| 11 | VMA at `VK_API_VERSION_1_1` (`resources.cpp:353`): `vkBind*Memory2`, `vkGet*MemoryRequirements2`, `vkGetDevice*MemoryRequirements` | both | absent | **Requires modification** | Configure VMA for 1.0 on VkVita |
| 12 | `VK_EXT_debug_utils` messenger | debug | extension accepted, functions not in the dispatch | **Requires modification** | Skip the messenger when null |
| 13 | `VK_EXT_vertex_input_dynamic_state`, `extended_dynamic_state2`, `load_store_op_none` | optional caps | absent | **Unsupported (optional)** | Caps read false |
| 14 | `VK_EXT_multisampled_render_to_single_sampled` (tiler MSAA) | 1.3 | absent | **Unsupported**; MSAA via resolve attachments works on-tile | Use the 1.1 path's MSAA |
| 15 | Swapchain via SDL surface | both | headless surface or `vkvCreateDisplaySurface`; 960x544, 2-4 images, FIFO | **Requires modification** | SDL patch from VkVita, or a Vita present path |
| 16 | Memory types (host-visible coherent rings) | both | type 0 CDRAM host-visible coherent, type 1 uncached main, type 2 cached main (GPU-invisible) | **Supported with limitations** | Prefer `HOST_CACHED` for CPU-read uniforms (VkVita reads UBOs on the CPU) |
| 17 | Shader modules: SPIR-V from dxbc-spirv, downgraded to SPIR-V 1.3 (`spirv_legalize.h`) | both | SPIR-V → Cg; unsupported: written storage, storage images, `sampler2DArray`, integer textures, gather, **float↔int bit casts**, structs in interface blocks; max 12 varyings, 16 textures | **Not yet verified (high risk)** | Experiment 1 |
| 18 | `R8G8B8A8_UINT` and other integer **vertex** formats (`pipelines.cpp:295`) | both | 8/16/32-bit integer vertex formats; no BGRA vertex swizzle | **Supported with limitations** | Check no `B8G8R8A8_UNORM` vertex attribute |
| 19 | BC1 / BC3 / BC4 textures | both | BC1-5, power-of-two only | **Supported with limitations** | Retail sizes are power-of-two [H: verify the full set in Experiment 1] |
| 20 | D24S8 depth attachment; shadow map sampled with a linear comparison sampler | both | depth formats map to D24S8; compare in the shader; **nearest only** | **Supported with limitations** | Blocky shadows or manual PCF |
| 21 | Render to texture (shadow, reflection, depth copy, AO) | both | rendering into images and mip levels works | **Supported** | |
| 22 | Instanced draws (`BeginInstancedIndexedVertices`, draw_batch) | both | **one GXM draw + uniform feed per instance** | **Supported with limitations (severe CPU cost)** | Measure instances/frame in Phase 3 |
| 23 | `vkCmdCopyBuffer/Image`, `vkCmdBlitImage`, `vkCmdCopyBufferToImage` | both | CPU at submit (linear colour copies on the transfer unit) | **Supported with limitations** | Avoid per-frame staging copies |
| 24 | `vkCmdClearColorImage`, `vkCmdClearDepthStencilImage`, `vkCmdFillBuffer` | both | supported | **Supported** | |
| 25 | Timestamp queries (`vkCmdWriteTimestamp`, gpu_timing) | diag | CPU time at submit | **Supported with limitations** | Not GPU time |
| 26 | Pipeline cache data | both | empty | **Supported** | The real cache is the GXP cache |
| 27 | Compute, storage images, 2D-array views (ext.ambient_occlusion's ASSAO only) | ext | compute stubbed, storage images unsupported, array views use layer 0 | **Unsupported** | AO off on the Vita (answers "not supported") |
| 28 | Pipelines built on a warm-up worker thread (`pipelines.cpp`, `vulkan11.cpp` lock comment) | both | thread safety of pipeline creation and of the Cg compiler not documented | **Not yet verified** | Serialise pipeline creation on the Vita until verified |
| 29 | 32-bit Vulkan handles | both | `uint64_t` non-dispatchable handles on 32-bit | **Requires modification** | §5.2 defect 2 |
| 30 | Retail render states: blend factors incl. constant | both | all factors except constant / dual-source | **Not yet verified** | Check the retail blend table (`renderstatedata.cpp`) for constant factors |

---

## 8. GXM alternative architecture

### 8.1 Module layout (proposed)

```
src/render/gxm/
  backend.cmake                    RENDER_SRCS, links SceGxm_stub, SceDisplay_stub, vitaShaRK
  render_backend_gxm.cpp           the render_backend.h entry
  device.cpp                       sceGxmInitialize, context, parameter buffer, shader patcher, display queue
  memory.{h,cpp}                   memblock heaps: CDRAM, PHYCONT_NC, USER_RW_UNCACHE; a retire pool
  companions.cpp                   the 12 *Data classes
  draw.cpp                         state, draws, instancing, precomputed draws
  pipelines.{h,cpp}                fragment/vertex program cache keyed like Metal's pipeline cache
  shader_chain.{h,cpp}             DXBC -> SPIR-V (existing) -> Cg (vendored translator) -> GXP, cache
  targets.cpp                      render targets, MSAA, shadow maps, present
  vita_profile.{h,cpp}             the render-side knobs of the Vita render profile (Appendix B.6)
third_party/vkvita_spirv/          vkv_spirv*.c / vkv_spirv_cg.c / vkv_spirv_lower.c (GPL-3.0-or-later), pinned, THIRD_PARTY_NOTICES row
```

### 8.2 Threading inside the backend

GXM has one context; all GXM calls happen on the render thread (ext.render_pipe's emit thread), which already
owns API emission on every backend. Resource creation off the render thread (`async_gpu_create`) prepares
memory and pixel data on workers and hands the GXM-side init to the render thread. Shader compilation (Cg →
GXP) runs on a worker at load and is serialised (one compiler instance) until its reentrancy is verified.

### 8.3 Frame pacing

`sceDisplaySetFrameBuf` with `SCE_DISPLAY_SETBUF_NEXTFRAME` and a wait for every 2nd vblank
(`sceDisplayWaitVblankStartMulti(2)`), with a 3-buffer display queue so a late frame shows one frame late
instead of tearing. The engine's own frame limiter (`src/app/frame_limiter.cpp`, `ext.fps_cap`) is set to 30
and must not fight vblank pacing: the platform reports "vsync-paced at 30" and the limiter stands down.

---

## 9. CPU and fourth-core strategy

### 9.1 How much CPU the Vita has, relative to the measured machines [A]

| Machine | Core | Clock | Relative single-thread speed (A9 @ 444 MHz = 1) |
|---|---|---|---|
| PS Vita | Cortex-A9 | 444 MHz | 1 |
| Galaxy S10 (OpenBA's P13 measurements) | Cortex-A76 (gold) | 1.9-2.4 GHz | **12-20** |
| Banished minimum spec (2 GHz dual core) | Core 2-class | 2 GHz | ~8-10 |
| OpenBA's desktop dev box (perf baselines) | modern x86-64 | ~5 GHz | ~60-100 |

The S10 ratio comes from clock (≈5x) times IPC (≈2.5-4x, out-of-order A76 vs dual-issue A9, plus a much
stronger memory system). It is the least certain number in this document and the first thing Experiment 2
replaces with a measurement.

### 9.2 Projected costs, from measured phone data

Measured on the S10 (`docs/android/P13_PROFILE.md`, release + PGO, Vulkan, player profile):

| Scenario | Main thread / frame (S10) [M] | Render thread / frame (S10) [M] | Vita projection at x12-x20 [A] |
|---|---|---|---|
| Small 1x town, 60 FPS, camera on the town (§8) | 5.6 ms (1 sim step + draw prep) | 4.4 ms | main 67-112 ms, render 53-88 ms at 60 FPS work |
| Stress town, 803 citizens, speed 10 (§3) | 14.3 ms (10 sim iterations + draw prep) | 4.4 ms | — |
| …of which the entity walk | 4.0 ms (10 iterations) | | 0.4 ms/iteration → **4.8-8 ms per iteration** |
| …update phase total | 9.1 ms (10 iterations) | | **11-18 ms per iteration** at 800 citizens |
| …draw preparation (gather 3.2, clean 0.9, sort 0.8, mesh update 0.6) | ~5.5 ms | | **66-110 ms** (stress-town view, 21k scene nodes, 5k visible) |

What a Vita frame at 30 FPS has to fit (main thread, 33.3 ms, 2 sim steps at 1x):

| Town | 2 sim steps [A] | Draw prep, unoptimised [A] | Total | Verdict before Vita optimisation |
|---|---|---|---|---|
| Founding (≈20-60 citizens) | ~3-8 ms | ~40-70 ms | 45-80 ms | 12-22 FPS |
| 800 citizens | 22-36 ms | 66-110 ms | 90-145 ms | 7-11 FPS |

**The draw preparation, not the simulation, is the larger cost in every town size.** It scales with what the
camera sees (scene nodes walked, instances gathered, shadow casters), which the Vita can legitimately control
without touching the simulation: a 960x544 screen at the zoom levels a handheld wants shows far less than a
4K desktop at maximum zoom-out. This is the main optimisation lever (§11, §16, Appendix B.6).

**Measured on the Vita (2026-12-16) [M].** The 150-citizen stress town (`packaging/vita/stress150.txt`: medium
map, seed 31337, speed 10, 3,600 frames, camera pinned at distance 90, 960x544), perf build (-O2), three cores
at 444 MHz, null backend (nothing submitted to the GPU), render pipe on. Twelve 300-frame rows:

| Measure | Range over the run | Note |
|---|---|---|
| Sim iteration, all phases (`update_ms_per_iter`) | 5.10–5.76 ms, mean 5.49 | Creeps up ~12% as the town works |
| …entity walk (`ph_entitylist_ms` / 10) | 2.9–3.2 ms | The bulk of a step, as on desktop |
| …animation (/ 10) | 0.20–0.37 ms | |
| UI / camera / audio (`ph_postsim_ms`), once a frame | 13.6–17.2 ms | Counted in the row above at 1/10 each |
| Draw preparation, main thread (`draw_ms_mean`) | 81.5–96.6 ms | Null backend: CPU only |
| Frame rate at speed 10 | 9.0–10.3 FPS | |

Against the projection: the sim step at 150 citizens lands at the low end of the x12-x20 band; draw
preparation lands inside the 66-110 ms projected for the stress-town view. At 1x (2 steps a frame) this frame is
about 8 + 15 + 90 ≈ 115 ms (8-9 FPS): the 30 FPS budget has to come out of draw preparation and the per-frame
interface phase. Path searches (§9.4's worker) took 0.4-0.7 s of wall time at p95 between request and result
while the worker was busy under 0.5% of the time: the worker waits for a core, not on work (to investigate).

### 9.3 Cores, scheduler and affinity [F]

- Ordinary homebrew in the game-application context runs on three cores: `SCE_KERNEL_CPU_MASK_USER_0`,
  `_1`, `_2` (`0x10000`, `0x20000`, `0x40000`). `SCE_KERNEL_CPU_MASK_SYSTEM` (`0x80000`) is the fourth core,
  reserved for the system [F, `psp2/kernel/cpu.h`].
- Affinity is explicit: `sceKernelCreateThread(..., cpuAffinityMask, ...)` and
  `sceKernelChangeThreadCpuAffinityMask(thid, mask)` [F, `psp2/kernel/threadmgr/thread.h:225-235`]. The kernel
  does not migrate a thread outside its mask. A mask of `USER_ALL` lets the kernel choose among the three.
- The scheduler is priority-based and preemptive per core (lower number = higher priority) [A, Vita
  homebrew practice]. Busy-wait spinning is harmful: a spinning thread at equal priority starves its peer on
  the same core. OpenBA's spin-then-block primitives must block quickly on the Vita.
- **CapUnlocker** (GrapheneCt, kernel plugin, v1.4, 2021): hooks `SceKernelThreadMgr`'s affinity legality check
  to return "legal", among other capability unlocks; installed under `*KERNEL` in taiHEN's `config.txt`
  [F, `CapUnlocker/main.c`: `isIllegalAffinity_patched` at module offset `0x114C`; firmware-dependent inject
  at `0x628A` (> 3.61) / `0x6222`]. **ReSys12** does the same from an application's own kernel module [F,
  GameBrew]. With either, a thread may take `SCE_KERNEL_CPU_MASK_SYSTEM`. The system still runs its own work
  there; available share is not documented [H: measure with a calibrated spin loop].
- **Hardcoded firmware offsets** mean CapUnlocker can break on an unusual firmware; the game must detect
  whether the fourth core is usable and never depend on it. There is no query API. The probe that works asks
  for `USER_0 | SYSTEM` with `sceKernelChangeThreadCpuAffinityMask`, reads the mask back, and restores it. On a
  console without the plugin it returns `0x80000025` (`SCE_KERNEL_ERROR_ILLEGAL_CPU_MASK`) and the mask stays
  `0x70000` [F, measured by the vita-port-skill author; `cpu_placement.cpp` `probe_fourth_core`, MIT]. Log both
  numbers verbatim.
- **Unpinned threads float.** A thread created without a mask runs on any of the three user cores
  (`0x70000`). The Vita cannot list threads, so OpenBA keeps its own registry (a census) and logs it at boot
  (research §4).

### 9.4 OpenBA's threads today [S]

| Thread | Who | When | Share of the phone's frame (P13) |
|---|---|---|---|
| Main (`SDLThread`) | sim + draw preparation | every frame | 77% of a core |
| Render thread | ext.render_pipe emit | n ≥ 3 | 24% |
| Path worker(s) | `GridPathSearch::FindPath` (ext.path_workers) | `clamp(n-3,1,4)` with the render pipe | 17% |
| Cull helpers | ext.gather_threads | n ≥ 5-6 | — |
| Fork-join pool | `System::Parallel` (world generation, erosion) | loads only | — |
| Async create workers | texture / buffer creation | loads | — |
| Background save, save compression | ext.background_save, ext.async_save_compress | on save | — |

The roster rules (`roster.h`) give the Vita (n = 3): one render thread, one path worker, no cull helpers, two
fork-join workers. That is a sensible start. With n = 4 the default roster adds nothing useful (path workers
stay at 1, cull helpers at 0), so the Vita needs its own placement, not just a bigger `n`.

### 9.5 Plan A: three cores (the baseline, must be playable)

| Core | Threads | Priority |
|---|---|---|
| 0 (`USER_0`) | Main: input, simulation steps, draw preparation (cull, gather, sort) | High |
| 1 (`USER_1`) | Render thread: GXM emission, present; GXM's own display callback | High |
| 2 (`USER_2`) | Path worker; audio mixing (SDL audio thread); asset streaming / async create; save compression | Normal; audio High |
| any of 0-2 | Fork-join pool at load (world gen, erosion): all three cores | Load only |

The critical path is core 0 (sim + gather). Core 1's emit overlaps it (the render pipe). The single most
valuable architectural change is moving **draw preparation for frame N** onto core 2 while core 0 simulates
frame N+1. That needs a render-state snapshot, which is an ext.render_pipe-class change (the pipe already
splits main / emit with a fence). It is a Phase 9 item with a measured gate, not a starting assumption:
data races here would be the worst kind of bug.

### 9.6 Plan B: four cores (CapUnlocker or ReSys12 present)

| Core | Change from Plan A |
|---|---|
| 3 (`SYSTEM`) | Path worker, asset streaming, audio decode, save compression move here at below-normal priority |
| 2 | Freed for draw preparation helpers (ext.gather_threads' cull helpers, one helper) or the snapshot-based parallel draw preparation |

Expected value [A]: the path worker is ~17% of a core on the phone in a busy town; on the Vita it competes
with nothing but audio on core 2 in Plan A. Plan B's real gain is giving core 2 to the gather (the largest
cost). Measure before promising: the system's own share of core 3 is unknown.

### 9.7 Is the existing job system right for a 4-core A9?

- `System::Parallel` (fork-join with an atomic chunk counter, condition-variable parking) suits loads.
  Per-frame use is not proposed: wake-up latency on the Vita scheduler is unmeasured, and a fork-join per
  frame on three cores where two are busy gains little [A].
- Path workers are long-lived and asynchronous (arrival follows wall-clock time in retail's worker design;
  `--mode repeatable` uses inline paths): suited as is.
- Avoid adding threads: every thread on the Vita has a fixed kernel stack and memory cost, and three busy cores
  leave no room for oversubscription.

---

## 10. Memory budget

### 10.1 What is measured today [M]

| Platform / state | CPU memory | GPU memory | Source |
|---|---|---|---|
| Android S10 (arm64), main menu | PSS 295 MB, of which Graphics 107 → **~188 MB** non-graphics | ~590 MB (RGBA8-decoded textures), ~394 MB after ETC2 transcode | `P13_PROFILE.md` §6, `P13_MEM.md` §8 |
| Android S10, stress town (803 citizens) | PSS 417-423 MB, Graphics 158-162 → **~255-265 MB** non-graphics | ~620 MB → ~392 MB after ETC2 | same |
| Android S10, normal 1x play | PSS 392 MB, Graphics 140 → ~252 MB | ~657 → ~390 MB | same |
| Retail textures in a town | **66 MB as BC** (127 textures, 77 BC1); 397 MB if decoded to RGBA8 | | `P13_MEM.md` §8 |
| Decoded one-shot sounds | **44.4 MB of PCM from 1.87 MB of xWMA** (25 SoundBuffers) | | `docs/runtime_port/phase_d/handins/SDL-4.md` §7 |
| Desktop (Windows), faithful 800-citizen town | private 645 MB / working set 266 MB (includes the D3D11 driver) | | `perf/baselines/2026-10-12_faithful_true.csv` |
| Retail `WinData` | ~300-450 MB on disk | | `docs/history/review_20261103/findings_phase2.json` |

**V1-4, desktop Vulkan, 2026-12-16 [M]** (`tools/vita/v1_measure`: Linux build, lavapipe under Xvfb, 1280x720,
seed 31337 medium/easy/fair; backend counters added to `draw.cpp`'s frame line and VMA allocations tagged by
class in `resources.cpp`). GPU memory after load is the same in all three views:

| Class (VMA allocations) | KB / count | Note |
|---|---|---|
| Static vertex buffers (meshes + terrain) | 24,991 / 580 | U6 |
| Static index buffers | 3,366 / 580 | U6 |
| Textures | 94,111 / 399 | desktop quality, BC kept |
| Render targets | 13,096 / 5 | 1280x720; scales with the Vita's 960x544 |
| Host-visible vertex/index rings | 25,600 / 5 | sized for desktop, not measured use |
| Host-visible uniform rings | 2,048-6,144 / 2-6 | grows with the view (below) |

| View (steady frames 600-1200) | Draws | Instances | Instances / draw | Dynamic uniform bytes / frame | Triangles |
|---|---|---|---|---|---|
| S1 new town, default camera | 183 | 559 | 3.1 | 141 KB | (not logged at 600) |
| S4 150-citizen stress, 10x | 518-574 | 3,711-3,817 | 6.7-7.2 | 462-606 KB | 1.15-1.16 M |
| S7 town, zoomed out (`town,220,0.6`) | 873-892 | 21,024-21,480 | 24 | 1.45-1.51 MB | 4.66-4.75 M |

What it means for the Vita [A]: the vertex and index data (28 MB) and the BC textures (92 MB at desktop
quality; ~23 MB with the top mip dropped) fit the §10.3 CDRAM rows only with the mip drop. The draw counts
are within GXM's reach, but S7's 4.7 M triangles and 1.5 MB of uniforms per frame are not: the zoomed-out view
needs a lower far-LOD / draw distance and a capped zoom on the Vita (V4). The uniform rings are mostly the
instanced uniform arrays (the 131 KB default uniform buffers of 96 vertex permutations, V1), so V4's GXM
uniform-buffer path matters more than the draw count.

Still unknown (Phase 5 on the Vita): the entity / component heap per citizen and per entity, code size
(`.text`) of an ARMv7 Thumb-2 release build.

### 10.2 Where the Vita gains back memory [A, S]

| Saving | Mechanism | Estimate |
|---|---|---|
| Pointers 8 → 4 bytes | ILP32 | 10-25% of the object heap (pointer-dense: entity lists, AVL sets, arrays of `ExternalPtr`) |
| Textures kept as BC | GXM samples UBC1-5 natively | No RGBA8 decode: 66 MB instead of 397 MB; then Vita quality (drop the top mip): **~17 MB** |
| One-shot sounds | Keep xWMA, decode on play into a small PCM cache (Vita platform audio policy) | ~44 MB → **~2 MB + 2-4 MB cache** |
| Desktop-only rows off | ImGui overlay, update check, derived caches sized for the Vita | small, but avoids surprises |
| Allocator ranges | Engine allocator sized for the device, not 512 MB ranges (Appendix B.4) | avoids reserving what cannot exist |

### 10.3 Target budgets

Main RAM assumes the MEM109 memory mode (365 MiB). PHYCONT (26 MiB) and CDLG (~8.8 MiB) are extra pools the
budgets do not count; they are headroom, used only if a measurement needs them. If Phase 2 measures less, the
Conservative column is the ceiling. All rows are budgets to verify, not measurements.

| Main RAM (application share) | Conservative | Balanced | Aggressive |
|---|---|---|---|
| Code, static data, libstdc++ / newlib | 30 MB | 30 MB | 30 MB |
| Engine heap: package directories, resources (meshes CPU side, animation, UI, strings) | 90 MB | 100 MB | 110 MB |
| Simulation: entities, components, paths, AI (scales with town) | 30 MB | 60 MB | 100 MB |
| Audio: xWMA + decode cache + music stream buffers | 6 MB | 8 MB | 12 MB |
| Save / load buffers (compressed + uncompressed stream of one save) | 16 MB | 24 MB | 32 MB |
| Streaming / decompression scratch, shader translation at first boot | 12 MB | 16 MB | 20 MB |
| Thread stacks, SDL, GXM host-side state, fragmentation reserve | 26 MB | 32 MB | 40 MB |
| **Total** | **210 MB** | **270 MB** | **344 MB** |

| CDRAM / GPU memory | Conservative | Balanced | Aggressive |
|---|---|---|---|
| Textures (BC) | 12 MB (quarter resolution) | 20 MB (half) | 40 MB (full for terrain / UI, half for the rest) |
| Static vertex / index buffers (terrain, meshes) | 30 MB | 35 MB | 40 MB |
| Dynamic rings (instances, UI, particles) x 2-3 frames | 6 MB | 8 MB | 10 MB |
| Display buffers 960x544x4 x 3 | 6 MB | 6 MB | 6 MB |
| Depth-stencil, MSAA | 2 MB (no MSAA) | 4 MB (2x) | 8 MB (4x) |
| Shadow map | 0.5 MB (512², or shadows off) | 2 MB (1024² D16) | 8 MB (2048² D16) |
| Reflection / offscreen targets | 1 MB | 2 MB | 4 MB |
| GXM parameter buffer | 8 MB | 12 MB | 16 MB |
| GXP shaders, patched programs | 2 MB | 3 MB | 4 MB |
| **Total (of ≈112 MB)** | **~68 MB** | **~92 MB** | **~136 MB: over, needs main-RAM textures** |

Notes:

- The Aggressive column deliberately does not fit CDRAM alone: textures and static buffers may live in
  `USER_MAIN_PHYCONT_NC` / mapped main memory (GXM reads main memory, slower than CDRAM). That trade is only
  worth it once CPU, not GPU bandwidth, is the limit.
- **A Vita-specific texture quality setting is required**, and the existing `ext.texture_quality` row
  (Full / Half / with drop) already provides the mechanism: the Vita seeds Half as Android seeds its phone
  defaults (`app_android.cpp` phone seed), with Quarter added for Conservative.
- **Streaming** of textures is not needed for the base game at Half; it would be for mods that add many
  textures. Keep it out of scope.

### 10.4 Fragmentation over long sessions [S, A]

The engine allocator is retail's (`src/engine/system/allocator.cpp`): binned free lists over large ranges with
coalescing. Over hours, a town's growth (entities, paths, strings) interleaves with transient allocations
(save streams, UI). On a 64-bit desktop the address space hides fragmentation; on the Vita, a fragmented range
that cannot hold a 16 MB save buffer is a failed save. Mitigations: allocate the save / load buffers once at
game start (a fixed pool, not per save), keep large transient buffers in their own range, and add a
`[Memory]` heartbeat (largest free block per range, one line a minute) to every soak test.

---

## 11. Simulation optimisation plan

Rule: every change here must leave the simulation's results bit-identical (the [WorldHash] / `[Stress::hash]`
oracle), as every existing OpenBA performance row must.

### 11.1 What is known to be expensive [M, S]

From the phone profile (`P13_PROFILE.md`, `P13_CPU.md`) and desktop SIMPROF phases (`ph_entitylist_ms`,
`ph_citizenlist_ms`, `ph_animation_ms`, …):

| Cost | Share | Character |
|---|---|---|
| `EntityList` walk (component ticks, ext.walk_batch) | ~40% of update | Cache-miss bound: pointer chasing over entities and components |
| `MoveTo::Enter` (nearest-character grid query) | 3.5% of main | Spatial query |
| `CharacterComponent::Tick`, `ModelComponent::Tick` | ~3% each | Per citizen |
| Path search (`GridPathSearch::FindPath`) | 17% of a second core | Already off the main thread |
| `RegionPairCache`, weather, citizen list | small | |
| Draw side (not simulation): gather, clean, sort, `MeshInstance::Update` | larger than the simulation | §9.2 |

### 11.2 ARMv7-specific work

1. **Prefetch distances retuned for the A9** (the P13 work is AArch64-only, `__aarch64__` arms). The A9's
   memory latency in cycles is lower than the A76's (slower core) but its miss handling is weaker: retune
   by measurement, keep only what pays (the P13 protocol).
2. **ARMv7 NEON arms for the culling** (`frustum_cull.h`, draw_gather's box tests): render-side, so NEON's
   flush-to-zero cannot affect simulation results.
3. **Data layout for the walk**: the tree's side records (ext.draw_gather) already prove the method; the
   entity walk's hot fields are candidates for the same treatment, as an extension row with the hash oracle.
4. **Object pooling / fixed-size allocation**: the engine allocator is retail's binned allocator; the
   path-finding pools (`action_pf_pools.cpp`) already pool. Measure allocator time on the Vita before adding any.
5. **Redundant scans**: retail's `FindHome` re-scan grows with the square of the population
   (`perf/README.md` "Houses"); OpenBA's existing exact cuts (`perf:` commits #335) apply unchanged.
6. **Spatial partitioning**: the character grid and region caches exist; no new structure is proposed until a
   Vita profile names a hotspot.

### 11.3 What is not proposed

- No change to the fixed 1/60 s step, iteration counts, AI decisions or job allocation.
- No "Vita simulation mode". A lighter simulation would no longer be Banished, and its saves would play
  differently.

---

## 12. Vita control scheme

Design goals: controller-first; every desktop action reachable without touch; touch optional and additive;
retail's interface and visual identity unchanged; one consistent "virtual cursor + modifiers" model rather
than a different game.

### 12.1 Is a virtual cursor the right primary method?

**Yes, as the primary pointer, with direct controller verbs for the frequent actions.** Banished's UI is
pointer-driven (panels, small buttons, drag areas, road dragging, area tools). Re-authoring every dialog for
focus navigation would be a redesign. A virtual cursor reuses every existing dialog and hit test; direct verbs
remove the cursor travel for the 80% actions. The engine already accepts injected mouse state
(`src/diag/mouse_inject.cpp` for harnesses, `ext.touch_pointer` for phones), and `Input::Device` has a joystick
channel (4 pads x 18 inputs) and retail's key-binding UI already knows a "Gamepad" device
[S, `src/engine/input/Device.h:47,104-116`, `src/game/Dialog/optionsdialog.cpp:188-199`].

### 12.2 Mapping

| Input | Normal (world) | With L held (camera modifier) | In a dialog / menu |
|---|---|---|---|
| Left stick | Move virtual cursor (acceleration curve; slows over UI elements, "sticky" over buttons) | — | Move cursor |
| Right stick | Pan camera | Rotate (X) / zoom (Y) | Scroll lists / panels |
| D-pad | Pan camera in steps | Rotate 90° (←/→), zoom step (↑/↓) | Step focus between buttons (snap cursor) |
| Cross (✕) | Left click: select, place, confirm, drag start/end | — | Activate |
| Circle (○) | Right click: cancel tool / close panel / deselect | — | Back / close |

Confirm and cancel follow the console's setting: Japanese consoles confirm with ○. Read it with
`sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, …)` and swap ✕ and ○ in the table above, as
TheXTech does (`src/control/joystick.cpp:902`). [F]

| Square (□) | Open the radial build menu at the cursor | — | Alternative action (e.g. "+" in spinners) |
| Triangle (△) | Toggle the info/inspect cursor; on a citizen: follow | — | Tooltip pin / help |
| R (hold) | Precision cursor (slow) | | Precision |
| L (hold) | Camera modifier (above) | | |
| L + R | Rotate building being placed | | |
| Start | Pause menu (save / load / options / quit) | | |
| Select | Speed cycle: pause → 1x → 2x → 5x → 10x | | |
| Select (hold) | Overlay/town-stat radial (Town Hall, professions, statistics, overlays) | | |
| Rear touchpad | Optional: two-finger drag = pan, pinch = zoom | | |
| Front touch | Optional: tap = click at the point (cursor jumps there), drag = drag | | Tap buttons directly |

Building placement: Square → radial (top level: Housing, Food, Resources, Services, Town, Roads, Demolish,
Clear) → sub-radial picks a building → the building follows the cursor → L+R rotates → Cross places → Circle
cancels. Roads and areas: Cross to start, move, Cross to end (no button held during the drag, so the stick can
move freely). Demolish / clear: the same Cross-start / Cross-end area model.

Citizen selection: Triangle toggles an inspect mode where the cursor snaps to the nearest citizen or building
under it (a render-side pick using the engine's own picking, `src/engine/picking/`), Cross opens its panel.

Tooltips: shown after the cursor rests for retail's delay; Triangle pins one open (useful for production
chains on a small screen).

### 12.3 Implementation

A new row `ext.gamepad` (class A, default on on the Vita, available on desktop with any SDL gamepad):
reads SDL gamepad + touch, drives the cursor through the same injection seam ext.touch_pointer uses, maps
verbs to the engine's existing tool / camera calls (`PlayerToolManager::UpdateCamera` hooks, the camera hooks
ext.touch_mode already calls), and draws the radial menus as ordinary UI dialogs built from retail's own
toolbar descriptions (no new art: retail icons). It is testable on desktop with an Xbox / DualShock pad, so
most of the work happens without a Vita.

---

## 13. UI adaptation plan

960x544 is 0.28x a 1080p desktop's area. Retail's UI at 100% scale is already small at 1280x720.

| Element | Plan |
|---|---|
| UI scale | Retail `_uiScale` (layout units per pixel). Vita default chosen so retail's smallest font renders at ≥ 9 px cap height; measure readability on the device, not on a PC monitor at native size |
| Fonts | FreeType rasteriser (already used on Linux / Android) with hinting on; sharp_ui at integer scales; FrancophilSans |
| Toolbar | ext.touch_mode's per-dialog scale seam (`UserInterface::_extDialogScale`) gives the toolbar its own scale; the radial menu replaces most toolbar travel |
| Panels (building info, Town Hall, statistics) | Kept, at the global UI scale; positioned by ext.phone_menu's placement seam so they do not cover the cursor's target |
| Tooltips | Larger delay-free pins (Triangle); wrapped to ≤ 45% screen width |
| Resource bar | Retail's, at the global scale; a compact mode as an option |
| Overlays / minimap | Unchanged; minimap clipping via ext.minimap_outline_clip |
| Camera zoom range | Narrowed by the Vita profile at the far end (render cost and readability) |
| Safe area | Not needed on the Vita screen (no notch); the PSTV over HDMI may want a margin |

What the Android work gives, and what it does not: the scale seams, the loading-screen / render-scale coupling
(`P9_LOADING_SCALE.md`) and the phone dialog placement are directly reusable. The touch D-pad, on-screen zoom
buttons and finger-sized targets are not the Vita's primary model: they assume no physical controls.

---

## 14. Game data loading plan

### 14.1 Compatibility [S]

The retail `WinData/*.pkg` packages load through endian-neutral, pointer-size-neutral code (§3.4); the data
model check of §5.1 shows nothing in the format depends on x64 except what the serializer reads field by field.
**No conversion step is needed before the packages can be read.** What can be done at load, per AGENTS.md §1
rule 7 (transform the player's own data on the player's device, never ship it):

| Resource | Load path | Vita work |
|---|---|---|
| Packages, compression | `ReadPackfile`, custom LZ | Handle-based reads (no mmap); a read-ahead buffer sized for the memory card |
| Textures (BC1/3/4) | ImageBuffer levels | Upload as UBC; drop top mips per texture quality; non-power-of-two (if any) decoded to RGBA |
| Shaders (DXBC) | DXBC → SPIR-V → Cg → GXP | First boot compiles (minutes, measured in Phase 5), cached under `ux0:data/OpenBA/cache` |
| Fonts | FreeType + bundled FrancophilSans (as desktop) | — |
| Sounds (xWMA) | wmadec | Keep compressed; decode on play (§10.2) |
| Music | Streamed xWMA | Unchanged |
| Mods (`.pkm`) | Delta packages | Supported; textures follow the Vita quality setting |

### 14.2 Installation flow

1. Install the VPK (VitaShell). It contains the executable, fonts, licences, no game data.
2. Copy the player's own `WinData` folder (from their GOG / Steam install of Banished 1.0.7) to
   `ux0:data/OpenBA/WinData/`. A desktop helper script (`tools/vita/prepare_data.py`) may *verify* the copy
   (hashes against the expected 1.0.7 package list, which is metadata, not content), never alter it.
3. Ensure `ur0:data/libshacccg.suprx` exists (the same one vitaGL ports use; the player extracts it with
   ShaRKBR33D / the PIB tool). The game cannot ship it.
4. Launch. The first boot runs the data check (`src/app/game_data_check.cpp` already validates packages):
   - Missing packages → a full-screen message naming the folder and the missing files, then exit.
   - Wrong version → a message naming the version found.
   - Missing `libshacccg.suprx` and no GXP cache → a message explaining how to obtain it.
   - Not enough memory for the selected profile → fall back to Conservative and say so.
5. First boot: shader compilation with a progress bar (the loading screen exists), then the main menu.
6. New game or load. Saves live where a desktop player would expect them in their Documents folder.

---

## 15. Save compatibility plan

### 15.1 Facts [S]

- Saves are written by the same `IO::Serializer` / `BinaryWriter` stream as packages, with a 12-byte header and
  a version (`Serializer.h` banner), compressed with `System::Compression`. Every scalar is written at a fixed
  width (`SerializeInt` 4 bytes, `SerializeInt64` 8, `SerializeFloat` 4…); object references are written as
  serialized handles through `InternalBasePtr::Serialize` / `ExternalPtr`, not raw addresses.
- No `size_t`, `long` or pointer is written raw: `tools/abi_audit.py` forbids them in pinned layouts, and the
  raw `SerializeBytes` calls write pixels, vertices, PCM and a 4-byte name-database context field only
  (`namedatabase.cpp:76`), all fixed-size data.
- Little-endian on both sides; IEEE-754 floats on both sides.
- OpenBA's `tools/resave_gate/resave_gate.sh` re-saves retail saves and compares: the oracle for "save
  bytes unchanged".

### 15.2 Expectation and verification

**Expected [H]: a Vita save loads on desktop OpenBA and retail Banished 1.0.7, and vice versa, byte-compatible.**
Verification (Phase 8):

1. Desktop → Vita: load each resave-gate save on the Vita; compare a post-load world hash with desktop's.
2. Vita → desktop: save on the Vita, load on desktop and in retail; run the resave gate on the Vita-written file.
3. Round trip: desktop save → Vita load → Vita save → byte comparison with the desktop re-save of the same
   state (the resave gate's method).
4. Determinism: N steps after load, world hashes equal on both (needs `fix.stable_order`-style repeatable
   paths: async path workers make arrival time wall-clock dependent in retail's own design).

Possible unavoidable differences: none known. Mods and extension state in saves (`ext.savetail`) follow the
same serializer. A Vita-only extension row must not write save data a desktop build cannot skip; `savetail`
already handles unknown tails.

### 15.3 Save integrity on the device

- Write to a temporary file, flush, then rename over the old save (atomic on the memory card's filesystem
  [A, verify]); keep one backup.
- Save memory: the compressed save is built in a buffer allocated at game start (§10.4); a large town's save
  size is measured in Phase 8 and the buffer sized with 2x headroom.
- `ext.background_save` (save on a worker) reduces the hitch; it must use core 2 / 3, not the render thread.

---

## 16. Performance targets and test matrix

### 16.0 Profiling workflow (from research §6)

1. **OpenBA's own instruments first:** SIMPROF phase lines, `[Stress::hash]`, frame-time and boot-memory lines,
   plus a `[Memory]` heartbeat with `sceKernelGetFreeMemorySize`. They run on any retail Vita with no plugin.
2. **External checks on retail:** ViBeS (frame time between flips, from a `sceDisplaySetFrameBuf` hook) and
   PSVshellPlus (FPS, per-core load, memory). They confirm the game's own numbers from outside.
3. **Classify each slow frame:**
   - CPU-bound: the main thread is over 33 ms while the render thread waits.
   - GPU-bound: the render thread waits on GXM notifications, or the display queue backs up.
   - Memory-bound: free memory falls, or the allocator's largest free block shrinks.
4. **Optional, developers only:** psp2-tooling's CoreSight sampler, Razor GPU metrics and clang PGO. They need
   DevKit firmware modules the developer decrypts themselves, so no gate depends on them.
5. **Emulator (Vita3K):** draw counts and correctness only, never timings.

### 16.1 Primary targets

| Target | Measure | Pass |
|---|---|---|
| Frame rate | Presented frames per second (vblank-counted) | 30.0 in Conservative / Balanced for the town sizes declared supported |
| Frame pacing | Present-to-present interval | ≥ 99% of frames at 33.3 ms ± 1 ms over 10 minutes; no interval > 66.7 ms except load / save |
| Simulation rate | Sim steps per wall second at 1x | 60.0 for supported town sizes |
| Input latency | Button to cursor movement on screen | ≤ 3 frames (100 ms) |
| Load time | Main menu → playable, medium map, cached shaders | ≤ 60 s [A, to be revised with Phase 5 data] |
| First boot | Shader compilation | Measured; progress shown; no target until measured |
| Save | Save hitch on the main thread | ≤ 100 ms with background save; save completes ≤ 10 s |
| Memory | Peak main / CDRAM | Within the profile's budget (§10.3) with ≥ 10% free |
| Stability | 3-hour soak at 2x speed | No crash, no leak (heap high-water stable after the first hour), no failed save |

### 16.2 Test matrix

Each scenario is a reference save made on desktop OpenBA (so every platform plays the same town), run at 1x,
then at the highest speed that keeps 60 steps/s, Conservative and Balanced profiles, 3 cores and 4 cores.

| # | Scenario | Citizens / entities (to record) | Measures |
|---|---|---|---|
| S1 | Empty map, no town (main menu → new map) | 0 | Draw-prep floor (forest view), memory floor |
| S2 | Founding town (retail Easy start) | ~20 | Sim floor |
| S3 | Small town | ~50-80 | First real gate: must be 30 FPS |
| S4 | Medium town | ~150-250 | Primary target |
| S5 | Large town | ~400-500 | Stretch |
| S6 | Stress town (`BANISHED_STRESS`, 800 citizens) | 800 | Degradation behaviour, sim ms/step |
| S7 | High tree density (forester-heavy map, zoomed out over forest) | — | Draw prep, instancing |
| S8 | Heavy pathfinding (long roads, many workplaces, traders) | — | Path worker load |
| S9 | Late game (year 50+ save) | — | Long-session memory, fragmentation |
| S10 | Load the largest save; save it; reload | — | Load time, save memory, integrity |

Realistic citizen-count targets come out of S2-S6 measurements in Phase 6 / 9. **None is promised here.**
The first data point is S4-sized (150 citizens, stress town, §9.2): the simulation fits a 30 FPS frame with room
to spare; the frame as a whole does not until draw preparation is cut by roughly a factor of four.

### 16.3 Graceful degradation, in order of preference

1. **Render-only reductions** first: shadow resolution → shadows on buildings only → off; far-tree density;
   water reflection size; distant-citizen animation rate; MSAA off; camera zoom-out limit.
2. **Adaptive simulation speed**: retail's accumulator clamp already slows the game below real time instead of
   skipping work; the speed selector shows the *effective* speed when it falls below the chosen one.
3. **Never**: fewer simulation iterations than the speed implies, skipped component ticks, approximated AI, or a
   longer step than 1/60 s. These change results and break save compatibility of behaviour.

---

## 17. Development milestones

Effort: S = days, M = 1-3 weeks, L = 1-2 months, XL = more (one experienced developer with Claude Code
sessions). "Desktop builds kept green" applies to every phase: all four CI checks pass on every merge.

### Phase 1: Feasibility audit (this document) **[done except data-dependent items]**
- Files: `docs/PORTING_VITA_DESIGN.md`, `docs/PORTING_VITA_TASKS.md`.
- Remaining: Experiment 1 (shader audit on PC with the player's data); desktop measurements of the unknowns of
  §10.1 (mesh / terrain memory, heap by type) with the Vulkan backend's allocation statistics.
- Success: Experiment 1 passes or yields a finite rewrite list.
- Risk: the shader audit fails broadly, which would move the effort into shader rewrites (still feasible: the
  tree already rewrites SPIR-V for Vulkan in `shader_rewrites.cpp`).

### Phase 2: Vita toolchain bring-up (M)
- Files: `src/engine/abi.h`, new `src/engine/abi_pin.h`, the pin codemod (sliced PRs), `VSlot.h` (`__arm__`),
  `stress_harness.h` guard, Vulkan handle overloads, `CMakeLists.txt` (`-mms-bitfields` only for x86, a
  `vita.toolchain.cmake` configuration), `src/platform/vita/*` (minimum: app, file, thread, sync, time,
  allocator, cpu), `src/render/null/`.
- Dependencies: VitaSDK (pinned autobuild), SDL3 configured for Vita, taiHEN headers.
- Tasks: ILP32 layout pins (§5.3); `unit` passes on ARMv7 Linux under qemu in CI (a fifth, non-blocking job);
  a Vita VPK that boots, prints the memory available, and runs `unit`'s behaviour tests on the device.
- Success: OpenBA's `unit` behaviour tests pass on a real Vita; memory and core-count facts recorded.
- Risks: newlib / libstdc++ gaps (`std::filesystem`, TLS); maintainers' acceptance of the pin change.

### Phase 3: Basic rendering (M via VkVita, then L for GXM)
- Files: `src/render/vulkan/*` (1.0 path, VMA 1.0, SDL / display surface), VkVita pinned as a dependency.
- Tasks: triangle → retail main menu rendered through VkVita; shader chain on device; GXP cache.
- Success: the main menu and a loaded town render recognisably at any frame rate; draw statistics recorded
  (draws, instances per draw, uniform bytes per frame) → **decision R-7: GXM backend or stay on VkVita**.
- Risks: shader translation failures (Experiment 1 predicts them); VkVita bugs.

### Phase 4: Engine initialisation (S-M)
- Engine startup on the device with the allocator seam, settings, data check, logging; main menu responsive.
- Success: boot to the main menu reliably 20/20 times; boot log shows memory per subsystem.

### Phase 5: Game data loading (M)
- Package reads tuned for the memory card; texture quality at load; compressed one-shot audio; first-boot
  shader compile with progress.
- Success: new game and every resave-gate save load; load time and peak memory recorded per profile.

### Phase 6: Simulation (M) — **the go / no-go gate**
- Experiment 2 on the device with the null backend; then with rendering off-screen.
- Success: world hashes equal desktop's; ms per step recorded for S2-S6; citizen-count targets set from data.
- Risk: the step costs more than ~12 ms at 150 citizens → re-scope to "playable at 20-30 FPS".

### Phase 7: Playable prototype (L)
- GXM backend (if R-7 chose it) reaches parity with the VkVita image; `ext.gamepad` cursor, camera, click;
  30 FPS pacing.
- Success: a founding town plays for 30 minutes with controller only.

### Phase 8: Full gameplay (L)
- Radial build menu, all tools (roads, areas, demolish), every dialog reachable; save / load; cross-platform save
  tests (§15.2); suspend / resume.
- Success: a full game from start to a 100-citizen town on the Vita alone; saves move both ways.

### Phase 9: Performance optimisation (L-XL)
- Vita render profile tuning; ARMv7 prefetch / NEON culling; core placement; fourth-core plan; parallel draw
  preparation (gated); measured against §16.
- Success: §16.1 targets met for the town sizes Phase 6 declared supported.

### Phase 10: Release preparation (M)
- VPK packaging (LiveArea assets made for OpenBA, no Banished art), installation guide, configuration menu
  entries, licences (GPL-3.0, LGPL relink offer for wmadec, GPL-3.0-or-later notice for the VkVita translator, LGPL-3.0 relink offer for vitaShaRK, MIT notice for dxbc-spirv),
  soak tests, a release checklist mirroring the desktop `release` skill.

---

## 18. Technical risks

| Risk | Likelihood | Impact | Early warning | Mitigation |
|---|---|---|---|---|
| CPU too slow for 30 FPS beyond small towns | High | High | Phase 6 step cost, Phase 3 draw stats | Render profile; core placement; honest supported-size statement |
| Retail shaders fail SPIR-V → Cg | Medium | High | Experiment 1 | Rewrite passes; hand-written Cg is NOT allowed (it would be a derivative of retail shaders); rewrites are transformations applied at load |
| Memory over budget | Medium | High | Phase 4-5 boot memory lines | Quarter textures, smaller allocator ranges, audio policy, Conservative profile |
| `libshacccg.suprx` dependency deters players | Medium | Medium | — | Clear first-boot message; it is already standard for vitaGL ports |
| Shader compile time on device too long | Medium | Medium | Phase 3 | Compile at first boot only, cache; parallel compile if reentrant |
| Maintainers reject the layout-pin change | Medium | High | Phase 2 PR review | Discuss the macro design first; slices; zero behaviour change on LP64 |
| VkVita defects block bring-up | Medium | Low | Phase 3 | Skip to GXM backend directly |
| Fourth core unusable / unstable with CapUnlocker | Medium | Low | Phase 9 probe | Plan A is the baseline |
| Memory-card I/O slow → long loads | Medium | Medium | Phase 5 | Read-ahead, ext.package_cache / decode_ahead, SD2Vita recommendation |
| Thermal / clock behaviour | Low | Medium | Soak tests | The Vita runs fixed clocks; no governor |
| Long-session fragmentation | Medium | High (failed saves) | Phase 9 soaks | Fixed save buffers, range separation, heartbeat |
| LGPL static-link obligations (wmadec) | Low | Medium | Release review | Relink offer (object files) as AGENTS.md §6 allows |
| Floating-point divergence ARMv7 vs x64 | Low | High (save behaviour) | Experiment 2 hashes | FPSCR propagation, no NEON in sim, msvc_libm |

---

## 19. Unknowns requiring experimentation

| # | Unknown | How to test | Phase |
|---|---|---|---|
| U1 | Do all retail shaders translate DXBC → SPIR-V → Cg? | Experiment 1 on PC with the player's data | 1 |
| U2 | ms per simulation step on the A9, by town size | Experiment 2 (null backend, reference saves) | 2/6 |
| U3 | Are ARMv7 world hashes identical to x64? | Experiment 2 | 2/6 |
| U4 | Application main-RAM and CDRAM available in each memory mode | `sceKernelGetFreeMemorySize` at boot, both param.sfo settings. **Extended mode (ATTRIBUTE2=12), measured 2026-12-16 in `OpenBAUnit.vpk` after the 96 MB newlib heap and a 9 MB ELF: 249.0 MB user, 112.0 MB CDRAM, 26.0 MB PHYCONT free [M]**; the default mode is not measured | 2 |
| U5 | OpenBA heap after load, by type; entity bytes per citizen | Boot / load memory lines (desktop first, then Vita). **GPU side measured on desktop (V1-4, §10.1); the CPU heap by type and per citizen stay open** | 1/5 |
| U6 | Mesh + terrain vertex memory | Vulkan backend allocation statistics on desktop. **Desktop measured (V1-4, §10.1): 24.4 MB vertex + 3.3 MB index** | 1 |
| U7 | Draws, instances per draw, uniform bytes per frame in S1/S4/S7 views | Backend counters (desktop Vulkan now; VkVita in Phase 3). **Desktop measured (V1-4, §10.1): 183 / 3.1 / 141 KB (S1), ~550 / 7 / ~0.5 MB (S4), ~880 / 24 / ~1.5 MB (S7)** | 1/3 |
| U8 | GXP compile time for the retail shader set on device; compiler reentrancy | Phase 3 log | 3 |
| U9 | Hardware shadow compare / filtering in GXP | A small GXM sample | 3 |
| U10 | Fourth-core share left by the system | Calibrated spin loop on core 3 vs core 0, CapUnlocker on | 9 |
| U11 | Memory-card read throughput (ux0 internal card vs SD2Vita) | Timed package reads | 5 |
| U12 | Save size of a large town; save time | S10 | 8 |
| U13 | Readability of retail fonts at the chosen UI scale on the real screen | Device photos, player tests | 7 |
| U14 | `std::thread`, TLS, `std::filesystem` in VitaSDK's libstdc++ | Phase 2 unit run | 2 |
| U15 | Atomic rename on the memory card | Write / rename / power-cycle test | 8 |

---

## 20. Recommended initial proof of concept

In order, each a small, reviewable piece; stop and re-plan if any fails:

1. **Experiment 1 (PC)**: `tools/vita/shader_audit` — DXBC → SPIR-V (existing converter, linked from the unit
   build) → Cg (VkVita's `spirv2cg` sources) for every shader in the player's packages; CSV of results. Runs on
   Linux; needs no Vita. (Tasks V1-*)
2. **ILP32 in CI**: the `abi_pin.h` design agreed with the maintainers, then the ARMv7 `unit` run under qemu as
   a non-blocking CI job (this investigation already did it by hand). (Tasks V2-*)
3. **Experiment 2 (Vita)**: a headless VPK (null backend) that mounts `ux0:data/OpenBA/WinData`, loads the
   reference saves, runs 3,600 steps each, prints ms/step, peak memory and world hashes. **This is the
   go / no-go.** (Tasks V3-*)
4. Only then: VkVita bring-up of the main menu (Phase 3).

---

## Appendix A. Sources

OpenBA tree (paths as cited). The full repository table (commits, licences, access) is in
[`VITA_ECOSYSTEM_RESEARCH.md`](VITA_ECOSYSTEM_RESEARCH.md) §1. External, all read in this investigation:

- VkVita: <https://github.com/DrDecki/vkvita> (`README.md`, `docs/COVERAGE.md`, `docs/SHADERS.md`,
  `docs/SDL3.md`, `src/vkv_draw.c`, `src/vkv_dispatch.c`)
- vkQuake2 for Vita: <https://github.com/DrDecki/vkquake2-vita> (`README.md`, `vita/sys_vita.c`, `vita/vita.h`)
- vitaGL: <https://github.com/Rinnegatamante/vitaGL> (`README.md`)
- VitaSDK headers: <https://github.com/vitasdk/vita-headers> (`psp2/kernel/cpu.h`,
  `psp2/kernel/threadmgr/thread.h`, `psp2/gxm.h`, `psp2/power.h`, `psp2common/kernel/sysmem.h`)
- CapUnlocker: <https://github.com/GrapheneCt/CapUnlocker> (`main.c`, `README.md`); GameBrew pages for
  CapUnlocker and ReSys12
- SDL3 Vita port: `third_party/SDL` (`CMakeLists.txt`, `src/{video,audio,joystick}/vita`) and
  <https://wiki.libsdl.org/SDL3/README-vita>

---

## Appendix B. Vita platform layer (detail for §3, §9, §10, §14)

### B.1 Structure (proposed)

```
src/platform/vita/            whole-file twins, the Android rule
  app_vita.cpp                main(), PreSdlInitHints / PostSdlInit / Shutdown; clocks 444/222/222/166 with read-back;
                              memory-mode check; sceKernelPowerTick while playing (screen stays on, as vitaET
                              sys_main.c:545); a sceMsgDialog and clean exit when libshacccg.suprx is missing and
                              the GXP cache is empty (vitaET sys_main.c:565-579)
  allocator_vita.cpp          System::MemoryAllocator platform seam over memblocks (Appendix B.4)
  cpu_vita.cpp                topology: 3 or 4 cores (probe the SYSTEM mask), affinity, priorities
  file_vita.cpp               open/read/seek/close via sceIo (or newlib), directory listing via sceIoDopen
  file_map_vita.cpp           FileMapOpen returns false: the handle path is taken
  memory_vita.cpp             LowMemoryDevice() = true; free-memory query for the [Memory] heartbeat
  os_vita.cpp                 paths: ux0:data/OpenBA/ (game data, saves, settings, caches)
  settings_vita.cpp           settings.cfg under ux0:data/OpenBA/Documents/Banished/
  thread_vita.cpp             Platform::Thread* over sceKernelCreateThread (stack size, affinity, priority)
  sync_vita.cpp               mutex / event / semaphore over sceKernelLwMutex / EventFlag (or pthread)
  time_vita.cpp               sceKernelGetProcessTimeWide (µs)
  input_vita.cpp              SceCtrl / SceTouch -> the engine's keyboard, mouse, joystick channels (§12)
  display_size_vita.cpp       960x544, density 1
  perf_hint_vita.cpp          clock requests; power / suspend notifications
  net_vita.cpp                Not supported (answers false)
  font_raster_vita.cpp        FreeType (shared with POSIX)
src/diag/vita/                crash and hang reporting into ux0:data/OpenBA/logs; no signal handler
```

### B.2 SDL or direct VitaSDK

| Function | Choice | Why |
|---|---|---|
| Video / window | Native: GXM backend owns the display | SDL's Vita video driver either uses its own GXM renderer or GLES (PVR/PIB); neither must run next to our GXM context. SDL video initialised without a renderer, or not at all |
| Events, gamepad, touch | **SDL3** (joystick + touch drivers exist) with a Vita input layer on top; direct `sceCtrl` only if SDL drops the rear touchpad data needed (§12) | Reuses `src/platform/sdl/input_sdl.cpp` and the touch work |
| Audio | **SDL3** audio (Vita driver over `sceAudioOut`) | `src/platform/common/audio_feed.cpp` already feeds SDL; nothing to gain from direct calls |
| Threads, sync | **Direct VitaSDK** | Affinity, priority, stack size and core 4 need `sceKernelCreateThread` parameters SDL does not expose |
| Files | newlib for streams, `sceIo` for directory listing | |
| Timing | Direct (`sceKernelGetProcessTimeWide`) | |
| Suspend / resume | `sceAppMgr` events (via SDL's lifecycle events where available) | |

### B.3 Filesystem and paths

```
ux0:data/OpenBA/WinData/*.pkg       the player's retail packages (copied by the player)
ux0:data/OpenBA/Documents/Banished/ settings.cfg, Save/ (retail layout), so a save folder copies 1:1 to a PC
ux0:data/OpenBA/cache/              derived-data cache: SPIR-V, GXP, transcodes (player-local, never shipped)
ux0:data/OpenBA/mods/               .pkm mod packages
ux0:data/OpenBA/logs/               standalone_*.log, boot state
app0:                               the VPK: executable, FrancophilSans fonts, licences, no game data
```

The existing `user_dir_override.cpp` and `dir_chain.cpp` handle relocating the documents directory.

### B.4 Memory allocator seam

`Engine::Startup(cmdLine, 0x200, 0, false)` [S, `src/game/Game/game_main.cpp:6`] asks the allocator for 512 MB
ranges, reserved and committed on demand (`VirtualAlloc` / `mmap(PROT_NONE)` + `mprotect`). The Vita has no
reserve/commit. The Vita seam:

- `reserve` = `sceKernelAllocMemBlock(USER_RW, size)` (cached main memory, committed, zeroed once), `commit` =
  nothing to do (the memory is already committed), `decommit` = **zero-fill** of the range, because the engine
  relies on a re-committed page reading zeros (what `VirtualAlloc` and `mmap` give), `release` =
  `sceKernelFreeMemBlock`. Implemented in `src/platform/vita/allocator_vita.cpp`.
- The minimum range size becomes a platform value: **32 MB** ranges on the Vita instead of 512 MB. The engine
  passes `minRangeMB` from `Platform::Memory::AllocatorRangeMB(0x200)` (a new hook, `platform_memory.h`: it
  returns its argument on every other platform, so retail's call is unchanged there; `memory_vita.cpp` caps it
  at 32).
- Threads stay on newlib's pthread (pthread-embedded) for the first build; the explicit per-thread mask and
  priority of V2-15b come after the first boot.
- The number of memblocks a process may hold is limited [H: measure]; 32 MB ranges keep the count low.
- newlib's heap (`_newlib_heap_size_user`) serves the C++ runtime and third-party mallocs: size it explicitly
  (e.g. 48 MB) so it cannot starve the engine allocator, or route `malloc` to the engine allocator. Shipped
  ports use 120-232 MiB newlib heaps because they have no allocator of their own (research §5); OpenBA does.
- kubridge's `MemReserve`/`MemCommit` would give real reserve/commit, but its offsets cover firmware 3.60 and
  3.65 only and it is a kernel plugin: **not used**.

### B.5 Display, timing, suspend, exit

- 30 FPS pacing as in §8.3. Frame time is measured with the process clock; the simulation's 1/60 s step is
  unchanged.
- Suspend (PS button, sleep): on the suspend event, the render thread finishes and idles; audio pauses; no save
  is forced (the system resumes the process image). On resume, GXM needs no re-creation [A, standard Vita
  behaviour; verify]. **Saving on suspend is not safe** (the system may suspend mid-write); offer a quick save
  in the pause menu instead.
- Exit: `sceKernelExitProcess(0)` after `Engine::Shutdown` from the pause menu's Quit; no auto-save on exit.

### B.6 The Vita render profile (an extension row)

`ext.vita_profile` (class A, render-only, default on on the Vita, off elsewhere): one row that owns the Vita's
render knobs. It changes nothing in the simulation:

| Knob | Conservative | Balanced | Aggressive |
|---|---|---|---|
| Max camera distance (zoom-out limit) | retail's mid zoom | between mid and max | retail max |
| Shadow map | off | 1024², sun shadows from buildings and citizens only | 2048², all casters |
| Tree draw distance / far-tree density (render only) | short / sparse | medium | retail |
| Water reflection target | off (retail low-quality path) | 1/4 screen | 1/2 screen |
| MSAA | off | 2x (cheap on-tile) | 4x |
| Texture quality | Quarter | Half | Full UI + terrain, Half rest |
| Distant citizen animation | every 4th frame beyond N metres | every 2nd | every frame |

"Every Nth frame" animation for distant citizens is a render-side skip of the *visual* pose update only
(`MeshInstance::Update`); the simulation's positions and states are untouched. It is the same class of change
as ext.anim_batch.

### B.7 Logging

The tree's log rules (AGENTS.md §3) apply; on the Vita every stderr line is a memory-card write, slower than a
desktop disk. The release build strips `printf` (`log_strip.h`) as elsewhere.

### B.8 Configuration

`settings.cfg` as on every platform. Vita defaults are seeded the Android way (keys added only when absent):
render profile, texture quality, UI scale, controller scheme.

### B.9 A null render backend

For Experiment 2 and for CI: `src/render/null/` (every companion answers success with no API, draws do
nothing). It is also a cheap Linux/Windows CI target that runs the simulation headless with the stress harness.

---
