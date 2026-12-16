// ============================================================================
// src/platform/vita/printf_vita.cpp -- C99 length modifiers for VitaSDK's printf
// ============================================================================
// NOT RETAIL. VitaSDK's newlib is built without its C99 printf formats, so its printf family does
// not know the `z`, `t` and `j` length modifiers: "%zu" prints a literal "zu" and does NOT consume
// the size_t argument, so every argument after it is read one slot early. A later "%s" then takes an
// integer as its string, and strlen faults on it -- the stress harness's food census line
// (stress_harness.cpp FoodCensus: "storageLocs=%zu ... %s") ended the first G3 run on the device
// that way (psp2core 2026-12-16: a data abort in strlen under _vfprintf_r). The tree uses %zu in
// about ninety places, as C++11 allows; the fix belongs to the one C library that lacks it.
//
// CMake links the executable with -Wl,--wrap for the printf cores (CMakeLists.txt, the VITA link
// options): every newlib entry point (printf, fprintf, sprintf, snprintf, vsnprintf, asprintf, the
// integer-only i* family ...) reaches one of them, and vfprintf / vfiprintf, which call their core
// inside the same object (where --wrap cannot see the call), are wrapped themselves. Each wrapper
// rewrites the format in a local buffer and calls the real function with the same arguments:
//   z, t   dropped: size_t / ptrdiff_t are int-sized on this ILP32 target (asserted below)
//   j      becomes ll: intmax_t is long long
// A format with none of them is passed through untouched (no copy).
// ============================================================================

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static_assert(sizeof(size_t) == sizeof(unsigned int), "z is dropped: size_t must be int-sized");
static_assert(sizeof(ptrdiff_t) == sizeof(int), "t is dropped: ptrdiff_t must be int-sized");
static_assert(sizeof(intmax_t) == sizeof(long long), "j becomes ll: intmax_t must be long long");

struct _reent;

extern "C" {
int __real__vfprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap);
int __real__svfprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap);
int __real__vfiprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap);
int __real__svfiprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap);
int __real_vfprintf(FILE* fp, const char* fmt, va_list ap);
int __real_vfiprintf(FILE* fp, const char* fmt, va_list ap);
}

namespace {

constexpr size_t kStackFormat = 1024;

// The characters that may sit between '%' and the length modifier: flags, width, precision
// (digits, '*', '.', and '$' for positional arguments).
bool IsSpecPrefix(char c) {
    return c == '-' || c == '+' || c == ' ' || c == '#' || c == '0' || c == '\'' || c == '*' ||
           c == '.' || c == '$' || (c >= '1' && c <= '9');
}

// True when `fmt` has a conversion with a z, t or j length modifier.
bool NeedsRewrite(const char* fmt) {
    for (const char* p = fmt; *p != '\0'; ++p) {
        if (*p != '%') continue;
        ++p;
        if (*p == '%') continue;
        while (*p != '\0' && IsSpecPrefix(*p)) ++p;
        if (*p == 'z' || *p == 't' || *p == 'j') return true;
        if (*p == '\0') return false;
    }
    return false;
}

// Writes the rewritten format to `out` (room for 2 * strlen(fmt) + 1: each j grows by one).
void Rewrite(const char* fmt, char* out) {
    const char* p = fmt;
    while (*p != '\0') {
        if (*p != '%') {
            *out++ = *p++;
            continue;
        }
        *out++ = *p++;   // '%'
        if (*p == '%') {
            *out++ = *p++;
            continue;
        }
        while (*p != '\0' && IsSpecPrefix(*p)) *out++ = *p++;
        if (*p == 'z' || *p == 't') {
            ++p;
        } else if (*p == 'j') {
            *out++ = 'l';
            *out++ = 'l';
            ++p;
        }
    }
    *out = '\0';
}

// Runs `call` with the format fixed up; the heap only for a format over kStackFormat / 2 bytes.
template <class Call>
int WithFormat(const char* fmt, Call call) {
    if (fmt == nullptr || !NeedsRewrite(fmt)) return call(fmt);
    const size_t need = 2 * std::strlen(fmt) + 1;
    char local[kStackFormat];
    char* buf = need <= sizeof(local) ? local : static_cast<char*>(std::malloc(need));
    if (buf == nullptr) return call(fmt);
    Rewrite(fmt, buf);
    const int n = call(static_cast<const char*>(buf));
    if (buf != local) std::free(buf);
    return n;
}

}  // namespace

extern "C" {

int __wrap__vfprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real__vfprintf_r(r, fp, f, ap); });
}

int __wrap__svfprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real__svfprintf_r(r, fp, f, ap); });
}

int __wrap__vfiprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real__vfiprintf_r(r, fp, f, ap); });
}

int __wrap__svfiprintf_r(struct _reent* r, FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real__svfiprintf_r(r, fp, f, ap); });
}

int __wrap_vfprintf(FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real_vfprintf(fp, f, ap); });
}

int __wrap_vfiprintf(FILE* fp, const char* fmt, va_list ap) {
    return WithFormat(fmt, [&](const char* f) { return __real_vfiprintf(fp, f, ap); });
}

}  // extern "C"
