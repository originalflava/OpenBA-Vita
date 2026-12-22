// ============================================================================
// tests/unit/ext_clean_list_test.cpp -- ext.clean_list's marks and pass (src/ext/draw_gather/clean_list.h)
// ============================================================================
#include "unit.h"
#include "ext/draw_gather/clean_list.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace {

using Ext::CleanList::DueList;
using Ext::CleanList::Mark;
using Ext::CleanList::MarkLog;

constexpr auto kNoMore = [](auto&&) {};

}  // namespace

UNIT_TEST(ext_clean_list_marks_drain_once_in_order) {
    auto log = std::make_unique<MarkLog>();
    int a = 0;
    int b = 0;
    CHECK(!log->Pending());
    log->Note(&a, 7);
    log->Note(&b, 3);
    CHECK(log->Pending());
    std::vector<Mark> out;
    CHECK(!log->Drain(out));
    CHECK_EQ(out.size(), 2u);
    CHECK(out[0].object == &a && out[0].id == 7);
    CHECK(out[1].object == &b && out[1].id == 3);
    CHECK(!log->Pending());
    out.clear();
    CHECK(!log->Drain(out));
    CHECK(out.empty());
}

UNIT_TEST(ext_clean_list_full_log_says_so_once) {
    auto log = std::make_unique<MarkLog>();
    int a = 0;
    for (int32_t i = 0; i < MarkLog::kCapacity; ++i) log->Note(&a, i);
    std::vector<Mark> out;
    CHECK(!log->Drain(out));   // exactly full: nothing lost
    for (int32_t i = 0; i <= MarkLog::kCapacity; ++i) log->Note(&a, i);
    out.clear();
    CHECK(log->Drain(out));
    CHECK_EQ(static_cast<int32_t>(out.size()), MarkLog::kCapacity);
    CHECK(!log->Drain(out));
}

UNIT_TEST(ext_clean_list_pass_is_ascending_and_unique) {
    DueList due;
    for (const int32_t id : { 9, 2, 5, 2, 9 }) due.Add(id);
    due.Begin();
    CHECK(due.Has(5));
    CHECK(!due.Has(4));
    due.Insert(4);
    due.Insert(4);
    std::vector<int32_t> seen;
    due.Pass(
        [&seen](int32_t id) {
            seen.push_back(id);
            return id == 5;   // still rolling
        },
        kNoMore);
    CHECK(seen == (std::vector<int32_t>{ 2, 4, 5, 9 }));
    CHECK_EQ(due.Waiting(), 1u);
    seen.clear();
    due.Begin();
    due.Pass(
        [&seen](int32_t id) {
            seen.push_back(id);
            return false;
        },
        kNoMore);
    CHECK(seen == (std::vector<int32_t>{ 5 }));
    CHECK_EQ(due.Waiting(), 0u);
}

// A walk over every node reaches a node marked ahead of it, and leaves one behind it to the next frame.
UNIT_TEST(ext_clean_list_marks_made_meanwhile_follow_the_walk) {
    DueList due;
    due.Add(10);
    due.Add(20);
    due.Begin();
    std::vector<int32_t> seen;
    int32_t now = 0;
    due.Pass(
        [&](int32_t id) {
            seen.push_back(id);
            now = id;
            return false;
        },
        [&now](auto&& add) {
            if (now != 10) return;
            add(15);
            add(15);
            add(30);
            add(5);
        });
    CHECK(seen == (std::vector<int32_t>{ 10, 15, 20, 30 }));
    due.Begin();
    CHECK(due.Has(5));
    CHECK(!due.Has(15));
}

UNIT_TEST(ext_clean_list_clear_forgets) {
    DueList due;
    due.Add(1);
    due.Clear();
    due.Begin();
    CHECK(!due.Has(1));
}
