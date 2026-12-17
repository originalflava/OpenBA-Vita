# OpenBA on the PS Vita: task list

The working list for Claude Code sessions on the Vita port. Design and evidence: [`PORTING_VITA_DESIGN.md`](PORTING_VITA_DESIGN.md)
(section numbers below refer to it). Reuse and licences: [`VITA_ECOSYSTEM_RESEARCH.md`](VITA_ECOSYSTEM_RESEARCH.md). NOT RETAIL.

**Status (branch `vita/phase2-bringup`, not yet reviewed or merged).** Written: V2-1, V2-2, V2-4, V2-7 (as
one codemod, `tools/abi_pin_codemod.py`, ahead of the V2-5 design discussion it was meant to follow: the
maintainers should review it as that design), V2-12, V2-14 (in `CMakeLists.txt`, using VitaSDK's own toolchain
file rather than a copy in `cmake/`), V2-15 and V2-16. The branch builds with VitaSDK and runs on a PS Vita (three cores, null backend): it boots,
builds a medium map and runs the 150-citizen stress town to the end [M]. G3 has a first answer from that run
(V3-5 below); V3-2 to V3-4 (reference saves, desktop hash comparison) are still open, so G3 is provisional.
V2-3, V2-6, V2-8 to V2-11, V2-13, V2-15b, V2-15c and V2-17 were open when this list was last audited.
V1-1 and V1-2's translation census are done: 465 / 465 retail permutations translate to Cg with one rewrite
(G1's translation half, below V1's table). V1-2b found one more class, packed varyings (18 permutations,
below), now fixed by a second rewrite (465 / 465 pixel-identical). The device compiled 456 / 465 before that
fix and **465 / 465 with it: GATE G1 passed** (2026-12-16). V1-4's desktop numbers are in design §10.1 (2026-12-16). The Vita build's steps are in
`src/platform/vita/README.md`.

## Rules every task follows

- **The design comes first.** Do not start a phase before its gate (marked **GATE**) has passed and its result
  is written into the design document.
- Keep the architecture. A replacement needs a measurement that says the current code cannot do the job.
- **The tree's rules hold:**
  - No game content in the tree, the VPK or any package. That includes compiled GXP built from retail shaders.
  - No `getenv`.
  - Platform code lives in whole-file twins under `src/platform/vita/`, never in `#if` inside app, game or engine code.
  - Guard ARM code by ABI (`__arm__` / `__aarch64__`).
  - A renderer is `src/render/<name>/` with its own `backend.cmake`.
  - Behaviour retail lacks goes in an `ext.*` / `fix.*` row.
  - Source edits are made with Edit/Write.
- **Desktop stays green.** The four CI checks (Windows, Linux, macOS, Acceptance) pass on every PR. Run
  `tools/build.sh unit` locally. Gameplay, render and world-build changes also go through the Windows gate and
  `tools/resave_gate/resave_gate.sh Gate`, run by the maintainer.
- **Do not change simulation results.** Every performance change keeps the world hash (`[Stress::hash]` /
  `[WorldHash]`) bit-identical to desktop. There is no "Vita simulation mode".
- **Every change answers "not supported"** where it cannot do a feature. It never removes a feature silently.
- **Do not promise a citizen count** until V3-5 has measured one.
- **Label claims** in the docs you touch: [F] fact, [S] source, [M] measured, [A] assumption, [H] hypothesis.
- **The fourth core is optional.** Never depend on CapUnlocker or ReSys12.
- **VitaSDK APIs:** use only functions that exist in the pinned vita-headers. When unsure, cite the header and line.

Size: S = up to 3 days, M = 1-3 weeks, L = 1-2 months.

---

## V1. Experiment 1: shader translation census (PC, needs the player's data) — Phase 1

