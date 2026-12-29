// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what is done when a signal ends the program. Each one ends in a process of its own.

#include "flow/ending_signals.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <csignal>
#include <cstdio>

namespace {

using vermilion::EndingSignals;

// What the program would do: the last work, and a main loop that goes on.
void run_and_get(int number, bool ignored = false) {
    if (ignored) {
        std::signal(number, SIG_IGN);
    }
    const EndingSignals signals([] { std::fputs("last work\n", stderr); });
    std::raise(number);
    for (int i = 0; i < 100; ++i) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(2000);
    }
    std::fputs("goes on\n", stderr);
    std::_Exit(0);
}

class EndingSignalsDeathTest : public ::testing::TestWithParam<int> {
protected:
    void SetUp() override { GTEST_FLAG_SET(death_test_style, "threadsafe"); }
};

TEST_P(EndingSignalsDeathTest, TheLastWorkIsDoneAndTheSignalEndsTheProgram) {
    EXPECT_EXIT(run_and_get(GetParam()), ::testing::KilledBySignal(GetParam()), "^last work\n$");
}

TEST_P(EndingSignalsDeathTest, OneThatWasIgnoredStaysSo) {
    EXPECT_EXIT(run_and_get(GetParam(), true), ::testing::ExitedWithCode(0), "^goes on\n$");
}

INSTANTIATE_TEST_SUITE_P(Each, EndingSignalsDeathTest, ::testing::Values(SIGTERM, SIGHUP, SIGINT));

TEST(EndingSignalsStuckDeathTest, AMainLoopThatDoesNotAnswerEndsAtTheSecondSignal) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            const EndingSignals signals([] {});
            std::raise(SIGTERM);
            std::fputs("still here\n", stderr);
            std::raise(SIGTERM);
        },
        ::testing::KilledBySignal(SIGTERM), "^still here\n$");
}

TEST(EndingSignalsStuckDeathTest, OrAfterAFewSeconds) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            const EndingSignals signals([] {});
            std::raise(SIGTERM);
            for (;;) {
                g_usleep(G_USEC_PER_SEC);
            }
        },
        ::testing::KilledBySignal(SIGALRM), "");
}

TEST(EndingSignalsTest, WhatWasThereBeforeComesBack) {
    {
        const EndingSignals signals([] {});
    }
    struct sigaction now {};
    ASSERT_EQ(::sigaction(SIGTERM, nullptr, &now), 0);
    EXPECT_EQ(now.sa_handler, SIG_DFL);
}

} // namespace
