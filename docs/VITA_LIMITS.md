# PS Vita limits: what VkVita and GXM cannot do, against what OpenBA does

NOT RETAIL. The audit after the first VkVita device run (2026-12-16). Every limit here is read from
source, not recalled: VkVita `a20c565` (`third_party/vkvita`, `docs/COVERAGE.md`, `docs/SHADERS.md`,
`src/`), the VitaSDK headers in `vitasdk/vitasdk:latest` (`psp2/gxm.h`), and vitaGL `bc2d814`
(`source/framebuffers.c`, `source/gxm.c`), read-only. It corrects and extends
`docs/PORTING_VITA_DESIGN.md` §7 (the VkVita matrix) and §10 (the memory budget); it does not repeat them.

Tags: [F] fact read from a source named in the row, [M] measured on the device, [H] hypothesis.

## 1. The first VkVita run, and what it proved [M]

- Device, swap chain (960x544, 3 images), 127 shader modules: all fine. The menu loaded at ~30 s.
- Then **the GPU hung** at main-loop frame 593. The watchdog dump puts the main thread in
  `vkQueueSubmit → vkv_replay → vkv_device_wait_gpu → sceGxmFinish`, which never returned.
- Black screen throughout: the UI pipeline was one of those VkVita refused (BGRA vertex colour, §2 row 2),
  so nothing that would have shown was drawn.
- CDRAM free: 112 MB at boot → 52 at 10 s → 28 at 20 s → **14 at 30 s**, then main-memory fallback.

## 2. The gap list: everything OpenBA uses that VkVita/GXM does not do

Fixed rows are in `d38e656d7` unless marked otherwise.