| ID | Task | Files | Size | Done when |
|---|---|---|---|---|
| V1-1 | Vendor VkVita's SPIR-V → Cg translator (`vkv_spirv*.c`, `vkv_spirv_cg.c`, `vkv_spirv_lower.c`, **GPL-3.0-or-later**) at a pinned commit; add a `THIRD_PARTY_NOTICES.md` row naming that licence | `third_party/vkvita_spirv/`, `THIRD_PARTY_NOTICES.md` | S | Builds as a static library on Linux |
| V1-2 | Host tool `tools/vita/shader_audit`. It enumerates every shader in the player's `WinData` packages, then runs DXBC → SPIR-V (the existing converter, `src/render/vulkan/shader_convert.cpp`, including `shader_rewrites.cpp`) → SPIR-V 1.3 legalise → Cg. It writes a CSV per shader with: result, failing construct, varyings, texture units, uniform bytes. It writes nothing derived from the shaders into the tree | `tools/vita/shader_audit/` | M | The CSV covers 100% of the retail shader set |
| V1-2b | Correctness half of the census: adapt VkVita's `tests/spirv/difftest.py` method. Render each translated shader on lavapipe from SPIR-V and from the Cg (parsed back as HLSL), then compare the pixels. It runs locally only, on the player's data | `tools/vita/shader_audit/` | S | Per-shader pixel diff in the CSV |
| V1-3 | Classify the failures: bit casts, `uint`, integer textures, >12 varyings, interface structs, comparison samplers. For each class, propose a SPIR-V rewrite pass, applied at load | design doc §6, §7 row 17 | S | **GATE G1:** every shader translates, or every failure belongs to a class with a known rewrite |
| V1-4 | Desktop measurements of the §10.1 unknowns: mesh and terrain vertex memory, heap by resource type after load, and draws, instances per draw and uniform bytes per frame for the S1, S4 and S7 views | Vulkan backend counters, `perf/` | S | Numbers written into §10.1 and §19 (U5-U7) |

**V1, first census (2026-12-16) [M].** V1-1 done: the translator is vendored at `third_party/vkvita_spirv`
(VkVita `a20c565`, GPL-3.0-or-later, unmodified, built against the pinned SPIRV-Headers). V1-2 done for the
translation half: `tools/vita/shader_audit` (`build.sh` builds it on Linux or in a `gcc` container) runs every
permutation of the install (v1.0.7, the four `WinData` packages: 153 programs, 465 permutations, the same set
`vulkan-shader-check` counts) through the backend's converter, its 1.1-path downgrade to SPIR-V 1.3, the
Vulkan 1.0 path's rewrites and VkVita's translator.
- Without rewrites: **369 / 465** translate. All 250 pixel permutations pass. The 96 failures are vertex
  permutations of one class: SV_InstanceID, which dxbc-spirv writes as `InstanceIndex - BaseInstance`, and
  BaseInstance has no GXM equivalent ("built-in 4425 is not available on GXM").
- The rewrite: `LowerBaseInstance` (`src/render/vulkan/spirv_legalize.h`) reads BaseInstance as the constant 0,
  which is exact for this backend: every `vkCmdDraw` / `vkCmdDrawIndexed` in `draw.cpp` passes
  firstInstance 0. Unit-tested (`tests/unit/vulkan_spirv_downgrade_test.cpp`); all 96 rewritten modules pass
  `spirv-val --target-env vulkan1.1`.
- With it: **465 / 465** translate to Cg, with no translator warning. Largest per program: 5 interpolants,
  6 texture units (pixel), about 492 uniform bytes (vertex; an estimate from the highest offset read).
- **GATE G1, translation half: passed** (every permutation translates once the one failing class is
  rewritten).
- Still open, and not proven by the census: (1) whether Sony's compiler (`libshacccg.suprx`) accepts each Cg
  program [H: untested; it runs only on the console, and a VPK may not carry Cg or GXP derived from retail
  shaders, so this is checked on device from the user's own data, with V4-3's cache]; (2) V1-2b, the pixel
  comparison of SPIR-V against the Cg; (3) the ext.* DXBC rewrites (`shader_rewrites.h`), which are optional
  extensions and not census rows; (4) V1-4.
- The on-device compile test for (1) is built: `tools/vita/shader_audit/shader_compile_vita.cpp`, its own VPK
  (OPBA00002, `vita/CMakeLists.txt`). It runs the same chain on the console from `ux0:data/OpenBA/WinData` and
  compiles every Cg program with `libshacccg.suprx` through vitaShaRK.
