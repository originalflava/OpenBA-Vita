// ============================================================================
// src/platform/vita/allocator_vita.cpp -- the PS Vita half of System::MemoryAllocator
// ============================================================================
// The twin of src/platform/posix/allocator_posix.cpp (docs/PORTING_VITA_DESIGN.md Appendix B.4):
// the same entry point, RtSystemAllocatorInstallPlatform(), and the six exported Platform*
// members, over memblocks. A user process has no reserve-then-commit address space (no mmap, no
// PROT_NONE): a memblock is committed memory from its first byte. So:
//
//   VirtualAlloc(MEM_RESERVE)            sceKernelAllocMemBlock(USER_RW), zeroed here: a
//   VirtualAlloc(MEM_RESERVE|MEM_COMMIT) memblock's contents are not documented as zero, and
//                                        retail's never-touched pages read zero
//   VirtualAlloc(MEM_COMMIT)             nothing: the block is committed already, and a range
//                                        that was never decommitted keeps its contents
//   VirtualFree(MEM_DECOMMIT)            memset 0 of the span: the next commit must read zeros,
//                                        as on Windows (and allocator_posix.cpp's MADV_DONTNEED)
//   VirtualFree(MEM_RELEASE)             sceKernelFreeMemBlock of the WHOLE block
//   GetSystemInfo().dwPageSize           4096 (USER_RW blocks are sized in 4 KiB units)
//
// The cost of that model is the reservation itself: a 512 MB range would take more than the
// whole user budget, so the engine asks for 32 MB ranges here (Platform::Memory::AllocatorRangeMB,
// memory_vita.cpp) and the allocator's multi-range growth path, which never runs on desktop, is
// the normal case (tests/unit cover it with small ranges).
//
// THE TABLE: release(addr) carries no size and sceKernelFreeMemBlock wants the block's id, so
// every block is recorded here, base -> SceUID. Fixed, not a container: this file must not
// allocate (the allocator it serves is the heap). Releasing an address the table does not hold
// (null included: Shutdown releases every range's base) does nothing, as VirtualFree fails on it.
//
// A non-null `at` (PlatformAllocate's exact-address hint) cannot be honoured: a memblock's address
// is the kernel's choice. It fails, as VirtualAlloc fails on an address that is not free.
//
// THE LOCK at +0x640 is Platform::MutexInit's in-place recursive pthread_mutex_t
// (src/platform/posix/sync_posix.cpp, built on the Vita too).
// ============================================================================

#include <psp2/kernel/sysmem.h>

#include <pthread.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "system/MemoryAllocator.h"
#include "platform_sync.h"

using rt::system::MemoryAllocator;
using rt::system::RtSysMemPlatform;

extern RtSysMemPlatform g_plat;

