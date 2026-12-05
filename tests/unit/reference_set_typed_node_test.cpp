// ============================================================================
// tests/unit/reference_set_typed_node_test.cpp -- the reference table's tree, built by
// rtrefset's ported insert (reference_set.cpp) and read through the typed
// Object::ReferenceSet::Node, as GetPathForReferenceId and the factory dtor read it.
//
// The insert once viewed a node as rtsetavl::Node (a 16-byte element, links from +0x10).
// That is the typed node's layout on x64 only: on ILP32 (the PS Vita) ReferenceEntry is
// 0x0c bytes and the typed links start at +0x0c, so a tree the insert built was walked at
// the wrong words. This test holds on every ABI; on x64 it pins the unchanged behaviour.
// ============================================================================
#include "unit.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "object/External.h"
#include "object/reference_set.h"
#include "system/MemoryAllocator.h"

namespace {

void* SeatAlloc(uint64_t size, int) {
    return std::malloc(static_cast<size_t>(size));
}

void SeatFree(void* p) {
    std::free(p);
}

// The engine allocator is not started in the suite: its instrument seat routes
// MemAlloc / MemFree to the C heap for the test's lifetime.
struct HeapSeat {
    HeapSeat() {
        System::g_memoryAllocatorInstrument.memAlloc = &SeatAlloc;
        System::g_memoryAllocatorInstrument.memFree = &SeatFree;
    }
    ~HeapSeat() {
        System::g_memoryAllocatorInstrument.memAlloc = nullptr;
        System::g_memoryAllocatorInstrument.memFree = nullptr;
    }
};

}  // namespace

UNIT_TEST(reference_set_insert_is_read_through_the_typed_node) {
    HeapSeat seat;
    Object::ReferenceSet set;
    const uint32_t ids[] = { 5u, 1u, 9u, 3u, 7u, 2u, 0x80000001u };
    const char* const paths[] = { "a\\five", "a\\one", "a\\nine", "a\\three", "a\\seven", "a\\two",
                                  "a\\top" };
    const int n = static_cast<int>(sizeof(ids) / sizeof(ids[0]));
    for (int i = 0; i < n; ++i) {
        System::Filename value(paths[i]);
        uint32_t key = ids[i];
        rtrefset::Node* out = nullptr;
        rtrefset::Insert(reinterpret_cast<rtrefset::Set*>(&set), &out, &key, &value);  // CAST-OK: elem_stride
        CHECK(out != nullptr);
    }
    // A repeated id inserts nothing.
    {
        System::Filename value("a\\again");
        uint32_t key = 9u;
        rtrefset::Node* out = nullptr;
        rtrefset::Insert(reinterpret_cast<rtrefset::Set*>(&set), &out, &key, &value);  // CAST-OK: elem_stride
    }
    CHECK_EQ(set.GetCount(), n);

    Object::ReferenceSet::Node* root = set.GetRoot();
    CHECK(root != nullptr);
    CHECK(root->parent == nullptr);
    for (int i = 0; i < n; ++i) {
        Object::ReferenceSet::Node* found = Object::detail::ReferenceFind(root, ids[i]);
        CHECK(found != nullptr);
        if (found == nullptr) continue;
        CHECK_EQ(found->element.id, ids[i]);
        CHECK(std::strcmp(found->element.path._data, paths[i]) == 0);
        // Every child links back to its parent through the typed node.
        if (found->left != nullptr) CHECK(found->left->parent == found);
        if (found->right != nullptr) CHECK(found->right->parent == found);
    }
    CHECK(Object::detail::ReferenceFind(root, 4u) == nullptr);
}