- **First device run (2026-12-16) [M]: 456 / 465 compile.** The 9 failures are the 9 vertex permutations of
  V1-2b's packed-varying class ("varying ... cannot be bound as the resource has already been claimed": two
  outputs on one `TEXCOORD`). The 9 pixel permutations of that class compile, but read the wrong components
  (V1-2b). That class is now fixed (V1-2b, below) and the rerun compiles 465 / 465: **G1 passed**. Every translation column of the
  Vita's CSV matches the PC census row for row (SPIR-V words, Cg bytes, uniforms): dxbc-spirv and the
  translator behave the same on 32-bit ARM.
- Compile time on the console: **501 s for the set**, median 0.66 s, p95 4.2 s, worst 10.2 s per program; GXP
  562 KB in all. A shader cache (V4-3) is therefore required, not an optimisation: first boot compiles for
  minutes, later boots must load GXP from `ux0:`.
- **Default uniform buffer: 96 vertex permutations need 131,232 bytes** (the rest 1 KB or less). These are
  the instanced programs: the translator declares each instance-data constant buffer as `float4[4096]`
  (64 KB, two per program), because the shader indexes it by instance. Copying 128 KB of default uniforms per
  draw is not workable on GXM [H]; V4 must bind those buffers as GXM uniform buffers
  (`sceGxmSetVertexUniformBuffer`) or bound the array by the real instance count. Open design question for V4.

