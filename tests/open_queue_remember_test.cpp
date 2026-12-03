// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the open queue's mark: which waiting files go on the list of recent files.

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "core/open_queue.h"

namespace {

using vermilion::OpenQueue;
using Next = std::optional<std::string>;

TEST(OpenQueueRemember, APushWithoutAMarkRemembers) {
    OpenQueue queue;
    queue.push({"/a"});
    EXPECT_EQ(queue.next(), Next("/a"));
    EXPECT_TRUE(queue.remember());
}

TEST(OpenQueueRemember, APushCanAskNotToRemember) {
    OpenQueue queue;
    queue.push({"/a", "/b"}, false);
    EXPECT_EQ(queue.next(), Next("/a"));
    EXPECT_FALSE(queue.remember());
    queue.finished();
    EXPECT_EQ(queue.next(), Next("/b"));
    EXPECT_FALSE(queue.remember());
}

TEST(OpenQueueRemember, EachPathKeepsTheMarkItWasPushedWith) {
    OpenQueue queue;
    queue.push({"/a", "/b"}, false);
    queue.push({"/c"}, true);
    queue.push({"/d"}, false);
    const bool expected[] = {false, false, true, false};
    const char* paths[] = {"/a", "/b", "/c", "/d"};
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(queue.next(), Next(paths[i])) << i;
        EXPECT_EQ(queue.remember(), expected[i]) << i;
        queue.finished();
    }
    EXPECT_FALSE(queue.next().has_value());
}

TEST(OpenQueueRemember, AFilePushedWhileOneRunsKeepsItsOwnMark) {
    OpenQueue queue;
    queue.push({"/a"}, false);
    EXPECT_EQ(queue.next(), Next("/a"));
    queue.push({"/b"}, true);
    EXPECT_FALSE(queue.remember());
    queue.finished();
    EXPECT_EQ(queue.next(), Next("/b"));
    EXPECT_TRUE(queue.remember());
}

TEST(OpenQueueRemember, AnIdleQueueRemembersNothing) {
    OpenQueue queue;
    EXPECT_FALSE(queue.remember());
    queue.push({"/a"}, true);
    EXPECT_FALSE(queue.remember());
    EXPECT_EQ(queue.next(), Next("/a"));
    EXPECT_TRUE(queue.remember());
    queue.finished();
    EXPECT_FALSE(queue.remember());
}

TEST(OpenQueueRemember, ClearKeepsTheRunningFilesMark) {
    OpenQueue queue;
    queue.push({"/a", "/b"}, true);
    EXPECT_EQ(queue.next(), Next("/a"));
    queue.clear();
    EXPECT_TRUE(queue.remember());
    queue.push({"/c"}, false);
    queue.finished();
    EXPECT_EQ(queue.next(), Next("/c"));
    EXPECT_FALSE(queue.remember());
}

} // namespace
