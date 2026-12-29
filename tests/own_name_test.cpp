// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the names of files that mean something else in each process.

#include <gtest/gtest.h>

#include <fcntl.h>
#include <unistd.h>

#include <string>

#include "core/own_name.h"
#include "open_test_dir.h"

namespace {

using open_test::OpenTestDir;
using vermilion::is_own_name;
using vermilion::look_at_own_name;
using vermilion::OwnName;
using vermilion::PathKind;

std::string name_of(int number) {
    return "/dev/fd/" + std::to_string(number);
}

TEST_F(OpenTestDir, TheNamesOfAProcessAreKnown) {
    for (const char* name : {"/dev/stdin", "/dev/stdout", "/dev/fd/3", "/proc/self/fd/8",
                             "/proc/self/cwd/a.txt", "/proc/thread-self/fd/0"}) {
        EXPECT_TRUE(is_own_name(name)) << name;
    }
    for (const char* name : {"/dev/null", "/proc/1/fd/3", "/home/me/dev/stdin", "/", ""}) {
        EXPECT_FALSE(is_own_name(name)) << name;
    }
    ASSERT_EQ(symlink("/dev/stdin", path_of("in").c_str()), 0);
    ASSERT_EQ(symlink("in", path_of("again").c_str()), 0);
    ASSERT_EQ(symlink("round", path_of("round").c_str()), 0);
    EXPECT_TRUE(is_own_name(path_of("again")));
    EXPECT_FALSE(is_own_name(path_of("round")));
}

TEST_F(OpenTestDir, AFileGetsTheNameThatEverybodyKnows) {
    make_file("a.txt");
    const int file = open(path_of("a.txt").c_str(), O_RDONLY | O_CLOEXEC);
    OwnName name = look_at_own_name(name_of(file));
    EXPECT_EQ(name.kind, PathKind::File);
    EXPECT_EQ(name.path, path_of("a.txt"));
    ASSERT_EQ(unlink(path_of("a.txt").c_str()), 0);
    name = look_at_own_name(name_of(file));
    EXPECT_EQ(name.kind, PathKind::File);
    EXPECT_EQ(name.path, ""); // nobody else can open it
    close(file);
    EXPECT_EQ(look_at_own_name(name_of(file)).kind, PathKind::Missing);
    EXPECT_EQ(look_at_own_name(name_of(file)).path, "");
}

TEST_F(OpenTestDir, APipeAndAFolderHaveNone) {
    int ends[2];
    ASSERT_EQ(pipe(ends), 0);
    EXPECT_EQ(look_at_own_name(name_of(ends[0])).kind, PathKind::Other);
    close(ends[0]);
    close(ends[1]);
    EXPECT_EQ(look_at_own_name("/proc/self/cwd").kind, PathKind::Directory);
    const OwnName made = look_at_own_name("/proc/self/cwd/nothing here");
    EXPECT_EQ(made.kind, PathKind::Missing); // it can be asked about by its real name
    EXPECT_EQ(made.path.find("/proc/"), std::string::npos);
    EXPECT_NE(made.path.find("/nothing here"), std::string::npos);
}

} // namespace
