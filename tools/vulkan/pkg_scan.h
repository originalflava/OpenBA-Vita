#pragma once
// ============================================================================
// tools/vulkan/pkg_scan.h -- the retail programs of an install: packages, entries, DXBC containers
// ============================================================================
// NOT RETAIL. vulkan-shader-check's package reader (tools/vulkan/shader_check.cpp, which still keeps
// its own copy in its anonymous namespace), lifted into a header for the Vita shader census
// (tools/vita/shader_audit/shader_audit.cpp) so it reads the user's packages the same way:
// every <game dir>/WinData/*.pkg (the top level only, so parked mods in WinData/_mods_off stay out),
// every entry of each package's directory, the entry's CompressedStream windows (FastLZ level 1,
// 32 KiB; the reader of tools/audio_tail/pkg_sounds.py), then every DXBC container inside the entry.
// A program resource (Material\...\X_vs.crs, X_ps.crs, ...) carries one container per permutation,
// in permutation order, so an entry is a program and its containers are its permutations.
// Header-only: the tools are single-file executables.
// ============================================================================
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace PkgScan {

inline uint32_t ReadU32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

inline uint16_t ReadU16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}

// FastLZ level 1 (the package windows): a literal run of (c + 1) bytes for c < 0x20, else a match of
// (c >> 5) + 2 bytes (7 = extended by the next byte) at distance ((c & 0x1F) << 8) + next + 1.
inline bool FastLz1(const uint8_t* src, size_t n, std::vector<uint8_t>* out, size_t cap) {
    out->clear();
    size_t sp = 0;
    while (sp < n && out->size() < cap) {
        const uint8_t c = src[sp++];
        if (c < 0x20) {
            const size_t count = static_cast<size_t>(c) + 1;
            if (sp + count > n) return false;
            out->insert(out->end(), src + sp, src + sp + count);
            sp += count;
            continue;
        }
        size_t length = c >> 5;
        size_t distance = (static_cast<size_t>(c & 0x1F) << 8) + 1;
        if (length == 7) {
            if (sp >= n) return false;
            length += src[sp++];
        }
        if (sp >= n) return false;
        distance += src[sp++];
        if (distance > out->size()) return false;
        const size_t start = out->size() - distance;
        for (size_t i = 0; i < length + 2; ++i)
            out->push_back((*out)[start + i]);
    }
    return true;
}

// A CompressedStream blob: int32 window count, then per window {uint32 offset, uint16 compressed
// size (0 = stored), uint16 size}, offsets relative to the blob. False when the bytes do not look
// like one (the caller then scans them raw).
inline bool Decompress(const uint8_t* blob, size_t size, std::vector<uint8_t>* out) {
    if (size < 4) return false;
    const uint32_t count = ReadU32(blob);
    if (count == 0 || count > 1000000 || 4 + 8ull * count > size) return false;
    out->clear();
    std::vector<uint8_t> window;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* h = blob + 4 + 8 * i;
        const uint32_t offset = ReadU32(h);
        const uint16_t packed = ReadU16(h + 4);
        const uint16_t plain = ReadU16(h + 6);
        if (packed != 0) {
            if (offset + static_cast<size_t>(packed) > size) return false;
            if (!FastLz1(blob + offset, packed, &window, 0x8000)) return false;
            if (window.size() < plain) return false;
            out->insert(out->end(), window.begin(), window.begin() + plain);
        } else {
            if (offset + static_cast<size_t>(plain) > size) return false;
            out->insert(out->end(), blob + offset, blob + offset + plain);
        }
    }
    return true;
}