| # | OpenBA use | The limit [F] | Effect seen / expected | Status |
|---|---|---|---|---|
| 1 | `SV_InstanceID` as `InstanceIndex - BaseInstance` (96 of 215 vertex programs) | VkVita translator: no BaseInstance built-in on GXM | Those programs fail: every instanced draw skipped | **Fixed**: `LowerBaseInstance` at module creation |
| 2 | Vertex colour `B8G8R8A8_UNORM` (engine format 6) | GXM attribute formats are component types only (`gxm.h` `SceGxmAttributeFormat`): no swizzle | UI and every coloured mesh pipeline failed (`vkCreateGraphicsPipelines: -11`) | **Fixed**: declared RGBA, red/blue swapped in the vertex shader (`SwizzleBgraInputs`) |
| 3 | Packed varyings (two variables in one Location) | Translator ignores `Component` | 18 permutations would not compile | **Fixed**: `MergePackedVaryings` at module creation |
| 4 | Sampling a depth image (sun shadow map; main depth for reads) | VkVita samples **no** depth format: every depth row in `vkv_formats.c` has no GXM texture format; a failed descriptor leaves the GXM texture unit stale | Lead suspect for the GPU hang. Design §7 row 20 said "supported with limitations": **wrong** | **Worked around**: white placeholder (shadows all lit). Real fix: §5 |
| 5 | Instanced draws (`draw_batch`, the instance bank) | **One GXM draw per instance** (COVERAGE.md "vkCmdDraw") | S1 new town: 559 GXM draws for 183 recorded; S7 zoomed out: ~21,000 (V1-4, design §10.1) | Open: native GXM (`sceGxmDrawInstanced`) or caps on zoom / LOD |
| 6 | Uniform buffers read by SPIR-V shaders | VkVita **copies every UBO member the shader reads into the GXM default uniform buffer on the CPU, per GXM draw** (`vkv_draw.c` `vkv_feed_uniforms`); with #5 that is per instance | The 96 instanced programs read `float4[4096]` x2 (131 KB): up to 131 KB of memcpy and vertex-ring space per instance [H: the dominant CPU cost once #1 lets them draw] | Open: GXM uniform buffers (`sceGxmSetVertexUniformBuffer`) in the translator, or native GXM |
| 7 | Per-frame image copies / blits (`draw.cpp` `CopyColor`: frame-copy images) | Copies and blits run on the **CPU at submit, after a GPU wait** (linear colour copies use the transfer unit) | A GPU sync per frame-copy use | Open: avoid on the Vita (render the copy as a pass) |
| 8 | Staging uploads (`vkCmdCopyBuffer(ToImage)`) | CPU at submit, GPU wait when the target is in use | Fine at load; costly per frame | Keep per-frame data in mapped memory (the rings already are) |
| 9 | VMA defaults | A heap under 1 GB gets blocks of heap/8: **14 MB** for the 112 MB CDRAM heap | CDRAM taken in 14 MB steps: 98 MB gone at the menu with ~41 MB in use | **Fixed** (next VPK): 4 MB blocks on the Vita (§3) |
| 10 | Shadow compare sampler, linear filter | Compare is done in the shader, nearest only | Blocky shadows once #4 is fixed | Accept, or 4-tap PCF in the shader |
| 11 | Anisotropic filtering, border colour, `minLod`, blend constants, depth clamp | Logged once, ignored (`vkCreateSampler`, pipelines) | Border reads as clamp; no visible risk found | Accept |
| 12 | Non-power-of-two mipmapped textures | Mipmaps on power-of-two sizes only; others keep level 0; REPEAT may not wrap on NPOT | Retail game textures are power of two [H: the 1600x900 / 256x128 ones seen are not mipmapped] | Watch |
| 13 | Linear (non-swizzled) colour textures | Only cube and compressed textures are swizzled | Uncompressed textures sample slower | Prefer BC (retail mostly is) |
| 14 | More than one colour attachment, compute, storage images, array textures | No MRT, compute stubbed, arrays use layer 0 | ext.ambient_occlusion, the GPU-heavy exts | Off on the Vita (they already are) |
| 15 | Timestamp queries (GPU frame time) | CPU time at submit | `[Vulkan] GPU frame time` is not GPU time on the Vita | Read VkVita's `profile` line instead |
| 16 | Sampler bindings 16..39 in the set layout | Warned at layout creation only; the translator assigns units ≤ 16 per stage | Harmless log lines | None |
| 17 | GXM rings: vertex ring 2 MB, fragment ring 512 KB, VDM 128 KB, parameter buffer 16 MB (`gxm.h:1223-1227`; VkVita allocates the defaults, in main RAM) | Default-uniform reservations (#6) come from the 2 MB vertex ring | [H] large uniform blocks per draw stall on ring wrap | Measure with `profile` |

| 18 | Compressed textures whose size is not a power of two (the 1600x900 BC1 loading-screen picture) | `sceGxmTextureInit` 0x805B0005; the descriptor stays unbound and the unit shows the previous texture [M: the icon sprite sheet on the loading screen] | Wrong picture, 500 errors a run | **Fixed** (compilewait+1): decoded to RGBA8 at load on the 1.0 path |
| 19 | Readable main depth and depth copies (map-edge fade, water / ice scene depth) | No depth sampling (#4); copies on the CPU (#7) | The first town frame switched the main depth to readable | **Fixed**: no reader is granted one on the 1.0 path; those effects are off |
| 20 | Runtime shader compiles (VkVita SPIR-V → Cg → `libshacccg`) | ~1 s a typical shader on the device; one in the first town frame took more than 20 s [M] | Long first frames; the hang watchdog faulted two runs | Watchdog: 180 s while a pipeline builds, slow builds logged; GXPs cached in `ux0:data/OpenBA/gxp/` |

Everything else in design §7 stands as written.

## 3. Memory budget

### CDRAM (112 MB to the application) [F, M]

| Taker | Size | Source |
|---|---|---|
| VkVita swap chain, 3 x 960x544x4, rounded to 256 KB | ~6.75 MB | `vkv_swapchain.c:63`, `VKV_CDRAM_ALIGN` |
| GXM rings, patcher buffer, index helpers | 0 (main RAM) | `vkv_device.c:111-185` |
| Everything of ours, through VMA | the rest | VMA blocks |
| Ours **in use** at frame 300 | ~41 MB: textures 22.6, vertex 2.8, index 0.5, host rings 13.3, targets 2.0 | `[Vulkan] frame=300 … memory:` line |
| Ours **taken** at 30 s | ~91 MB (98 minus the swap chain) | `[Memory]` line |

So the menu's CDRAM was not eaten by data: it was VMA's 14 MB block size (gap #9). The next VPK uses 4 MB
blocks; its VkVita `profile` line reports `cdram=` and `ram=` in use, which settles the real figure.

Targets, against design §10.3's Balanced column (~92 MB): textures at `ext.texture_quality` drop 1
(already the Vita default), static buffers ~30 MB, rings ≤ 10 MB, targets ≤ 8 MB. Next cuts if a town does
not fit, in order: shadow map 1024² → 512² (or off while #4 stands), reflection target 480x272 → 240x136
or off, `ext.texture_quality_drop` 2 (Quarter), host rings into main RAM (VkVita type 1, uncached: GPU-readable).

### The first town ran out of both [M]

The ingame run (2026-12-16) went to −2 MB of free user memory and 0 MB of CDRAM in the 30 s around the
first town frame; the render thread then blocked on a mutex and the watchdog faulted it. VkVita's own
profile at frame 1500: CDRAM 92 MB + main RAM 78 MB, against ~103 MB of live objects by our count
(textures 45 MB at drop 1, vertex/index 22 MB, rings 28 MB, targets 9 MB). Power-of-two BC textures were
NOT decoded (the "decoded to RGBA8" line is printed once, by the first non-power-of-two one).

Changed for the next run: drop 2 (Quarter) on the Vita, staging in main RAM and capped at 8 MB a batch /
16 MB in flight on the 1.0 path (was 64 / 256 MB, all of it able to land in CDRAM), and VMA's block
bytes against used bytes on the `frame=… memory:` line, to measure the remaining ~67 MB gap.

The memfix run (2026-12-17) held: 107 MB of user memory and 14 MB of CDRAM free for 14 minutes in
the town, at 2.2 fps (VkVita ~600 draws a frame, uniforms 290 µs a draw; one Cg compile took 47 s).
VMA went from 23 to 408 blocks once CDRAM ran short (it shrinks new blocks on failure): 89.7 MB in
blocks, 88.7 MB used, so block slack is ~1 MB, not the 67 MB suspected.

### Lost wakeups in pthread-embedded [M]

The same run hung in QUITTING: Map::~Map waited on the pathfinder's finished event while the
pathfinder, its pool workers and the render thread were all parked idle (core dump, all stacks). The
event code is correct; the wakeup was lost in the condition variable. `sync_vita.cpp` makes every
event wait re-read its events each 100 ms and logs the first 8 rescues (`[Vita] event wait:`).
Other `std::condition_variable` waits (path_workers Pool, render_pipe Handoff) are not covered yet.

Confirmed by the quitfix run (2026-12-17): 5 rescues in 13 minutes of town play (the first within
10 s of the first frame), then a clean shutdown (`STATE=EXITED … clean-shutdown`, teardown ~2 s,
the path pool joined after 99 requests). The lost wakeups are real, not a theory.

Every wait is covered now: `-Wl,--wrap=pthread_cond_wait` (`src/platform/vita/cond_wait_vita.cpp`)
makes each untimed condition wait a 100 ms timed one that returns as a spurious wakeup, so
`std::condition_variable` (libstdc++ calls the wrap) re-checks its predicate in the pool, the render
pipe's handoff, the derived cache and the rest.

### The town frame's cost (quitfix run) [M]

277 ms a frame: VkVita's submit 243 ms, the GPU wait 56 ms. Our ~85 draws are ~600 GXM draws
(VkVita has no instance index: one `sceGxmDraw` per instance), and each re-fed its default uniforms
(~300 µs, read on the CPU from the uniform ring in CDRAM, uncached) plus `sceGxmDraw` (~100 µs). Three
scenes: the main view, the water's reflection and the 1024² sun map (VideoShadowScalar was 1 and
Shadow Quality was not None: the seed's line lost to the file's own).

Changed for the speed run: VkVita feeds uniforms for an instanced draw's first instance only
(`tools/vita/vkvita_patches/0001`, with a capped `uniform shape` log per pipeline); the uniform ring in
VkVita's host-cached memory type (`resources.cpp`); seed revision 3 sets Shadow Quality None
(`VideoShaderDetail=0`) and the Low sun map. The toolchain already defaults to hard-float NEON Thumb-2
tuned for the Cortex-A9; VkVita builds at -O2, the game at the perf flavour's -O2 -g.

Not done: draws or triangles cut (450k triangles a frame: LOD and draw distance are retail's, an
ext row each), -O3 / LTO.

### The town frame's cost (speed2 run) [M]

13 fps in the town (2.2 before), clean exit; free in game: user 114 MB, CDRAM 12 MB. 83 ms a frame:
submit 49 ms, GPU wait 27 ms; ~85 recorded draws, ~575 GXM draws, 382k triangles. Still three scenes
(`passes=3 (other targets 1)`): the sun map is off, so the third is the water's reflection.

The `uniform shape` lines name the next cost: every instanced vertex program's default uniforms are
64-128 KB (`float4[4096]`, the transforms bank that dxbc-spirv declares at D3D's full size), so each
draw reserves that much of the vertex uniform ring and copies the bound 16 KB range.

They also showed a correctness bug: the instanced programs read GXM's `INSTANCE` input, which only
`sceGxmDrawInstanced` counts; under VkVita's one-`sceGxmDraw`-per-instance loop it is 0, so every
instance of a batch drew with transform 0. Changed for the next run (`vkvita_patches/0002`): one
`sceGxmDrawInstanced` per instanced draw, instance-rate streams fetched by the instance index.
Seen on the device (instanced run): GXM draws 74-88 a frame (one per recorded draw, was ~575),
every tree and house in its place; fps unchanged at 11.8-13.5, so the cost is per draw: each
instanced draw reserves 64-128 KB of GXM's 2 MB vertex uniform ring, which wraps 2-3 times a frame.

Changed for the uniring run: on the 1.0 path a dynamically indexed constant buffer keeps the size its
`dcl_constantbuffer` declares (`ConvertOptions::dynamicCbvFloor`, shader_convert.cpp; unit test
`vulkan_dynamic_cbv_floor`), the instance batch cap is retail's 52 (`LiveInstanceCap`), GXM's vertex
ring is 4 MB (`vkvita_patches/0003`), VkVita builds at -O3, and seed revision 4 puts the reflection at
low detail (`VideoReflectionDetail=0`) and on every 8th frame of a still view. The second `[Vulkan]`
line splits the triangles between the main view and the other targets. Not done: LTO (it can bypass
the `--wrap` link wraps the Vita build relies on); bundled `.gxp` (compiled from retail shaders: rule 1).

### The town frame's cost (uniring run) [M]

12.8 fps: 79 ms a frame, submit 48 ms of it, and 44 ms of the submit was `gpuwait`. Per-draw uniforms are
down to 19 µs. Main view ~207k triangles in ~85 draws; the reflection 160 triangles. 3 lost wakeups.

The 44 ms is VkVita draining the GPU in the middle of the submit, so the CPU and the GPU never overlap
(`kFramesInFlight` 2 bought nothing; RenderPipe's governor logged "overlap off"). Two `sceGxmFinish`
calls: one at every `VKV_CMD_BARRIER` (compat `fast_transfers` off), and one before each GPU image
copy whose source and destination both carry a sync object.

Changed for the nodrain run (`vkvita_patches/0004`): a barrier no longer drains (scenes run in order on
the one GXM context; GPU copies sync on the image's sync object and the next scene waits on the
transfer; CPU-run copies, clears and blits wait for the GPU themselves), and a GPU image copy waits
only when its destination may still have a scene writing it (`VkvImage::writeSerial`). `fast_transfers`
stays off: it would also skip the wait before the CPU-run copies. New log fields: the third `[Vulkan]`
line gives the main view's triangles by vertex program (`vs <hash> <tri>t/<draws>d/<instances>i`,
largest first: the un-instanced one is the terrain, the one with the most instances the trees) and the
fence wait per frame (the GPU's real lag behind the CPU, now that the submit no longer waits); the
`[Vita] event wait:` line names the thread and the caller (caller − WaitWithRecheck + its `nm` address).
Expected: ~20-22 fps, no visual change; the risk is flicker or corruption in the water or reflection.
Deferred until those numbers are in: a Vita LOD distance bias and fewer leaf cards (ext rows).

### The town frame's cost (nodrain run) [M]

Clean exit after 370 s; 10-13.6 fps in town, 6-9 while placing buildings and fences. `submit` 52-60 ms a
frame of which `gpuwait` 48-55 ms, while BeginFrame's fence wait was 0.01 ms: the GPU wait had moved,
not gone. The recording itself is ~4 ms. The prime suspect is the frame copy (1-2 GPU image copies a
frame): its destination was sampled by the previous frame's water, and VkVita's transfer unit is not
ordered after the 3D unit's texture reads, so `vkv_gpu_copy_image` waits for that reader (`readSerial`),
which is the whole previous GPU frame. Main view ~222k triangles: vs `859fd693` 74.5k in 313 instances
(trees), `0b94ee91` 43k in 5 un-instanced draws (terrain), `3f894b89` 23k in 131 instances, `b854ebd5`
~16k. Building frames ran 120-260 ms with almost no GPU wait (CPU side; 14-17 MB of uploads per 300
frames, an 8 MB staging chunk made and freed each time). The 5 lost wakeups, resolved in the ELF: four
in `System::Thread::ThreadFunc` (thread.cpp:189 and :218, a worker's start / stop wait), one in
`Audio::Stream::Run` (audio_stream_run.cpp:402, the buffer wait).

Changed for the next run: on the 1.0 path a Resolve destination alternates between two images, one a
frame (`ImageBufferData::FlipCopyTarget`), so the copy writes the image the frame before last sampled;
VkVita patch 0005 prints `profile gpu waits by site` (file:line, count, ms) every interval to name any
wait left; seed revision 5 turns on `ext.lod_distance` at 50 (a new class A row: every mesh's
detail-level switch distances scaled, `MeshInstance::_extLodDistanceSq`); the Vita's events are kernel
semaphores (`sync_vita.cpp`), and a re-read only counts a wakeup lost when the event was set over 20 ms
before; one 8 MB staging chunk is kept between upload batches. Not done: a coarser terrain level of
detail (the terrain is not drawn through MeshInstance), spreading big uploads over frames, fp16 and LTO
(declined: the CPU is ~4 ms of the frame).

### The town frame's cost (flipcopy run) [M]

Clean exit after 198 s, no lost wakeups logged; 12.6-14.8 fps in town, buildings placed. The player saw no
water (the camera did not move) and found the far models fine at `ext.lod_distance` 50.

| Per 300 frames in town | f=2100 | f=2400 | f=2700 |
|---|---|---|---|
| fps | 13.1 | 13.2 | 12.8 |
| Waits at `vkv_transfer.c:93` | 95, 12.8 s | 87, 11.7 s | 81, 10.9 s |
| Waits at `vkv_queue.c:286` | 10, 0.62 s | 4, 0.22 s | 10, 0.86 s |
| Wall time a frame outside those waits | 32 ms | 36 ms | 39 ms |

The profile line's own `gpuwait=0.00ms` is one sampled frame, not an average; read the site line.

**The frame fence never waited [F].** `SubmitCommands11` signals the frame's fence with an empty
`vkQueueSubmit` after the real one. Vulkan signals such a fence once everything before it completed;
VkVita's `vkv_queue_execute` marks a fence with no scenes signalled at once. So `kFramesInFlight` never
held the CPU back on the Vita, `fence wait 0.01 ms` never meant the GPU was idle, and `FlipCopyTarget`'s
premise (the other image's fence was waited for) was false. About one frame in 3.4 the CPU caught up with
the image the frame before last still sampled, and line 93 ran `sceGxmFinish`: 134 ms, a drain of
everything queued, not of the one frame it needed. (The serial fences behind `CompletedSerial` are right.)

**The GPU is the limit [H, from the timings].** A drain covers less than three frames of GPU work and the
whole cycle bounds it above: the GPU frame is between 45 and 76 ms, and the wait's period fits 65-70 ms.
Removing the drains alone is then worth ~1-2 fps (about 15), not the 20-22 expected before. Not
known: how much of it is vertex work and how much is fragment work.

**The frame copy runs with no water in view [F].** `WorldGeometry::AddDrawItems` adds every contour (water)
range with no frustum test; the decals just below get one. The water material samples the frame copy, so
the copy, the second scene, its colour load, and the depth store and load happen every frame. The copy is
the water's refraction, not its reflection: `VideoReflectionDetail` has no bearing on it.

`vkv_queue.c:286` is `vkCmdCopyImageToBuffer`, a read-back (`ImageBufferData::Read`), not an upload:
1-3 ms a frame. The only in-play caller in the source is the minimap repaint (`minimap_paint.cpp:227`).

**Main-memory use is mostly by design.** `ram=24404KB` adds up exactly: 8,192 KB staging, 4,736 KB GXM
rings, 464 KB patcher, 2,560 KB cached uniform memory, and two failed CDRAM allocations, 4,356 + 4,096 KB.
Only those 8.3 MB spilled, during the load; 10-14 MB of CDRAM is free in town. What does sit in CDRAM
without need is `host-vb/ib`, 25.6 MB of CPU-written vertex and index memory: VMA's AUTO usage picks
VkVita's type 0, which is device local and host visible. `HOST_CACHED` (type 2) is newlib-heap memory the
GPU cannot see: right for the uniform ring (which has it), impossible for vertex data. Type 1 is the one.

**BC textures are native.** `bc=1`. The "no textureCompressionBC" line is printed once, by the 1600x900
loading picture (gap #18), and its wording is wrong for that case. VkVita stores every compressed texture
swizzled. There is no saving to collect here.

**The depth discard** is turned off by the menu: 120 loading frames of one pass arm the prediction, the menu
scene then adds a pass after the same prefix, and one miss disables it for the session. VkVita already maps
DONT_CARE to `FORCE_STORE_DISABLED` and CLEAR / DONT_CARE loads to `FORCE_LOAD_DISABLED`
(`vkv_begin_scene`), so `VK_EXT_load_store_op_none` would add nothing. Worth one 2 MB store a frame,
under 1 ms [H].

**Triangles** hardly moved: ~207k against ~222k, trees 74.5k → 59.7k. The rest: terrain `0b94ee91` 43k in 5
draws, `3f894b89` 24k, `b854ebd5` 15k, 42k in programs past the eight listed. `ext.leaf_lod` keeps at least
~60 % of a tree's cards, so the distance setting cannot take the trees much lower.

Not tried: the 16 MB GXM parameter buffer against ~205k vertices a frame [H: an overflow makes partial
renders]. `parameter_buffer_kb` in `ux0:data/OpenBA/vkvita.txt` changes it without a build.

### Round 1 (round1 VPK): what it changed

- **Frame fence** (VkVita patch 0006): the fence of an empty submit signals when the last scene before it has
  completed, so `kFramesInFlight` = 2 holds the CPU back and `FlipCopyTarget`'s premise is true. Expected: the
  `vkv_transfer.c:93` waits gone, their time in our fence wait instead, at one frame's worth each. Uploads
  signal as before (they are submits with a command buffer).
- **GPU time split** (patch 0007): `profile gpu time a frame: vertex=.. fragment=.. busy=.. of ..`, three times
  an interval. Vertex and fragment work overlap, so they add up to more than busy. Fragment time includes the
  scene's wait for a transfer or a flip. The sampler wakes every 250 us for 8 frames and is on in every town
  interval alike.
- **Water out of view** (`ext.water_cull`, seed revision 6): a river or lake is queued only when one of its
  boxes (64 triangles each, along the river) meets the draw group's frustum. With no water item there is no
  frame copy, no second scene, and no depth store and load. Look for `scenes=1` in the profile line.
- **`host-vb/ib` in main memory**: `MakeBuffer` asks VMA for host memory for vertex and index buffers the CPU
  writes, on the 1.0 path. Expected: CDRAM ~25 MB freer, user memory ~25 MB less (107 MB was free).
- **Depth discard**: a miss bans the signature that missed, not the session (`depth_discard.h`).
- **`ext.touch_pan`**: one finger drags the map; a tap selects on the lift. No draws added. The Vita's rear pad
  is dropped at the pump (`touch_sdl.cpp`), so it cannot act as a finger.
- The launch file plays to frame 3600 (was 1800). The log line `[TouchPan] the first pan starts` ends the part
  of the run that compares with flipcopy's.

### The town frame's cost (round1 run) [M]

Clean exit after 263 s and 3638 frames, no crash. The player panned, opened panels and placed buildings; no
water popped at the screen edges.

| Frame | View | fps near it | vertex / fragment ms (3 samples) | GPU busy of the frame |
|---|---|---|---|---|
| 1500 | the start, before the first pan (109.5 s) | 13.9 | 23-30 / 51-76 | 96-100 % |
| 1800 | panned, water in view | 13.7 | 17-19 / 40-46 | 100 % |
| 2100 | panned | 20.5-21.0 | 15-21 / 43-60 | 77-100 % |
| 2400 | trees and water, the worst view | 5.3-11.6 | 22-24 / 99-185 | 100 % |
| 2700-3000 | panels and the map window open | 10.8-12.7 | 17-22 / 51-56 | 66-100 % |
| 3300-3600 | panels | 11.0-15.7 | 15-20 / 47-50 | 80-100 % |

(The samples are those printed under each frame's profile line.)

- **The start view did not get faster**: 13.9 fps against 12.6-14.8 in the flipcopy run. The 20-21 fps came in
  another view. Round 1 removed the waits, not GPU work.
- **The `vkv_transfer.c:93` waits are gone.** CDRAM free is 26 MB (was 10), user memory 87 MB (was 107).
- **Fragment work is the limit wherever the GPU is full** [M]. Vertex work overlaps it.
- **The worst view is not explained by trees alone** [H]. From frame 1800 to 2400 the trees (`859fd693`) go
  from 54.5k to 81.2k triangles, x1.5, and fragment time x2-4.
- **`ext.winter_ice` draws every water range a second time** with its own pixel program (13 uniforms, 44
  elements) while `freeze > 0`. It ran in this town: the twin and its pipeline (vs `ea8f0aeb`) were made just
  after the start at 34 F. `ea8f0aeb` is in the split at 1800 and 2400 with 4 draws, 19.7k triangles. Its share
  of the fragment time is not measured.
- **With panels open the GPU idles** 21-33 ms a frame at 2700-3000: the CPU is the limit there. Which CPU work is
  not known.
- **Two waits still stop the whole GPU.** `vkv_queue.c:288` (the image read-back; caller not
  known: the minimap's `PaintTerrain`, blamed in the flipcopy notes, runs only while it has no image): 1-7 per 300 frames, 25-108 ms each on average, up to 755 ms an interval. `vkv_transfer.c:5` (every
  buffer upload; it really is line 5, not a cut-off 93): up to 29 per interval, about 7 ms each, and 9 at 64 ms.
  Both fit the stutter the player saw while panning [H].
- **The frame copy** ran in every logged frame. `scenes=1` was never logged in town; whether water was always in view
  is not logged.
- **Depth discard** still misses once in the menu and once in town; 0/2 or 1/2 passes discard.

Touch, from the player: icons too small for a finger; a building is placed the moment the screen is touched
(`PlacementTool::OnKey` places on the press, and `ext.touch_pan` sends a press at once when a build tool is
chosen); a tool such as Increase priority stays chosen after its menu is closed (retail cancels it with the right
mouse button, which the Vita has no way to send).

### Round 2 (round2 VPK): what it changes

- **3D at 720x408** (`ext.scene_scale`, seed revision 7; 640x363 and full size in Options > Enhanced): the main
  targets, the depth and the water's frame copy are that size, and one linear stretch puts them under a 960x544
  interface. 56 % of the pixels. Expected [H]: fragment time down by up to that much where pixels are the cost,
  less where the tiles' geometry or the interface is.
- **`ext.winter_ice` off** (seed revision 7): the second draw of every river while it freezes is gone. People
  still walk on ice.
- **Uploads wait only for a busy buffer** (patch 0008): `vkv_transfer.c:5` stopped the whole GPU for every
  buffer upload. The first 40 image read-backs name their size and frame (`[Vulkan] image read-back`).
- **Time per scene** (patch 0009) in the profile lines, and `[FrameLog]` every 300 frames
  (`BANISHED_FRAME_LOG`, src/diag/frame_log.h): the main thread's update and draw time, the windows' part of
  both, the camera's distance and how many windows were open. This is for the frames with panels open, where the
  GPU idled and the CPU work was not known.
- **Touch**: a building follows the finger, stays where it is lifted and is built by a tap on it; closing a
  toolbar menu puts its tool down; the toolbar is 1.5x (`ext.touch_pan_toolbar_scale`).
- **Buttons** (`ext.gamepad`): sceCtrl's last 64 samples are read each poll, so a short press is not lost at
  10 fps. The D-pad moves the game's own pointer from control to control.
- The launch file no longer quits by itself; the player leaves through Start > Quit.

### The town frame's cost (round2 run) [M]

613 s, no crash. 18 to 24 fps in normal play (round1: 11 to 21; the start view 13.9 -> ~20), 3D at 720x408.

| Part | ms a frame |
|---|---|
| GPU busy | 35 to 43 (fragment 25 to 37, vertex 13 to 22, partly at the same time) |
| Main thread | 37 to 40: update 22 to 31 (of it `Scene::Clean` 10 to 13.5, windows 1 to 5), draw 7 |
| Render thread | 36 to 45 |

30 fps needs the GPU and both threads under 33 ms.

- **Cursor read-back**: `vkv_queue.c:290` stopped the GPU for ~50 ms on every change of the mouse cursor's shape (up
  to 17 in 300 frames). `DeviceData::SetImageBuffer` read the 32x32 picture back for a system cursor the Vita has not.
- **Multisampling**: with 4x, full-size shadows and 16x anisotropy, set by the player in Options, the town ran at
  5.7 fps (GPU 173 ms, 1 MB of CDRAM free). `ext.scene_scale` turns itself off under multisampling.
- **`Scene::Clean`** walks every object of the map each frame to find the ones that changed. The same small map on
  Linux: 20,775 walked, 33 changed. A list of changed objects would make it near free; the flag is set in about a
  dozen places (`Geometry::_dirtyFlags`), so that is work of its own.

### Round 3 (round3 VPK): what it changes

- No cursor read-back (`WindowShowsCursor`, vk_window.h).
- No multisample modes in Options > Video (`WindowOffersMultisample`), and seed revision 8 sets the video keys back
  to the fast ones once.
- `ext.gamepad`: a panel that opens takes the D-pad; Circle closes it and the D-pad is back on the map or toolbar.
- `ext.phone_menu` on, without its inset: finger-size buttons, the spinners' up and down side by side.
- Options > Enhanced shows 3D resolution, Toolbar size, Frame rate cap and Clear cache again: the table was 27 rows
  high with 32 rows in it.
- `Scene::Clean` asks for the right cache lines early (32 bytes on the Cortex-A9; it had been written for 64) [H].
- `[FrameLog]` counts the nodes walked and changed; `[SIMPROF]` splits the update by phase.

### round3 run (350 s, clean exit)

- **22-28 fps** (round2 18-24). `Scene::Clean` 5.3-6.3 ms (was 10-13.5), update 16-22 ms, draw 6-8 ms. 23-28
  thousand nodes walked a frame, 22-98 changed.
- GPU busy 29-35 ms (vertex 12.5-15.6, fragment 24-30). The cursor read-back stalls are gone. CDRAM: 22 MB free in
  town.
- The core dump is an exit fault: a thread idle in `WaitAnyVita` (sync_vita.cpp) wakes for its re-read and locks
  `g_eventLock` after the exiting process has freed the heap that holds the mutex. It is harmless to the game, but
  leaves a dump at every such quit.
- **Broken textures on buildings and trees: VkVita stores compressed blocks in the wrong order.** GXM's swizzled
  layout has y in the lowest bit (vitaGL `dxt_compress`, Vita3K `encode_morton`); `vkv_morton` (`vkv_image.c`) puts
  x there, so every BC texture (and cube map) has its blocks mirrored across the diagonal. Reproduced on lavapipe
  by applying that swap at upload: the player's screenshot, black barn front and all. VkVita's own BC sample uses
  solid blocks and cannot show it. Texture quality and the AO maps are not the cause.

### Round 4 (round4 VPK): what it changes

- VkVita patch 0010: y in the low bit. Checked against Vita3K's order for every block of every power-of-two size up
  to 256x256 blocks; not yet seen on a Vita.
- `--wrap=_exit` (`exit_vita.cpp`): the process ends without newlib freeing the heap under the running threads.
- `ext.gamepad`: the cursor is drawn only while the pad moves it on the map and for 2 s after; Cross with no cursor
  and no tool shows it and does not click. The framed control's tooltip stands beside it. It never came up after a
  finger had been used: the platform still said "touch", and `FingerUpHidesToolTip` closed it.

### round4 run (268 s, clean exit)

- No crash log, no core dump among the files sent. 19-30 fps in town, then 12.5 fps in the last 10 s measured.
  Main thread 24-31 ms (update 18-23, of it `Scene::Clean` 5.5-6.8; draw 6-8).
- GPU busy 29-47 ms in the usual views (vertex 12-24, fragment 25-43): the limit most of the time.
- **The slow end is vertex time**: 66 and 83 ms, with fragment at 32 and 41. Frame 5100 drew 355k triangles and
  428k vertices (1,549 objects, 166k triangles of them trees) against ~150k and ~165k in the frames before. Frame
  2400 had 255k and 285k, and vertex time was 23-24 ms there: 1.5x the vertices, about 3x the time.
- Suspect [H]: the 16 MB parameter buffer is full, so vertex work waits while tiles are drawn to free it. 428k
  vertices leave it 39 bytes each. `parameter_buffer_kb` in `ux0:data/OpenBA/vkvita.txt` tests it without a
  build; 94 MB of user memory were free.
- **The settings seed ran again from revision 0**: `settings_seed_rev.txt` was not on the Vita at boot. The player
  sends it with the logs, so moving the folder's files off takes the marker along and the next boot resets the
  video settings. The marker belongs elsewhere.
- `vkv_transfer.c:15`, up to 7 stops and 102 ms in 300 frames: the minimap's 256x256 picture (256 KB). It was once
  a render target, and VkVita waited for the whole GPU before every CPU copy into such an image.
- "passes=4" and "other targets 1 (480x272, 160 triangles)": at Reflection detail 0 the reflection still draws the
  sky dome, and any camera move ended its hold. "depth 1/2 discarded" is right: the main scene is two passes, split
  by the water's frame copy, and the first one's depth is needed. "mispredicted" counts since the start.
- The overlap's switch-off limit was a fixed 4 ms of idle time, a quarter of a 60 Hz frame. At the 30 fps cap the
  frame idles about 4.4 ms without the copies, so they went off and on.
- `ext.lod_distance_percent` below 50 gains nothing [M, Linux]: trees and buildings have one detail level, only
  rocks and ore have two.

### Round 5 (round5 VPK): what it changes

Every new behaviour has its own settings.cfg key; settings revision 9 turns them on once.

- Parameter buffer 24 MB (was 16). It lies in video memory by default (`SCE_GXM_INITIALIZE_FLAG_PB_LPDDR` was not
  set), so 32 MB there would leave about 6 MB in town. `ux0:data/OpenBA/vkvita.txt`: `parameter_buffer_kb=32768`
  with `parameter_buffer_lpddr=1` tries 32 MB in main memory.
- `ext.upload_swap`: a picture of up to 256x256 rewritten whole goes to a second image; VkVita patch 0011 drops the
  wait where nothing in flight uses the image.
- `ext.leaf_lod_start` / `_end` 12 / 45 and `ext.leaf_lod_pine_percent` 45 (LEAF_LOD.md). Linux, the seed town:
  273k triangles to 183k at camera distance 30.
- `ext.staggered_passes_sky`: the sky-only reflection is held while the camera moves (one frame in 8 renders it).
- `ext.clean_list`: `Scene::Clean` visits the marked nodes. Linux: 28,000 nodes to about 70 a frame, 0.6 ms to
  under 0.05; every node is still checked once in 64 frames, and none was found changed without a mark.
- `ext.render_pipe_steady`: the overlap's limit is a quarter of the capped frame (8.3 ms at 30 fps).
- `ext.scene_scale_percent` also takes 50 (480x272); the default stays 75.
- `ext.map_edge_fade` is off in the Vita's settings: it needs a depth copy this path does not have.
- The settings marker is in `ux0:data/OpenBA/Documents/Banished/`, away from the logs. `[FrameLog]` comes every 100
  frames, with the camera distance and the triangles.

### round5 run [M]

- Camera 20 to 45: 34 to 57 ms a frame, 100k to 175k triangles. Vertex time 8 to 22 ms, fragment time 22 to 44 ms:
  at that zoom the pixels are the GPU's limit. Camera 104 to 130: 98 ms, 523k triangles, vertex 94 and fragment
  45 ms: there the triangles are.
- `update` 10 to 28 ms, of which the open windows up to 16.
- CDRAM stays at 75008 KB and main memory goes from 46 to 50 MB while the world loads: one 4 MB block fell to main
  memory before the first town frame, and none after. It was left there: nothing says it is a texture that is read
  often.

### Round 6 (round6 VPK): what it changes

Settings revision 10 turns these on once; each has its own key.

- `ext.half_shaders` (VkVita patch 0014): colour, light and fog in `half`; a value stays in `float` when a texture
  coordinate, a depth, a derivative, a dot product or a division is made from it. All 465 of the game's programs
  translate, 226 of the 250 pixel programs contain `half`. Read from settings.cfg before the device starts, as the
  registry is filled later. Not measured: no Cg compiler on the PC.
- `ext.light_terrain`: copies of the ground's pixel program without the snow's read (no snow lying), without the
  cliff's three reads (chunks with no cliff to see) or with one of the three (chunks past 70 units). The blend map's
  cliff byte is the slope, and up to 3 % counts as none; still only 1 chunk of 256 or 576 of a generated map is
  free of it, so the snow and the distance are what pays.
- `ext.terrain_lod`: a ground chunk takes every 2nd or 4th vertex when its shape changes by under a pixel; edges to
  a finer neighbour are stitched, and chunks under roads and decals keep full detail.
- `ext.terrain_late_leaves`: buildings and people draw before the pictures with holes (leaves, herbs), and those
  before the ground: the GPU drops covered pixels only behind surfaces without holes.
- `ext.simple_water`: the water's program without the frame copy, blended over the ground. One scene and one copy
  less in a view with water. Off by itself with `ext.better_water` or `ext.winter_ice`.
- `ext.leaf_lod_proxy` 80 (LEAF_LOD.md) and `ext.lod_distance_clutter` 80: herbs only. Stone and ore were tried and
  put back: the player looks for them from afar.
- `ext.scene_scale_auto` 60: the 3D size goes from 75 to 60 % when the fragment time is over 38 ms twice in a row and
  longer than the vertex time, and back when it would be under 28 ms at the larger size (VkVita patch 0015; it needs VkVita's `profile` flag, which the
  build sets).
- `ext.texture_quality_focus_mb` 8: with `ext.texture_quality_drop` 2, the ground's and buildings' textures keep one
  level more until 8 MB are given.
- `ext.color_boost`: saturation and contrast in the pass that stretches the 3D view, so no extra pass.
- `ext.once_a_frame`: windows, camera and buttons once a drawn frame, not once an update.
- Left out: coordinates packed two to an interpolator (`.zw` reads). VkVita builds the vertex and the pixel program
  apart, and every pair would have to change together. (Round 7 does it.)

### round6 run [M]

- 27 to 30 fps at camera distance 20 to 27, 23 to 28 at 30 to 40, 17 to 20 at 54 to 69.
- 60 to 94 draws a frame. A draw costs 14.5 to 16 us of state and 17 to 25 us of uniforms.
- CDRAM: textures 35 MB, still geometry 24.5 MB, the parameter buffer 24 MB, of 112 MB.
- `ext.scene_scale_auto` stayed at 60 %: it judged by the whole frame's fragment time, the interface and the
  reflection included.

### Round 7 (round7 VPK): what it changes

Settings revision 11. Each has its own key; L held while the game starts turns them all off, L and R on again. None of
it is measured yet: the benchmark below is there for that.

VkVita (tools/vita/vkvita_patches/README.md, 0016 to 0023), read when the game starts:

- `ext.fast_shaders`: `-O3` and fast maths. `ext.direct_textures`: a texture coordinate packed in an interpolator's
  `.zw` gets one of its own, in the vertex and the pixel program together, so the GPU can fetch before the pixel runs.
- `ext.draw_cache`: a draw sets only the state, textures and constants that changed.
- `ext.spare_memory`: still geometry in the contiguous main memory (up to 26 MB) nothing else uses. This leaves video
  memory for `ext.texture_quality_focus_mb` 24.
- `ext.thread_cores`: the game's own thread has a core, the display queue and the loaders share the others.
- `ext.scene_msaa`: the 3D view at two samples. Off; only the benchmark turns it on.

The picture:

- The ground decals' depth bias is no longer rounded to nothing (0016): the dashes at the buildings' feet.
- `ext.terrain_lod` errors are judged at the 3D view's real size, so more chunks get coarser.
- `ext.leaf_lod_proxy` from 60, only while the trees have leaves.
- `ext.scene_scale_auto` steps 75, 67, 60 % and judges by the 3D view alone. `ext.scene_scale_sharpen` sharpens in the
  pass that stretches the view.
- `ext.grounded_light`: softer dark ground at the walls, a warmer sun and a cooler shade. No drawing time.

The pad: `ext.place_snap`, `ext.alert_cycle`, `ext.inspect_badge`, `ext.panel_dock`, `ext.show_grid_placing`,
`ext.auto_builders` (off); Triangle with Square copies the building under the pointer, with Circle opens the
favourites, with Cross goes to the next alert.

The buttons held at a start are read for its first second, and again while the loading screens show (held for a
second, the game starts again for them): the first Round 7 build looked only in the first moments and saw nothing.
When the system refuses to start the game again, the player is asked to, and the benchmark goes on from there.

The benchmark (`src/diag/bench.cpp`): R held while the game starts. It loads the newest save, or starts a small town
when there is none, measures the live switches in turn and then starts the game again once for each start-time switch.
`ux0:data/OpenBA/bench.txt` gets a line for each; the player's settings come back at the end, or at the next ordinary
start when it was stopped. The game's clock runs on meanwhile: compare a switch with the "everything on" line before
and after it.

### Main RAM [M]

- The game's newlib heap is 96 MB and the small-map run peaked at **75.5 MB**, with 143 MB of user memory
  still free in game. The heap is not the limit for the game; raise it only when a measured town needs it.
- The engine's arena is separate memblocks (`allocator_vita.cpp`), not in the newlib heap.
- The six unit `bad_alloc`s are test sizes, not product limits (§4).

## 4. Unit tests (v6 run): real bugs and Vita quirks

1,866 ok, 11 FAIL, 12 TIMEOUT, 667 skipped (most LP64-only layout pins).

| Test | Class | Why |
|---|---|---|
| `ext_compress_ao_cached_chain_equals_a_fresh_encode` | **Real** | DerivedCache `Store::Open` fails on the Vita: the known lock-file bug. Also leaves the game without its derived cache |
| `file_map_read_matches_seek_and_read` | **Real, low** | 3 of 9 cases: the end-of-file / past-end seeks of the handle-read fallback (no `mmap` on the Vita) [H]. In-range reads, which the game does, match |
| `erosion_special_values_match_reference` | Vita quirk | The test plants denormals and NaN payloads; the Vita's VFP runs flush-to-zero / default-NaN. Every ordinary erosion test (noise, ties) matches the reference on the device |
| `string_to_float_exponent_clamp_values` | Vita quirk | `1e-38` is a denormal: flushed to 0 |
| `ext_custom_maps_list_scan_newest_first` | Vita quirk (test) | The test sets file times; `SceIo` cannot |
| `allocator_hot_path_matches_transcription_*` (4) | Test size | 2 x 64 MB arenas against a 96 MB heap |
| `sharp_encode_4096_timing` | Test size | A 4096² RGBA image and its chain |
| `ext_map_overlays_wire_round_trip` | Test size [H] | Builds a history at the 4096-tile maximum |
| 12 TIMEOUTs | Speed | Over the 10 s per-test limit at 444 MHz; none hung |

Real, not in the unit run: V2-18 (`sched_yield` is a 1 ms sleep on the Vita, slowing every spin hand-off and
probably the path-worker waits), the intermittent path-worker shutdown hang.

## 5. Strategy

**Not vitaGL.** vitaGL is the more mature GXM layer (it samples depth and draws instances natively), but it
meets the same GXM limits (one colour output, no compute), and OpenBA has no GL backend or GLSL: it would add
a SPIR-V → GLSL step in front of vitaGL's GLSL → Cg translator (design §6.3), on a CPU-bound target. It is
the reference for *how* to do things on GXM, not a backend to adopt.

**VkVita for first pixels, then fix it or go native where it costs.** VkVita's real costs for OpenBA are
gaps #5 and #6 (per-instance draws and per-draw uniform copies), not a missing feature. Design §6.4 already
plans a native GXM backend for the shipped game; the device numbers from the next runs decide when (task R-7).
Until then, three VkVita patches would each remove a gap (they mean carrying a fork of the submodule):

1. Depth sampling (#4): a sampled depth image as a **DF32M, linear, force-stored** depth surface, read back as
   `SCE_GXM_TEXTURE_FORMAT_DF32M`; vitaGL does exactly this (`gxm.c:555`, `framebuffers.c:1089`).
2. Uniform buffers (#6): large UBO arrays as GXM uniform buffers the GPU reads in place.
3. Native instancing (#5): `sceGxmDraw` with an instance index source instead of one draw per instance.

**The "mobile" visual profile for the Vita** (most already in the Vita seed): no AO, no better water/clouds/
trees, no depth of field, MSAA 1x, 30 FPS cap, texture drop 1, leaf LOD on; to add: shadows off or 512²
until #4 is fixed, reflection off or quarter size, a capped zoom-out and a shorter far LOD (S7's 4.7 M
triangles and 21,000 instances are out of reach either way).

**Seeing what happens on a black screen.** VkVita's `profile` line (every 300 frames) and the `[Memory]`
heartbeat are in the logs. An on-screen line needs drawing: VkVita's splash hook (`vkvSetSplashDraw` +
`vkvSplashText`) draws text only until the first present, which comes early in the load; after that, a
telemetry line needs the game's UI to draw (ext.fps_counter) or a small overlay drawn by the backend.
