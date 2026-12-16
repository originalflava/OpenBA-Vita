# vkvita_spirv: VkVita's SPIR-V to Cg translator (vendored)

The four source files (and one test script) of [DrDecki/VkVita](https://github.com/DrDecki/vkvita)'s shader translator, copied
unmodified from commit `a20c565761ae8a90f96b5264f2b10865fcd83a60` (2026-11-17):

| File here | Upstream |
|---|---|
| `vkv_spirv.h` | `src/vkv_spirv.h` |
| `vkv_spirv.c` | `src/vkv_spirv.c` |
| `vkv_spirv_lower.c` | `src/vkv_spirv_lower.c` |
| `vkv_spirv_cg.c` | `src/vkv_spirv_cg.c` |
| `LICENSE` | `LICENSE` |
| `tests/difftest.py` | `tests/spirv/difftest.py` (its Cg-to-HLSL and uniform helpers, imported by `tools/vita/shader_audit/diff/v1_diff.py`) |

**Licence: GPL-3.0-or-later** (every file's SPDX line; `LICENSE` is the GPL-3.0 text). OpenBA is GPL-3.0.

Upstream compiles these against its own copy of the Khronos headers (`third_party/spirv/spirv.h`,
`GLSL.std.450.h`). Here they compile against the pinned `third_party/SPIRV-Headers`
(`include/spirv/unified1`, the same SpvVersion 1.6 revision 1), so no Khronos file is copied.

Used by: `tools/vita/shader_audit` (the Vita shader census, `docs/PORTING_VITA_TASKS.md` V1-2), a host tool.
Nothing in `OpenBA` links it yet; the VkVita renderer bring-up (V4) is its first runtime user.

To update: copy the same files from a newer upstream commit, change the commit above and in
`THIRD_PARTY_NOTICES.md`, rerun the census.
