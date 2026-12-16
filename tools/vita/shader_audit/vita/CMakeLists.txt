# tools/vita/shader_audit/vita/CMakeLists.txt -- the console half of the Vita shader census (V1-3)
#
# A VPK of its own (title OPBA00002, "OpenBA Shader Test"), so installing it leaves OpenBA in place.
# shader_compile_vita.cpp says what it does. Built with VitaSDK, from the repository root:
#   docker run --rm -v "<repo>:/src" -w /src vitasdk/vitasdk:latest sh -c \
#     'cmake -S tools/vita/shader_audit/vita -B build/vita-shader-test && cmake --build build/vita-shader-test -j8'
# Output: build/vita-shader-test/OpenBAShaderTest.vpk.
#
# Linked: the Vulkan backend's converter and dxbc-spirv (MIT), VkVita's translator (GPL-3.0-or-later),
# and vitaShaRK (LGPL-3.0, VitaSDK's libvitashark.a) with Sony's compiler stub. A test tool for the
# player's own console; it is not a release package (THIRD_PARTY_NOTICES.md's vitaShaRK note applies
# before any release links it).
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(OpenBAShaderTest C CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "OpenBA Shader Test")
set(VITA_TITLEID "OPBA00002")
set(VITA_VERSION "01.00")

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
set(DXBC "${ROOT}/third_party/dxbc-spirv")
set(SPVH "${ROOT}/third_party/SPIRV-Headers/include")
if(NOT EXISTS "${DXBC}/dxbc/dxbc_api.h" OR NOT EXISTS "${SPVH}/spirv/unified1/spirv.hpp")
  message(FATAL_ERROR "needs the third_party/dxbc-spirv and third_party/SPIRV-Headers submodules")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# dxbc-spirv's nested SPIRV-Headers submodule, forwarded to the pinned top-level one
# (src/render/vulkan/backend.cmake does the same).
set(SHIM "${CMAKE_BINARY_DIR}/dxbc_spv_shim")
foreach(h spirv.hpp GLSL.std.450.h)
  file(WRITE "${SHIM}/submodules/spirv_headers/include/spirv/unified1/${h}"
       "#include \"${SPVH}/spirv/unified1/${h}\"\n")
endforeach()
file(MAKE_DIRECTORY "${SHIM}/include")

file(GLOB DXBC_SRCS "${DXBC}/dxbc/*.cpp" "${DXBC}/ir/*.cpp" "${DXBC}/ir/passes/*.cpp" "${DXBC}/spirv/*.cpp"
     "${DXBC}/util/*.cpp")
add_library(dxbc_spv STATIC ${DXBC_SRCS})
target_include_directories(dxbc_spv PRIVATE "${DXBC}" "${SHIM}/include")
target_compile_options(dxbc_spv PRIVATE -w -O2)
target_compile_definitions(dxbc_spv PRIVATE NDEBUG)

add_library(vkvita_spirv STATIC "${ROOT}/third_party/vkvita_spirv/vkv_spirv.c"
            "${ROOT}/third_party/vkvita_spirv/vkv_spirv_cg.c" "${ROOT}/third_party/vkvita_spirv/vkv_spirv_lower.c")
target_include_directories(vkvita_spirv PRIVATE "${SPVH}/spirv/unified1")
target_compile_options(vkvita_spirv PRIVATE -std=gnu11 -O2)

execute_process(COMMAND git -C "${DXBC}" rev-parse --short=12 HEAD OUTPUT_VARIABLE DXBC_COMMIT
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(DXBC_COMMIT STREQUAL "")
  set(DXBC_COMMIT unknown)
endif()

add_executable(OpenBAShaderTest
  "${ROOT}/tools/vita/shader_audit/shader_compile_vita.cpp"
  "${ROOT}/tools/vita/shader_audit/census.cpp"
  "${ROOT}/src/render/vulkan/shader_convert.cpp"
  "${ROOT}/src/render/vulkan/spirv_combine.cpp"
  "${ROOT}/src/render/vulkan/spirv_legalize.cpp"
  "${ROOT}/src/ext/derived_cache/hash64.cpp")
target_include_directories(OpenBAShaderTest PRIVATE "${ROOT}/src/render/vulkan" "${ROOT}/src" "${ROOT}/src/engine"
                           "${ROOT}/src/platform/common" "${ROOT}/tools/vulkan" "${ROOT}/third_party/vkvita_spirv")
target_compile_options(OpenBAShaderTest PRIVATE -O2 -Wall -Wextra "--include=${ROOT}/src/engine/abi.h")
set_source_files_properties("${ROOT}/src/render/vulkan/shader_convert.cpp" PROPERTIES
  COMPILE_DEFINITIONS "BANISHED_DXBC_SPIRV_COMMIT=\"${DXBC_COMMIT}\";DXBC_SPV_ENABLE_SM5;DXBC_SPV_ENABLE_SPIRV"
  COMPILE_OPTIONS "-isystem;${DXBC};-isystem;${SHIM}/include")
# __sce_headroom: room for vita-elf-create's module info after the text segment (the main
# CMakeLists.txt's Vita link block says why: without it, "segment 1 overlaps").
target_link_options(OpenBAShaderTest PRIVATE -Wl,--defsym=__sce_headroom=0x10000)
target_link_libraries(OpenBAShaderTest PRIVATE dxbc_spv vkvita_spirv
  vitashark SceShaccCgExt taihen_stub SceShaccCg_stub SceGxm_stub SceKernelDmacMgr_stub m)

vita_create_self(eboot.bin OpenBAShaderTest UNSAFE)
vita_create_vpk(OpenBAShaderTest.vpk ${VITA_TITLEID} eboot.bin VERSION ${VITA_VERSION} NAME "${VITA_APP_NAME}")