struct Entry {
    std::string name;
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct Reader {
    const std::vector<uint8_t>& d;
    size_t p = 0;
    bool ok = true;
    int32_t I32() {
        if (!ok || d.size() - p < 4) {
            ok = false;
            return 0;
        }
        int32_t v;
        std::memcpy(&v, d.data() + p, 4);
        p += 4;
        return v;
    }
    void Skip(size_t n) {
        if (!ok || d.size() - p < n) {
            ok = false;
            return;
        }
        p += n;
    }
    std::string Bytes(size_t n) {
        if (!ok || d.size() - p < n) {
            ok = false;
            return std::string();
        }
        std::string s(reinterpret_cast<const char*>(d.data() + p), n);
        p += n;
        return s;
    }
};

// The package directory (tools/audio_tail/pkg_sounds.py read_pkg): the header word's top bit says a
// mod header precedes the file list (format version, versions, priority, platform, overridable, crc,
// icon, an optional blob, three strings), then per file {name, offset, size}; names are UTF-16 up to
// format 2 and UTF-8 from 3.
// `read(offset, size, out)` fills *out with `size` bytes of the package at `offset`, false when they
// are not all there. The Vita census reads the 132 MB data0.pkg this way, never whole.
using RangeReader = std::function<bool(uint64_t offset, uint32_t size, std::vector<uint8_t>* out)>;

inline bool ReadPackage(const RangeReader& read, std::vector<Entry>* entries, std::string* why) {
    std::vector<uint8_t> word;
    if (!read(0, 4, &word)) {
        *why = "too short";
        return false;
    }
    const uint32_t header = ReadU32(word.data());
    const bool modHeader = (header & 0x80000000u) != 0;
    const uint32_t dirOffset = header & 0x7fffffffu;
    if (!read(dirOffset, 4, &word)) {
        *why = "directory offset past the end";
        return false;
    }
    const uint32_t dirSize = ReadU32(word.data());
    std::vector<uint8_t> packed;
    if (!read(dirOffset + 4ull, dirSize, &packed)) {
        *why = "directory past the end";
        return false;
    }
    std::vector<uint8_t> dir;
    if (!Decompress(packed.data(), packed.size(), &dir)) {
        *why = "directory does not decompress";
        return false;
    }
    Reader r{dir};
    const int32_t files = r.I32();
    int32_t format = 0;
    if (modHeader) {
        format = r.I32();
        r.Skip(16);   // version, user version, priority, platform
        r.Skip(1);    // overridable
        r.Skip(4);    // crc
        const int32_t w = r.I32();
        const int32_t h = r.I32();
        if (w < 0 || h < 0 || w > 4096 || h > 4096) {
            *why = "bad icon size";
            return false;
        }
        r.Skip(4ull * w * h);
        if (format >= 2) r.Skip(static_cast<size_t>(std::max(0, r.I32())));
        for (int i = 0; i < 3; ++i) {
            const int32_t length = r.I32();
            r.Skip(static_cast<size_t>(std::max(0, length)) * (format <= 2 ? 2 : 1));
        }
    }
    if (!r.ok || files < 0) {
        *why = "bad header";
        return false;
    }
    for (int32_t i = 0; i < files && r.ok; ++i) {
        const int32_t length = r.I32();
        if (length < 0 || length > 4096) {
            *why = "bad name length";
            return false;
        }
        Entry e;
        if (format > 2) {
            e.name = r.Bytes(static_cast<size_t>(length));
        } else {
            const std::string wide = r.Bytes(2 * static_cast<size_t>(length));
            for (size_t k = 0; k + 1 < wide.size(); k += 2)
                e.name.push_back(wide[k + 1] == 0 ? wide[k] : '?');
        }
        while (!e.name.empty() && e.name.back() == '\0')
            e.name.pop_back();
        e.offset = static_cast<uint32_t>(r.I32());
        e.size = static_cast<uint32_t>(r.I32());
        entries->push_back(e);
    }
    if (!r.ok) {
        *why = "directory truncated";
        return false;
    }
    return true;
}

// A package already in memory.
inline bool ReadPackage(const std::vector<uint8_t>& data, std::vector<Entry>* entries, std::string* why) {
    const RangeReader read = [&data](uint64_t offset, uint32_t size, std::vector<uint8_t>* out) {
        if (offset + size > data.size()) return false;
        out->assign(data.begin() + static_cast<std::ptrdiff_t>(offset),
                    data.begin() + static_cast<std::ptrdiff_t>(offset + size));
        return true;
    };
    return ReadPackage(read, entries, why);
}

// Every well-formed DXBC container in `bytes`, in order: the magic, version 1 at +20, a total size
// at +24 that fits, a chunk count and chunk table that fit.
inline std::vector<std::pair<size_t, size_t>> FindContainers(const std::vector<uint8_t>& bytes) {
    std::vector<std::pair<size_t, size_t>> found;
    size_t i = 0;
    while (i + 32 <= bytes.size()) {
        if (bytes[i] != 'D' || bytes[i + 1] != 'X' || bytes[i + 2] != 'B' || bytes[i + 3] != 'C') {
            ++i;
            continue;
        }
        const uint32_t version = ReadU32(bytes.data() + i + 20);
        const uint32_t total = ReadU32(bytes.data() + i + 24);
        const uint32_t chunks = ReadU32(bytes.data() + i + 28);
        if (version == 1 && total >= 32 && i + total <= bytes.size() && chunks > 0 && chunks < 64 &&
            32 + 4 * chunks <= total) {
            found.emplace_back(i, total);
            i += total;
        } else {
            ++i;
        }
    }
    return found;
}

}  // namespace PkgScan
