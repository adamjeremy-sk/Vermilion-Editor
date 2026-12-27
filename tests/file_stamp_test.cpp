// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the one answer to "is this file as it was?", and of what the watch and a close make of
// it.

#include "core/file_stamp.h"

#include <gtest/gtest.h>

#include <cstdint>

#include "core/baseline.h"
#include "core/external_change.h"

namespace {

using vermilion::ChangeAction;
using vermilion::DiskState;
using vermilion::FileLook;
using vermilion::FileMatch;
using vermilion::FileStamp;
using vermilion::FileVersion;

constexpr std::int64_t kTime = 1797033600000000;
constexpr std::int64_t kLater = kTime + 60000000;
constexpr std::uint64_t kHash = 77;

DiskState disk(std::int64_t mtime, std::int64_t changed, std::uint64_t size) {
    return DiskState{true, mtime, size, 0, changed};
}
// Read a minute after the file's last change.
FileStamp known() {
    return vermilion::stamp_of(FileVersion(kTime, kTime, 10), kHash, kLater);
}

TEST(FileMatchTest, TimeSizeAndTheLastChangeOfAnyKind) {
    EXPECT_EQ(match(known(), disk(kTime, kTime, 10)), FileMatch::Same);
    EXPECT_EQ(match(known(), disk(kTime + 1, kTime + 1, 10)), FileMatch::Other);
    EXPECT_EQ(match(known(), disk(kTime, kTime, 11)), FileMatch::Other);
    EXPECT_EQ(match(known(), disk(kTime, kLater, 10)), FileMatch::Unsure) << "its time put back";
    EXPECT_EQ(match(known(), disk(kTime, 0, 10)), FileMatch::Same) << "a system that tells none";
}

// A disk that counts whole seconds gives a second change within one the same times.
TEST(FileMatchTest, AFileReadJustAfterItsChangeIsUnsure) {
    const FileVersion version(kTime, kTime, 10);
    EXPECT_TRUE(vermilion::stamp_of(version, kHash, kTime + 900000).fresh);
    EXPECT_FALSE(vermilion::stamp_of(version, kHash, kTime + 2000001).fresh);
    EXPECT_FALSE(vermilion::stamp_of(version, kHash, kTime - 3600000000).fresh)
        << "the clock of a server that is an hour ahead";
    const FileStamp fresh = vermilion::stamp_of(version, kHash, kTime + 900000);
    EXPECT_EQ(match(fresh, disk(kTime, kTime, 10)), FileMatch::Unsure);
}

TEST(FileMatchTest, TheBytesTellWhereTheTimesCannot) {
    const DiskState put_back = disk(kTime, kLater, 10);
    ASSERT_TRUE(vermilion::needs_hash(known(), put_back, false));
    EXPECT_EQ(decide(known(), put_back, kHash, {}).action, ChangeAction::UpdateStampOnly);
    EXPECT_EQ(decide(known(), put_back, kHash + 1, {}).action, ChangeAction::ReloadSilently);
    EXPECT_EQ(decide(known(), put_back, std::nullopt, {}).action, ChangeAction::Ignore);
    EXPECT_EQ(classify_look(known(), put_back, kHash, false), FileLook::Same);
    EXPECT_EQ(classify_look(known(), put_back, kHash + 1, false), FileLook::Changed);
}

// After a crash there is no hash: what may be another file is taken for one, and a save asks.
TEST(FileMatchTest, ARecoveredDocumentKnowsTheSizeAndTheLastChange) {
    FileStamp recovered = known();
    recovered.time_only = true;
    recovered.hash.reset();
    EXPECT_EQ(match(recovered, disk(kTime, kTime, 10)), FileMatch::Same);
    EXPECT_EQ(match(recovered, disk(kTime, kTime, 11)), FileMatch::Other);
    const DiskState put_back = disk(kTime, kLater, 10);
    EXPECT_FALSE(vermilion::needs_hash(recovered, put_back, false));
    EXPECT_EQ(classify_look(recovered, put_back, std::nullopt, false), FileLook::Changed);
    recovered.changed_us = 0; // an older copy: its size is not known either
    EXPECT_EQ(match(recovered, disk(kTime, kLater, 999)), FileMatch::Same);
}

} // namespace
