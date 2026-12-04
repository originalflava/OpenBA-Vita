# 32-bit ARM Linux (armhf) host-side test build for the PS Vita port: the Vita's own data model
# and ABI (ILP32, ARM EABI 8-byte alignment of int64_t / double, Cortex-A9 Thumb-2 hard-float),
# run on a desktop under qemu-arm with GDB and the sanitizers, so ILP32 layout bugs surface in
# seconds instead of a VPK round-trip. (An i686 -m32 build is not a substitute: i386 aligns
# int64_t and double to 4 inside structs, and src/engine/abi.h rejects that data model.)
#
#   cmake --preset linux-armhf-null-asan          # CMakePresets.json
#   cmake --build build/linux-armhf -t unit
#   ASAN_OPTIONS=detect_leaks=0 qemu-arm -L /usr/arm-linux-gnueabihf build/linux-armhf/unit
#   cmake --build build/linux-armhf -t OpenBA
#   bash tools/linux_armhf_run.sh menu build/linux-armhf ~/banished_armhf "<retail install>"
#
# The linux-armhf-null-perf preset (build/linux-armhf-perf, no sanitizers) is the one to measure
# memory with. Under qemu-user the guest's heap sits below 2 GB; the Vita's is above it, so a
# pointer converted straight to a 64-bit integer (sign-extended by GCC on a 32-bit target) only
# misbehaves on the device: convert through uintptr_t.
#
# Needs (Debian/Ubuntu): g++-arm-linux-gnueabihf qemu-user. LeakSanitizer cannot run under
# qemu-user: run with ASAN_OPTIONS=detect_leaks=0.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7l)
set(_vita_cpu -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb)
# The CPU flags ride on the compiler command itself (a compiler + mandatory-argument list): the
# top-level CMakeLists sets a plain CMAKE_C_FLAGS before SDL enables C, which would drop flags
# carried in the CMAKE_<LANG>_FLAGS variables from SDL's compile lines.
set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc ${_vita_cpu})
set(CMAKE_CXX_COMPILER arm-linux-gnueabihf-g++ ${_vita_cpu})
set(CMAKE_FIND_ROOT_PATH /usr/arm-linux-gnueabihf)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-arm -L /usr/arm-linux-gnueabihf)