**V1-2b, pixel comparison (2026-12-16) [M].** `tools/vita/shader_audit/diff/` (`README.md` there) renders
every permutation on lavapipe twice, from the desktop SPIR-V and from the Cg parsed back as HLSL (VkVita's
`difftest.py` method; vertex programs are compared through transform feedback). Result: **447 / 465 match**
(410 bit-exact, 37 within 1e-6). The **18 failures are one class**: varyings packed into one location with the
SPIR-V `Component` decoration (BillboardMaterial `_Depth` / `Depth` and TerrainMaterial `_TiledDecalTunnel`,
both stages, 9 vertex + 9 pixel). The translator ignores `Component`: two parameters get the same semantic
(`TEXCOORD1`) and both read from component 0, so the second value is wrong [M]. Whether Sony's compiler
rejects the duplicate semantic or compiles it wrong was the device run's answer (it refuses the 9 vertex
ones, above). The fix (below) is a SPIR-V rewrite at load; the same change in the translator itself would be
worth offering upstream to VkVita. Two known limits of the comparison: shadow compares are compared with nearest
filtering (VkVita's `vkv_compare` tests one texel, so hardware PCF is not compared), and the inputs are fixed
patterns, not the game's constants.
- **Fixed (2026-12-16) [M]:** `MergePackedVaryings` (`src/render/vulkan/spirv_legalize.h`, unit-tested in
  `tests/unit/vulkan_spirv_downgrade_test.cpp`) runs after `LowerBaseInstance` and merges each packed Location
  into one 4-component variable at component 0, in both stages alike, so the translator writes one `float4` per
  `TEXCOORD`. It changes exactly the 18 permutations (2 variables each); all 109 modules either rewrite changed
  pass `spirv-val --target-env vulkan1.1`. With it the pixel comparison is **465 / 465**. The device compile of
  the fixed set on the Vita (2026-12-16, `OpenBA-shadertest-packedfix` VPK): **465 / 465 compile with
  libshacccg**, the 18 merged permutations included, and every translation column is identical to the PC's.
  Compile 523 s total, 1.12 s mean. **GATE G1 passed.** Chosen over a translator change so
  the vendored files stay unmodified.

## V2. ILP32 and the toolchain — Phase 2

| ID | Task | Files | Size | Done when |
|---|---|---|---|---|
| V2-1 | Fix `VSlot.h` so it decodes ARM member pointers for `__arm__` as well as `__aarch64__` (defect 4) | `src/engine/object/VSlot.h` | S | The ARMv7 slot-order tests stop crashing under qemu |
| V2-2 | Guard `<x86intrin.h>` in `stress_harness.h`; add an ARMv7 arm for its cycle counter | `src/diag/stress_harness.h/.cpp` | S | ARMv7 compile probe: 0 errors outside pins |
| V2-3 | Make the Vulkan `ShareGpuData::Handle` overloads 32-bit safe (non-dispatchable handles are `uint64_t`) | `src/render/vulkan/` | S | Compiles for arm-linux-gnueabihf |
| V2-4 | Pass `-mms-bitfields` for x86 GCC only | `CMakeLists.txt` | S | ARM GCC accepts the flags |
| V2-5 | **Design first, with the maintainers:** `src/engine/abi_pin.h` (`RT_PIN_LAYOUT`, `RT_PIN_ALLOC`, §5.3), plus `abi.h` split into LP64 and ILP32 sets. Open a discussion or draft PR before any codemod | `src/engine/abi.h`, `abi_pin.h` | S | Agreed design |
| V2-6 | Diagnose the `ext_package_cache` `std::bad_alloc` on ARMv7 | `src/ext/package_cache/` | S | Root cause known; fixed if it is an ILP32 size bug |
| V2-7 | Pin codemod, sliced per directory. The script is reviewed and the diff is reviewed. LP64 meaning is unchanged | `src/**` | M | All four CI checks are green on every slice |
| V2-8 | Element-width cores: the `elem_stride` sites (158) used with pointer-sized elements get a width parameter or a 4-byte twin, with an LP64 `static_assert` that keeps retail's path. This covers `ArrayFind8`/`ArrayRemove8` and the AVL widths | `src/engine/collection/`, `src/engine/io/modification_avl8.cpp` | M | `statusbar_*`, `set_ported_*` pass on ARMv7 |
| V2-9 | Read the `ptr_int` (139), `alloc_header` (65), `string_header` (24) and `user_data` (21) casts, the 17 literal `memcpy`/`memset` sites and the 2 literal-stride loops for ILP32 (§5.3, §5.4.2) | many | M | Each site fixed or marked safe in its comment |
| V2-10 | Make the runtime layout tests LP64-only, with a skip reason | `tests/unit/*abi*`, `*slot*` and the `b39_*` stores | S | ARMv7 qemu: 0 failures |
| V2-11 | ARMv7 `unit` under qemu as a non-blocking CI job | `.github/workflows/ci.yml` | S | The job runs on every PR |
| V2-12 | FPSCR propagation to `parallel_for` workers on ARMv7 | `src/engine/system/parallel_for.cpp` | S | Unit test: a worker sees the main thread's rounding and flush mode |
| V2-13 | Replace `std::filesystem` in `ext/custom_maps` with `Platform::` directory calls, only if VitaSDK's libstdc++ lacks it | `src/ext/custom_maps/` | S | Builds with VitaSDK |
| V2-14 | `cmake/vita.toolchain.cmake` and a `vita` preset over a pinned VitaSDK; SDL3 configured with the Vita backends and without the GXM 2D renderer | `cmake/`, `CMakeLists.txt` | M | `OpenBA` and `unit` link for `arm-vita-eabi` |
| V2-15 | Minimal `src/platform/vita/`: app (444 MHz clock, memory query), file, thread (affinity, stack size), sync, time, cpu (probe the SYSTEM mask), allocator seam with a `Platform::Memory::AllocatorRangeMB()` hook (512 everywhere else) (Appendix B) | `src/platform/vita/`, `src/platform/common/` | M | Builds |
| V2-15b | Vita thread placement: an explicit mask, priority and stack for every OpenBA thread; a census logged at boot; the fourth-core probe (adapted from vita-port-skill `probe_fourth_core`, MIT, attributed) logging its raw return code and read-back | `src/platform/vita/thread_vita.cpp`, `cpu_vita.cpp` | S | The boot log shows every thread's core and the probe result |
| V2-15c | Minimal `sce*` host mock, so `src/platform/vita/` compiles and its pure logic runs in Linux `unit` (pattern: vkQuake2 `vita/host/mock_port.c`, VkVita `tests/host/mock_sce.c`; written independently) | `tests/vita_mock/` | S | The Linux CI job builds the Vita twins |
| V2-16 | `src/render/null/` backend | `src/render/null/` | S | `BANISHED_RENDER_BACKEND=null` builds and runs `unit` on Linux |
| V2-18 | A real yield on the Vita: pthread-embedded's `sched_yield` (behind `std::this_thread::yield` and `Platform::YieldThread`) is `sceKernelDelayThread(1000)`, a 1 ms sleep, so every spin-wait hand-off costs a millisecond (the parallel erosion's tests: under 1 s on a PC, unfinished after 56 min on the device). Measure `sceKernelDelayThread(0)` / a blocking wait against it; check the game's erosion and path worker waits | `src/platform/vita/thread_vita.cpp`, `src/game/Game/worldgen_f390_erosion.cpp` | S | The five `erosion_par_*` sweeps run on the device in minutes, and their Vita skip is removed |
| V2-17 | A VPK that runs `unit` on the device and logs free main memory and CDRAM at boot for each memory mode (U4) | `tools/vita/` | S | **GATE G2:** `unit` behaviour tests pass on a real Vita; U4 and U14 recorded |

