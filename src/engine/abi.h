#pragma once
// src/engine/abi.h -- the data model every pinned layout in the tree assumes, checked once
// (Phase D.4, plans/ABI.md step C.2). Force-included into every C++ file of the tree by CMake
// (BANISHED_ABI_FLAGS), so the RT_PIN macros below reach every header that pins; also included by
// global_types.h.
//
// The tree is built by GCC, which lays classes out by the Itanium C++ ABI on every target
// (MinGW-w64 and Linux x86-64 among them). The ~6,900 sizeof / offsetof asserts prove that this
// layout reproduces retail's MSVC offsets; they hold on any target where the facts below hold.
// A pinned layout holds only fixed-width integers, pointers, float / double, bool, enums and
// other pinned classes: never `long` (4 bytes on Win64, 8 on Linux), `wchar_t` (2 / 4), `size_t`,
// a bit-field or a native lock / handle type. `tools/abi_audit.py` enforces that rule.

#include <climits>
#include <cstdint>

// RT_PIN_SIZE / RT_PIN_LAYOUT -- the retail layout pins (tools/abi_pin_codemod.py wrote them).
//
// On a 64-bit target (LP64: x86-64, arm64) they are the plain static_asserts they replaced: every
// sizeof / offsetof / alignof is checked against retail's x64 number, exactly as before.
// On a 32-bit target (ILP32: ARMv7, the PS Vita, docs/PORTING_VITA_DESIGN.md §5.3) pointers are
// 4 bytes, so the x64 numbers do not hold and do not matter at run time: dispatch is native C++
// and the serializer writes field by field. There:
//   RT_PIN_SIZE(sizeof(X), N, msg)  checks sizeof(X) <= N. A pinned class only shrinks at ILP32
//                                   (every member's size and alignment is <= its x64 one), so the
//                                   retail-sized MemAlloc(N) that placement-news X stays large
//                                   enough: that is the fact worth keeping.
//   RT_PIN_LAYOUT(expr, msg)        checks nothing: an x64 offset documented, not relied on.
// Pins that must hold on every target (an element width a core relies on, a data-model fact)
// stay plain static_assert.
#if UINTPTR_MAX == UINT64_MAX
#define RT_ABI_LP64 1
#define RT_PIN_SIZE(size_expr, retail_size, msg) static_assert((size_expr) == (retail_size), msg)
#define RT_PIN_LAYOUT(...) static_assert(__VA_ARGS__)
#elif UINTPTR_MAX == UINT32_MAX
#define RT_ABI_LP64 0
#define RT_PIN_SIZE(size_expr, retail_size, msg) static_assert((size_expr) <= (retail_size), msg)
#define RT_PIN_LAYOUT(...) static_assert(true, "x64 layout pin: not checked at ILP32")
#else
#error "unsupported data model: OpenBA builds for LP64 and ILP32 targets"
#endif

#if RT_ABI_LP64
static_assert(sizeof(void*) == 8, "the retail layouts are x64: 8-byte pointers");
#else
static_assert(sizeof(void*) == 4, "ILP32: 4-byte pointers (docs/PORTING_VITA_DESIGN.md §5.1)");
#endif
static_assert(sizeof(int) == 4, "int is 4 bytes");
static_assert(sizeof(short) == 2, "short is 2 bytes");
static_assert(sizeof(long long) == 8, "long long is 8 bytes");
static_assert(sizeof(float) == 4, "float is 4 bytes");
static_assert(sizeof(double) == 8, "double is 8 bytes");
static_assert(sizeof(bool) == 1, "bool is 1 byte");
static_assert(alignof(int64_t) == 8, "int64_t is 8-aligned (retail's 8-byte fields)");
static_assert(alignof(double) == 8, "double is 8-aligned");
static_assert(CHAR_BIT == 8, "8-bit bytes");
static_assert(static_cast<char>(-1) < 0,
              "char is signed, as MSVC's is (build with -fsigned-char on AArch64)");
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__,
              "little-endian: the save format and the raw-offset reads assume it");

// RT_ASM_LABEL("_ZTV...") -- bind a declaration to a symbol by its linker name. The literal is
// the C++ (Itanium) name; the target's user-label prefix (empty on x86-64 MinGW and Linux, `_`
// on macOS) is pasted in front of it, so the label names the same symbol on every target.
#define RT_ABI_STR2(x) #x
#define RT_ABI_STR(x) RT_ABI_STR2(x)
#define RT_ASM_LABEL(sym) __asm__(RT_ABI_STR(__USER_LABEL_PREFIX__) sym)