namespace {

constexpr uint64_t kPageSize = 4096;   // SCE_KERNEL_MEMBLOCK_TYPE_USER_RW granularity

// ---- the block table ---------------------------------------------------------
struct Block {
    uintptr_t base;
    uint64_t bytes;
    SceUID uid;
};
// 32 MB ranges in a ~365 MB budget, the range table's own blocks and the diagnostics': far fewer.
constexpr int kMaxBlocks = 256;
Block g_blocks[kMaxBlocks];
int g_blockCount = 0;
pthread_mutex_t g_blockLock = PTHREAD_MUTEX_INITIALIZER;

uintptr_t Addr(const void* p) { return reinterpret_cast<uintptr_t>(p); }  // CAST-OK: ptr_int
void* Ptr(uintptr_t a) { return reinterpret_cast<void*>(a); }             // CAST-OK: ptr_int

bool Record(void* p, uint64_t bytes, SceUID uid) {
    pthread_mutex_lock(&g_blockLock);
    if (g_blockCount == kMaxBlocks) {
        pthread_mutex_unlock(&g_blockLock);
        std::fprintf(stderr, "[Memory] allocator_vita: more than %d memblocks\n", kMaxBlocks);
        return false;
    }
    g_blocks[g_blockCount++] = Block{Addr(p), bytes, uid};
    pthread_mutex_unlock(&g_blockLock);
    return true;
}

// Forget `p`'s block; its id, or -1 when the table does not hold it.
SceUID Forget(void* p) {
    SceUID uid = -1;
    pthread_mutex_lock(&g_blockLock);
    for (int i = 0; i < g_blockCount; ++i) {
        if (g_blocks[i].base == Addr(p)) {
            uid = g_blocks[i].uid;
            g_blocks[i] = g_blocks[--g_blockCount];
            break;
        }
    }
    pthread_mutex_unlock(&g_blockLock);
    return uid;
}

uint64_t PageSize() { return kPageSize; }

// [a, a + n) widened to whole pages, as VirtualAlloc / VirtualFree widen it.
void PageSpan(void* a, uint64_t n, uintptr_t* lo, uint64_t* len) {
    const uintptr_t start = Addr(a) & ~static_cast<uintptr_t>(kPageSize - 1);
    const uintptr_t end = (Addr(a) + n + kPageSize - 1) & ~static_cast<uintptr_t>(kPageSize - 1);
    *lo = start;
    *len = end - start;
}

void* Map(void* at, uint64_t n) {
    if (n == 0) return nullptr;    // VirtualAlloc rejects a zero size
    if (at != nullptr) return nullptr;
    const uint64_t bytes = (n + kPageSize - 1) & ~(kPageSize - 1);
    if (bytes > 0xFFFFFFFFull) return nullptr;   // SceSize is 32-bit
    const SceUID uid = sceKernelAllocMemBlock("OpenBA heap", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
                                              static_cast<SceSize>(bytes), nullptr);
    if (uid < 0) {
        std::fprintf(stderr, "[Memory] allocator_vita: sceKernelAllocMemBlock(%llu) failed: 0x%08X\n",
                     static_cast<unsigned long long>(bytes), static_cast<unsigned>(uid));
        return nullptr;
    }
    void* base = nullptr;
    if (sceKernelGetMemBlockBase(uid, &base) < 0 || base == nullptr) {
        sceKernelFreeMemBlock(uid);
        return nullptr;
    }
    std::memset(base, 0, static_cast<size_t>(bytes));
    if (!Record(base, bytes, uid)) {
        sceKernelFreeMemBlock(uid);
        return nullptr;
    }
    return base;
}

void* Reserve(void* a, uint64_t n)       { return Map(a, n); }
void* ReserveCommit(void* a, uint64_t n) { return Map(a, n); }

// The block is committed: nothing to do but return the page-rounded base, as
// VirtualAlloc(MEM_COMMIT) does.
void* Commit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    return Ptr(lo);
}

// The pages stay committed; what retail relies on is that the next commit reads zeros.
void Decommit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    std::memset(Ptr(lo), 0, static_cast<size_t>(len));
}

void Release(void* a) {
    const SceUID uid = Forget(a);
    if (uid >= 0) sceKernelFreeMemBlock(uid);
}

// The ctor's InitializeCriticalSection + 5000 spin, in place in the +0x640 bytes.
void LockInit(Platform::LockStorage* cs) { Platform::MutexInit(cs, Platform::kLockSpinCount); }

const RtSysMemPlatform kVita = {
    &Reserve, &ReserveCommit, &Commit, &Decommit, &Release, &PageSize,
    &LockInit, &Platform::MutexLock, &Platform::MutexUnlock, &Platform::MutexDestroy
};

}  // namespace

// ---------------------------------------------------------------------------
// The six exported Platform* members (allocator_win.cpp has the retail notes).
// ---------------------------------------------------------------------------

// 0x1800c7b30
void MemoryAllocator::PlatformConstruct() { pageSize = 0; }

// 0x1800c7b50 / 0x1800c7c70: `ret` in retail.
void MemoryAllocator::PlatformDestruct() {}
void MemoryAllocator::PlatformShutdown() {}

// 0x1800c7c40
bool MemoryAllocator::PlatformStartup() {
    pageSize = PageSize();
    return true;
}

// 0x1800c7b60: reserve (and commit when asked) the page-rounded size at `at`. Both are one
// committed memblock here.
void* MemoryAllocator::PlatformAllocate(uint64_t bytes, void* at, bool /*commitToo*/) {
    uint64_t page = pageSize;
    uint64_t n = ((bytes - 1 + page) / page) * page;
    return Map(at, n);
}

// 0x1800c7bb0: MEM_RELEASE ignores the size; so does this (the table has the block).
void MemoryAllocator::PlatformFree(void* p, uint64_t /*bytes*/) {
    Release(p);
}

extern "C" void RtSystemAllocatorInstallPlatform() {
    RtSysMemPlatformInstall(&kVita);
}
