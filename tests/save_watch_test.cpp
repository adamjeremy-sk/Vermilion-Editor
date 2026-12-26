// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the count of the saves under way, which the end of the program waits for.

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "core/save_watch.h"

namespace {

using namespace std::chrono_literals;
using vermilion::after_saves;
using vermilion::end_saves;
using vermilion::saves_under_way;
using vermilion::SaveUnderWay;

TEST(SaveWatch, WithoutASaveTheEndWaitsForNothing) {
    EXPECT_FALSE(saves_under_way());
    int done = 0;
    after_saves([&done] { ++done; });
    EXPECT_TRUE(end_saves(0ms));
    EXPECT_EQ(done, 1);
    EXPECT_TRUE(end_saves(0ms));
    EXPECT_EQ(done, 1);
}

TEST(SaveWatch, TheEndWaitsForTheSaveAndThenDoesTheWork) {
    auto save = std::make_unique<SaveUnderWay>();
    EXPECT_TRUE(saves_under_way());
    bool ended = false;
    bool after = false;
    after_saves([&] { after = ended; });
    std::thread worker([&] {
        std::this_thread::sleep_for(50ms);
        ended = true;
        save->written();
        save.reset();
    });
    EXPECT_TRUE(end_saves(10s));
    worker.join();
    EXPECT_TRUE(after);
}

// A share that never answers: what was to be deleted after the save stays until it has ended.
TEST(SaveWatch, ASaveThatDoesNotEndHoldsTheWorkBack) {
    int done = 0;
    {
        SaveUnderWay save;
        SaveUnderWay another;
        after_saves([&done] { ++done; });
        EXPECT_FALSE(end_saves(20ms));
        EXPECT_EQ(done, 0);
        save.written();
        another.written();
    }
    EXPECT_TRUE(end_saves(0ms));
    EXPECT_EQ(done, 1);
}

// Two saves that end in the same moment: one of them does the work.
TEST(SaveWatch, TheLastOfTwoDoesTheWork) {
    std::atomic<int> done{0};
    constexpr int kRounds = 3000;
    for (int i = 0; i < kRounds; ++i) {
        auto one = std::make_unique<SaveUnderWay>();
        auto two = std::make_unique<SaveUnderWay>();
        after_saves([&done] { ++done; });
        one->written();
        two->written();
        std::thread first([&one] { one.reset(); });
        std::thread second([&two] { two.reset(); });
        first.join();
        second.join();
    }
    EXPECT_EQ(done, kRounds);
}

// The file does not hold the text, so the recovery copy is all there is: a save that failed, or one
// whose window went before its first byte. Nobody has to say so.
TEST(SaveWatch, ASaveThatHasNotWrittenDropsTheWork) {
    int done = 0;
    {
        const SaveUnderWay save;
        after_saves([&done] { ++done; });
    }
    EXPECT_TRUE(end_saves(0ms));
    EXPECT_EQ(done, 0);
    {
        SaveUnderWay next;
        after_saves([&done] { ++done; });
        next.written();
    }
    EXPECT_EQ(done, 1);
}

} // namespace