**V2 status (2026-12-16) [M]:** the game itself already builds with VitaSDK and runs on the device, so
V2-1/2/4/14/15/16 are done in practice. `unit` now builds and links for `arm-vita-eabi` too: the build
had only 12 errors, all fixed outside engine and game code (the unit target now takes the `_vita` twins,
`platform_posix_test.cpp` is left out on the Vita, two tests have a Vita arm: no `mmap` guard page, no
`fork`). `std::filesystem`, `std::thread` and TLS compile and link with VitaSDK's libstdc++ (U14's
build half; V2-13 is not needed unless the device run says otherwise). V2-17's VPK is
`OpenBAUnit.vpk` (`src/platform/vita/README.md`); its first device run is pending and decides G2.

## V3. Experiment 2: headless simulation on the device — Phases 4 and 6

| ID | Task | Size | Done when |
|---|---|---|---|
| V3-1 | Engine startup on the Vita with the null backend: settings, data check of `ux0:data/OpenBA/WinData`, logs to `ux0:data/OpenBA/logs` | M | Boots to the "game ready" state 20 out of 20 times |
| V3-2 | Reference saves made on desktop: founding (~20), small (~60), medium (~200), large (~450) and stress (800). The saves are the player's own, made with their data, and are never committed | S | Saves and their desktop hashes recorded locally |
| V3-3 | Headless run: load each save, run 3,600 steps at 1x and at 10x, print ms per step (min, median, p95), peak heap and the world hash every 600 steps | M | Log produced |
| V3-4 | Compare the hashes with desktop. Any mismatch is a bug: bisect with the stress hash's phase breakdown | S–M | Hashes equal (U2, U3) |
| V3-5 | Write the results into the design doc §1, §9.2, §16. Set the citizen targets from the data | S | **GATE G3 (go/no-go):** 150-citizen step under 8 ms → 30 FPS track; 8–12 ms → re-plan; over 12 ms → "playable at 20–30 FPS" scope |

**G3, first answer (provisional) [M]:** **under 8 ms: the 30 FPS track.** The 150-citizen stress town
(`packaging/vita/stress150.txt`: medium map, seed 31337, speed 10, 3,600 frames) ran to the end on a Vita with
three cores: 5.10–5.76 ms per sim iteration over all twelve 300-frame rows, mean 5.49, with the once-a-frame
UI / camera / audio phase counted in; about 4.0 ms without it. Provisional because it is the stress town early in
its life (84 of 151 citizens employed, the founding houses only, a few game months), not V3-2's reference
saves, and its hashes were not compared with desktop (V3-4). The frame is not the simulation's: draw
preparation alone costs 81–97 ms of main-thread CPU per frame on the null backend (design doc §9.2).

## V4. Rendering bring-up through VkVita — Phase 3

