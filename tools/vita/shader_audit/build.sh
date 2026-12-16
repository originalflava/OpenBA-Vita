#!/usr/bin/env bash
# tools/vita/shader_audit/build.sh -- builds vita-shader-audit (shader_audit.cpp) on a Linux host.
#   tools/vita/shader_audit/build.sh [build dir]      (default: build/vita-shader-audit)
# Needs g++ (C++17) and the submodules third_party/dxbc-spirv and third_party/SPIRV-Headers
# (git submodule update --init third_party/dxbc-spirv third_party/SPIRV-Headers). On Windows, run it
# in a Linux container, e.g.:
#   docker run --rm -v "<repo>:/src" -w /src gcc:latest tools/vita/shader_audit/build.sh
# The compile lines follow src/render/vulkan/backend.cmake's (the dxbc_spv library, its forwarding
# headers for the nested SPIRV-Headers submodule, the converter's defines) without configuring the
# whole tree.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="${1:-$ROOT/build/vita-shader-audit}"
DXBC="$ROOT/third_party/dxbc-spirv"
SPVH="$ROOT/third_party/SPIRV-Headers/include"
if [ ! -f "$DXBC/dxbc/dxbc_api.h" ] || [ ! -f "$SPVH/spirv/unified1/spirv.hpp" ]; then
    echo "needs the third_party/dxbc-spirv and third_party/SPIRV-Headers submodules" >&2
    exit 2
fi
mkdir -p "$OUT/obj" "$OUT/shim/include" "$OUT/shim/submodules/spirv_headers/include/spirv/unified1"
for h in spirv.hpp GLSL.std.450.h; do
    printf '#include "%s"\n' "$SPVH/spirv/unified1/$h" > "$OUT/shim/submodules/spirv_headers/include/spirv/unified1/$h"
done
COMMIT="$(git -C "$DXBC" rev-parse --short=12 HEAD 2>/dev/null || echo unknown)"
JOBS="${JOBS:-8}"

# dxbc_spv: upstream's code, its warnings are not ours (-w), asserts compiled out as in the backend's
# non-debug flavours.
objs=()
pids=()
for src in "$DXBC"/dxbc/*.cpp "$DXBC"/ir/*.cpp "$DXBC"/ir/passes/*.cpp "$DXBC"/spirv/*.cpp "$DXBC"/util/*.cpp; do
    rel="${src#$DXBC/}"
    obj="$OUT/obj/dxbc_${rel//\//_}.o"
    objs+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        g++ -std=c++17 -O2 -w -DNDEBUG -I "$DXBC" -I "$OUT/shim/include" -c "$src" -o "$obj" &
        pids+=($!)
        if [ "${#pids[@]}" -ge "$JOBS" ]; then
            wait "${pids[0]}"
            pids=("${pids[@]:1}")
        fi
    fi
done
for p in "${pids[@]}"; do wait "$p"; done

# VkVita's translator (GPL-3.0-or-later, third_party/vkvita_spirv), against the pinned SPIRV-Headers.
for src in vkv_spirv vkv_spirv_cg vkv_spirv_lower; do
    gcc -std=gnu11 -O2 -I "$SPVH/spirv/unified1" -c "$ROOT/third_party/vkvita_spirv/$src.c" -o "$OUT/obj/$src.o"
    objs+=("$OUT/obj/$src.o")
done

# The backend's converter, the legalize passes and the tool.
CXXFLAGS=(-std=c++17 -O1 -g -Wall -Wextra --include="$ROOT/src/engine/abi.h" -I "$ROOT/src/render/vulkan" -I "$ROOT/src" -I "$ROOT/src/engine" -I "$ROOT/src/platform/common"
          -I "$ROOT/tools/vulkan" -I "$ROOT/third_party/vkvita_spirv")
g++ "${CXXFLAGS[@]}" -DBANISHED_DXBC_SPIRV_COMMIT="\"$COMMIT\"" -DDXBC_SPV_ENABLE_SM5 -DDXBC_SPV_ENABLE_SPIRV \
    -isystem "$DXBC" -isystem "$OUT/shim/include" -c "$ROOT/src/render/vulkan/shader_convert.cpp" -o "$OUT/obj/shader_convert.o"
for src in src/render/vulkan/spirv_combine.cpp src/render/vulkan/spirv_legalize.cpp src/ext/derived_cache/hash64.cpp \
           tools/vita/shader_audit/census.cpp tools/vita/shader_audit/shader_audit.cpp; do
    obj="$OUT/obj/$(basename "$src" .cpp).o"
    g++ "${CXXFLAGS[@]}" -c "$ROOT/$src" -o "$obj"
    objs+=("$obj")
done
g++ -o "$OUT/vita-shader-audit" "$OUT/obj/shader_convert.o" "${objs[@]}"
echo "built $OUT/vita-shader-audit"
