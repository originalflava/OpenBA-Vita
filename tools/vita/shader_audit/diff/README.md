# V1-2b: does the Cg render what the desktop SPIR-V renders?

Host-only, on the player's own data (`docs/PORTING_VITA_TASKS.md` V1-2b). Every retail permutation runs
twice on lavapipe (Mesa's CPU Vulkan driver): once from the desktop module the Vulkan backend uses (the
reference), and once from the Cg that the Vita chain makes of it, parsed back as HLSL by glslang the way
VkVita's own test does (`third_party/vkvita_spirv/tests/difftest.py`, vendored unmodified). Both runs
get the same uniform buffers, textures and vertices.

- **Pixel programs:** a generated vertex shader feeds each varying (each location *and* component) a
  distinct ramp over a full-screen quad. The 32x32 RGBA32F images are compared.
- **Vertex programs:** 16 points with deterministic attributes. Every output (position, then each
  location and component) is captured with transform feedback, patched into both modules the same
  way, and the values are compared. Nothing is rasterized, so a transform that moves the points off
  screen is still compared.
- A permutation passes when every value agrees within 2e-3 relative (`REL_TOL`).

## Run

```sh
# 1. the inputs: each permutation's desktop SPIR-V and its Cg (with VkVita's uniform table)
tools/vita/shader_audit/build.sh            # in gcc:latest, as for the census
build/vita-shader-audit/vita-shader-audit <game dir> --csv census.csv --diff-dir diffin
# 2. the comparison, in the image built from this folder's Dockerfile (docker build -t openba-v1diff .)
gcc -O1 -o /tmp/v1_render tools/vita/shader_audit/diff/v1_render.c -lvulkan
V1_RENDER=/tmp/v1_render python3 tools/vita/shader_audit/diff/v1_diff.py diffin diffout --census census.csv
```

It writes `diffout/v1_diff.csv` (one row per permutation: `ok` / `FAIL` / `ERROR`, the largest relative
difference, the first error) and `diffout/census_with_diff.csv` (the census plus `pixel_diff` and
`pixel_max_diff`). Everything it writes comes from the player's data, so none of it goes into the tree.
A full run takes about 20 s on 8 cores.

## What the harness does not cover

- **Shadow compares** are compared with nearest filtering on both sides. VkVita emulates a compare
  sampler in Cg (`vkv_compare`, one texel), so the reference uses a nearest compare sampler. Hardware
  PCF, the bilinear blend of four compares that a desktop GPU gives a linear compare sampler, is not
  part of the comparison. Whether the Vita's shadow edges need it is a V4 visual check.
- **Uniform values** follow one pattern (floats in [-0.25, 1), small integers where the translator
  types a uniform `int` / `uint`), not the game's real constants, and the textures are 8x8 patterns.
  A branch that only real data reaches is not exercised.
- **lavapipe is not the Vita.** This checks the translation's meaning. The on-device compile test
  (`shader_compile_vita.cpp`) checks that Sony's compiler accepts the result.
- The ext.* DXBC rewrites are not in the census (see `shader_audit.cpp`).
