# V1-4: the desktop counters behind §10.1 and U5-U7

`docs/PORTING_VITA_TASKS.md` V1-4 asks for desktop numbers before the Vita has a renderer: mesh and terrain
vertex memory, the GPU heap by resource type after load, and draws, instances per draw and uniform bytes per
frame in the S1, S4 and S7 views (`docs/PORTING_VITA_DESIGN.md` §10.1, §16 scenarios, §19 U5-U7).

## What the backend prints

The Vulkan backend's frame lines (`src/render/vulkan/draw.cpp` `DrawLogFrame`, stderr, at frame 1 and every
300 frames, in every build) now end with a second line:

```
[Vulkan] frame=N recorded draws=D instances=I ring=RB | memory: vb .. KB/n ib .. host-vb/ib .. host-ub .. host-other .. textures .. targets ..
```

- `recorded draws` / `instances`: the draws the frame recorded and the instances they drew (instances per
  draw = I / D). The first frame line's `draws=` is the engine's own count (submitted, before any skip).
- `ring`: the constant bytes the frame wrote to the uniform ring, so uniform bytes per frame (U7).
- `memory`: live GPU allocations by class, from each allocation's VMA size (`resources.h` `MemoryClass`):
  static (device-local) vertex / index / other, host-visible vertex-or-index (dynamic buffers), uniform (the
  ring), other host (staging, readback), sampled textures, render targets. U6's mesh + terrain vertex memory
  is `vb` + `ib` (+ `host-vb/ib` for the dynamic ones); the backend cannot tell a terrain buffer from a mesh
  buffer, so the split between them is not measured here.

The CPU heap by type (U5) comes from the existing engine-heap accounting, `BANISHED_ALLOC_STATS=1`
(`src/diag/alloc_stats.cpp`), not from this.

## Run (no Windows toolchain needed)

The counts do not depend on the GPU's speed, so the Linux build on lavapipe under Xvfb gives the same
numbers as a desktop GPU for the same view.

```sh
docker build -t openba-v1measure tools/vita/v1_measure
# the Linux Vulkan build (needs the Vulkan-Headers and VulkanMemoryAllocator submodules)
docker run --rm -v "<repo>:/src:ro" -v openba-linux-build:/bld -w /src openba-v1measure \
  sh -c 'cmake -S /src -B /bld/perf -G Ninja -DBANISHED_FLAVOUR=perf && cmake --build /bld/perf -j8 -t OpenBA'
# the three views
docker run --rm -v "<repo>:/src:ro" -v openba-linux-build:/bld -v "<retail dir>:/game:ro" -v "<out>:/out" \
  -w /src openba-v1measure bash tools/vita/v1_measure/run.sh /bld/perf /game /out
```

`run.sh` writes one folder per scene (the four standalone logs and `route.txt`) and `summary.txt`.