Status, 2026-12-16 [M: build only, not yet on the device]: VkVita is the pinned submodule
`third_party/vkvita` and links into `OpenBA` in a VitaSDK build with `-DBANISHED_RENDER_BACKEND=vulkan`
(build dir `build/vita-vulkan`; the default on VITA stays `null` until a frame is seen). Written, untested on hardware:
V2-3 (`share_create.cpp`: one `Handle` template), V4-1 (`Caps::vulkan10`: the 1.1 path at 1.0, swap chain as the
only device extension, the four "...2" memory calls optional, VMA at 1.0; the debug messenger was already skipped
when null), V4-2 (`vk_window_vita.cpp`: VkVita's `vkGetInstanceProcAddr` and `vkvCreateDisplaySurface`; the SDL
window loses `SDL_WINDOW_VULKAN` on the Vita) and the GXP cache half of V4-3 (VkVita's own `shader_cache` in
`ux0:data/OpenBA/gxp`; its log is `ux0:data/OpenBA/vkvita.log`).

| ID | Task | Size |
|---|---|---|
| V4-1 | Vulkan backend "1.0 path": accept a 1.0 loader when 1.1-path needs are met; VMA at 1.0; skip debug utils when null (§7 rows 1, 11, 12) | S |
| V4-2 | Present path: VkVita's SDL3 patch or `vkvCreateDisplaySurface` | S |
| V4-3 | GXP cache under `ux0:data/OpenBA/cache`; clear first-boot message when `ur0:data/libshacccg.suprx` is missing | S |
| V4-4 | Main menu, then a loaded town; record draw statistics (U7, U8) | M |
| V4-5 | **Decision R-7:** GXM backend or stay on VkVita, from V4-4's numbers (§6.4) | S |

## V5. Native GXM backend — Phase 7

Structure as in §8.1. Port in the order that gives an image soonest:

1. Device, display queue and memory heaps.
2. Buffers.
3. Textures (UBC, swizzled).
4. Shader chain and pipeline cache.
5. Draws.
6. Render targets and shadows.
7. Instancing.
8. Precomputed draws.

Each step is a PR. Reference frames come from V4, compared with `tools/trace_oracle/`, not by pixel diff.

## V6. Data, audio, memory — Phase 5

- Handle-based package reads with read-ahead (U11).
- Texture quality tiers for the Vita (Quarter added to `ext.texture_quality`).
- One-shot xWMA decoded on demand, with a small PCM cache, as a Vita platform audio policy.
- Fixed save/load buffers.
- Package reads with `sceIoPread`, which avoids a seek plus a read and newlib buffer invalidation.
- Package directory kept in RAM.
- Recorded read-ahead: the first boot's read order replayed from the second boot on (the VitaKotor2 pattern,
  research §5). Measure it before keeping it.
- A `[Memory]` heartbeat.

## V7. Controls and UI — Phases 7 and 8 (mostly testable on desktop with any SDL gamepad)

- `ext.gamepad`: virtual cursor, camera verbs, radial build menu from retail's toolbar descriptions, inspect
  mode, the speed cycle. Mapping as in §12.2.
- Vita UI scale and per-dialog scales through the existing `_extDialogScale` seam (§13).
- Every desktop action must be reachable by controller. Track this with a checklist of every toolbar entry,
  dialog and hotkey.

## V8. Saves across platforms — Phase 8

Run the four checks of §15.2: desktop → Vita, Vita → desktop and retail, round-trip bytes, post-load
determinism. Also cover atomic save writes on the memory card (U15) and suspend/resume.

## V9. Performance — Phase 9

- The `ext.vita_profile` row (Appendix B.6).
- Measure on device with OpenBA's own lines first, then ViBeS and PSVshellPlus as outside checks (design §16.0).
- An ARMv7 NEON arm for the frustum cull.
- Prefetch retuning for the A9.
- Core placement, Plan A then Plan B.
- Parallel draw preparation, behind a measured gate.

Run the §16.2 matrix on 3 and 4 cores, in Conservative and Balanced profiles.

## V10. Release — Phase 10

- VPK with OpenBA's own LiveArea art.
- Install guide.
- Licences:
  - GPL-3.0 for OpenBA.
  - GPL-3.0-or-later for the VkVita translator.
  - LGPL relink offer for wmadec and vitaShaRK.
  - MIT notices for dxbc-spirv and the fourth-core probe.
- `param.sfo` with `ATTRIBUTE2=12` set explicitly.
- A 3-hour soak.
- A release checklist.
