#pragma once
// Minimal test harness for tests/unit (ENDGAME B). No dependencies.
// tests/unit/README.md describes the build, the macros and the skip mechanism.
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace unit {
struct Test { const char* name; void (*fn)(); Test* next; const char* file; };
inline Test*& Head() { static Test* head = nullptr; return head; }
inline int& Failures() { static int n = 0; return n; }
// Skips: a test that cannot run on this host (no game install, a compile-time switch off)
// says so with UNIT_SKIP and returns. main.cpp counts them and lists them at the end so a
// skipped test is never mistaken for a passed one; the exit code counts failures only.
struct Skip { const char* name; const char* reason; Skip* next; };
inline Skip*& Skips() { static Skip* head = nullptr; return head; }
inline int& Skipped() { static int n = 0; return n; }
inline const char*& Current() { static const char* name = nullptr; return name; }
inline void RecordSkip(const char* reason) {
    Skip* s = new Skip{Current() ? Current() : "?", reason, nullptr};
    Skip** tail = &Skips();
    while (*tail) tail = &(*tail)->next;
    *tail = s;
    ++Skipped();
    std::printf("skip %s: %s\n", s->name, reason);
}
struct Register { Register(Test* t) { t->next = Head(); Head() = t; } };

// Files whose tests only mean something on LP64 (UNIT_FILE_LP64_ONLY below).
struct Lp64File { const char* file; const char* reason; Lp64File* next; };
inline Lp64File*& Lp64Files() { static Lp64File* head = nullptr; return head; }
struct RegisterLp64File {
    Lp64File entry;
    RegisterLp64File(const char* file, const char* reason) : entry{file, reason, Lp64Files()} {
        Lp64Files() = &entry;
    }
};
// The reason t is a skip on this build, or null when it runs: a test in a UNIT_FILE_LP64_ONLY
// file is a skip on an ILP32 build (the Vita port).
inline const char* Lp64OnlyReason(const Test* t) {
    if constexpr (sizeof(void*) == 8) return nullptr;
    for (const Lp64File* f = Lp64Files(); f; f = f->next) {
        if (std::strcmp(f->file, t->file) == 0) return f->reason;
    }
    return nullptr;
}

#if defined(OPENBA_VITA_UNIT_VPK)
// The PS Vita test VPK's runner (tests/unit/vita/unit_vita_start.cpp): its skip list (thread-starting
// files, tests that went over the per-test limit) and the tests an earlier launch of the same run did.
const char* VitaSkipReason(const Test* t);
bool VitaRanBefore(const Test* t);
#endif

// Called once per selected test, before it runs: true when an earlier launch of this run already ran it
// (the Vita VPK relaunches itself after a test goes over its time limit); it is then not counted at all.
inline bool RanBefore(const Test* t) {
#if defined(OPENBA_VITA_UNIT_VPK)
    return VitaRanBefore(t);
#else
    (void)t;
    return false;
#endif
}

// The reason t is a skip on this build, or null when it runs. Called once per test, just before it runs.
inline const char* SkipReason(const Test* t) {
#if defined(OPENBA_VITA_UNIT_VPK)
    if (const char* vita = VitaSkipReason(t)) return vita;
#endif
    return Lp64OnlyReason(t);
}
}  // namespace unit

// Once at file scope, in a test file whose checks are x64 facts: retail's x64 layout (sizes,
// alignments, raw offsets into an object's bytes, which src/engine/abi.h makes documentation
// at ILP32 through RT_PIN_LAYOUT) or 64-bit pointer values. Its tests run on LP64 and are
// reported as skips at ILP32 with `reason`. Checks that must also hold on the Vita belong in a
// file without it.
#define UNIT_FILE_LP64_ONLY(reason) \
    static unit::RegisterLp64File unit_lp64_file_reg(__FILE__, "LP64 only: " reason)

#define UNIT_TEST(Name) \
    static void Name(); \
    static unit::Test Name##_test{#Name, &Name, nullptr, __FILE__}; \
    static unit::Register Name##_reg(&Name##_test); \
    static void Name()

// Records the skip (counter + reason), prints `skip <name>: <reason>`, returns from the test.
#define UNIT_SKIP(reason) do { unit::RecordSkip(reason); return; } while (0)

#define CHECK(cond) do { if (!(cond)) { \
    std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++unit::Failures(); } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
    std::printf("  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); ++unit::Failures(); } } while (0)
// An x64 layout literal (a retail offset or alignment), the runtime twin of RT_PIN_LAYOUT
// (src/engine/abi.h): checked on LP64, documentation only at ILP32 (the Vita port).
#define CHECK_PIN_EQ(a, b) do { if constexpr (sizeof(void*) == 8) CHECK_EQ(a, b); } while (0)
// A retail (x64) object size, the runtime twin of RT_PIN_SIZE: equal on LP64; at ILP32 the
// object fits in the retail size, so a retail-sized allocation still holds it.
#define CHECK_PIN_SIZE(a, b) do { if constexpr (sizeof(void*) == 8) CHECK_EQ(a, b); \
    else CHECK((a) <= (b)); } while (0)
// Compare within one function call so temporary strings keep their c_str() alive
// until both arguments have been compared on every compiler.
namespace unit {
inline void CheckStrings(const char* a, const char* b, const char* file, int line,
                         const char* exprA, const char* exprB) {
    if (!((a == nullptr && b == nullptr) || (a && b && std::strcmp(a, b) == 0))) {
        std::printf("  FAIL %s:%d: %s == %s (\"%s\" vs \"%s\")\n", file, line,
                    exprA, exprB, a ? a : "(null)", b ? b : "(null)");
        ++Failures();
    }
}
}  // namespace unit
#define CHECK_STREQ(a, b) ::unit::CheckStrings((a), (b), __FILE__, __LINE__, #a, #b)
