// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for whose recovery copies are whose, when two programs run at the same time.

#include <gtest/gtest.h>

#include <sys/file.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/process_mark.h"
#include "core/recovery_offer.h"
#include "core/recovery_run.h"
#include "core/recovery_store.h"
#include "recovery_file_test_util.h"
#include "recovery_store_test_util.h"

namespace {

int lock_error = 0; // what a disk without locks answers; 0: this one's own answer

} // namespace

extern "C" int flock(int fd, int operation) noexcept {
    if (lock_error != 0) {
        errno = lock_error;
        return -1;
    }
    return static_cast<int>(::syscall(SYS_flock, fd, operation));
}

namespace {

using store_test::names_in;
using store_test::RecoveryStoreTest;
using vermilion::recovery_owner;
using vermilion::RecoveryRun;
using vermilion::RecoveryStore;
using vermilion::scan_recovery;

class RecoveryRunTest : public RecoveryStoreTest {
protected:
    void TearDown() override {
        lock_error = 0;
        RecoveryStoreTest::TearDown();
    }

    // What a program does for one document.
    static std::string copy(RecoveryRun& run, const RecoveryStore& store, const std::string& text) {
        const std::string id = run.new_id();
        run.hold();
        EXPECT_TRUE(store.write(id, recovery_test::untitled_header(0), text).is_ok());
        return id;
    }

    // A program that makes a copy and is killed.
    void kill_one() {
        const RecoveryStore store = light();
        int pipe_ends[2];
        ASSERT_EQ(pipe(pipe_ends), 0);
        const pid_t child = fork();
        if (child == 0) {
            RecoveryRun run(store);
            const std::string id = copy(run, store, "text");
            const auto sent = write(pipe_ends[1], id.data(), id.size());
            while (sent > 0) {
                pause();
            }
            _exit(1);
        }
        std::string id(64, '\0');
        const ssize_t got = read(pipe_ends[0], id.data(), id.size());
        ASSERT_GT(got, 0);
        id.resize(static_cast<std::size_t>(got));
        EXPECT_TRUE(store.in_use(id));
        EXPECT_TRUE(scan_recovery(store).empty());
        kill(child, SIGKILL);
        waitpid(child, nullptr, 0);
        close(pipe_ends[0]);
        close(pipe_ends[1]);
        EXPECT_FALSE(store.in_use(id));
        EXPECT_EQ(scan_recovery(store).size(), 1U);
        EXPECT_EQ(names_in(store.folder()).size(), 2U); // the copy, and the mark it left
        EXPECT_EQ(store.remove_leftovers(), 1U);
        EXPECT_EQ(names_in(store.folder()), store_test::Names{id + ".vrec"});
    }
};

TEST(ProcessMark, OnlyThisProcessHasThisOne) {
    const std::string mark = vermilion::own_process_mark();
    ASSERT_FALSE(mark.empty());
    EXPECT_TRUE(vermilion::process_may_run(mark));
    std::string later = mark;
    later.insert(later.rfind(' '), "1");
    EXPECT_FALSE(vermilion::process_may_run(later));      // a later process with its number
    EXPECT_FALSE(vermilion::process_may_run("x" + mark)); // another start of the system
    EXPECT_FALSE(vermilion::process_may_run(mark.substr(0, mark.find(' ')) + " ../1 1"));
    // A sandbox has numbers of its own: nobody here can tell, so it counts as running, until the
    // system is started anew.
    const std::string other = mark.substr(0, mark.rfind(' ')) + "1 pid:[1]";
    EXPECT_TRUE(vermilion::process_may_run(other));
    EXPECT_FALSE(vermilion::process_may_run("x" + other));
    EXPECT_FALSE(vermilion::process_may_run(""));
    EXPECT_FALSE(vermilion::process_may_run("no mark at all"));
}

TEST_F(RecoveryRunTest, AnIdNamesItsProgram) {
    const RecoveryStore store = light();
    const RecoveryRun one(store);
    const RecoveryRun two(store);
    const std::string id = one.new_id();
    EXPECT_TRUE(vermilion::valid_recovery_id(id)) << id;
    EXPECT_FALSE(recovery_owner(id).empty());
    EXPECT_EQ(recovery_owner(id), recovery_owner(one.new_id()));
    EXPECT_NE(recovery_owner(id), recovery_owner(two.new_id()));
    EXPECT_NE(id, one.new_id());
}

TEST_F(RecoveryRunTest, AnyOtherIdHasNoOwner) {
    for (const char* id : {"", "r", "id-1", "r0123456789ab", "r0123456789az-1", "s0123456789ab-1",
                           "7b1f3c52-0d4e-4c8a-9a63-0f6a0c1d2e3f"}) {
        EXPECT_TRUE(recovery_owner(id).empty()) << id;
    }
    EXPECT_EQ(recovery_owner("r0123456789ab-1"), "r0123456789ab");
}

// The start of a second editor used to offer what the first one was still making.
TEST_F(RecoveryRunTest, TheCopiesOfAProgramThatRunsAreNotOffered) {
    const RecoveryStore store = light();
    auto first = std::make_unique<RecoveryRun>(store);
    const std::string id = copy(*first, store, "text");
    EXPECT_TRUE(store.in_use(id));
    EXPECT_TRUE(scan_recovery(store).empty());
    EXPECT_EQ(store.remove_leftovers(), 0U);
    EXPECT_TRUE(store.in_use(id));
    first.reset();
    EXPECT_FALSE(store.in_use(id));
    ASSERT_EQ(scan_recovery(store).size(), 1U);
    EXPECT_EQ(scan_recovery(store)[0].id, id);
}

TEST_F(RecoveryRunTest, ACopyWithoutAnOwnerIsOffered) {
    const RecoveryStore store = light();
    ASSERT_TRUE(store.write("id-1", recovery_test::untitled_header(0), "text").is_ok());
    EXPECT_FALSE(store.in_use("id-1"));
    EXPECT_EQ(scan_recovery(store).size(), 1U);
}

// However a program ends, the system takes its lock away.
TEST_F(RecoveryRunTest, AProgramThatWasKilledNoLongerHoldsItsCopies) {
    kill_one();
}

// On a disk that knows no locks the mark names the process, which is asked after.
TEST_F(RecoveryRunTest, WithoutLocksTheProcessTellsWhetherItRuns) {
    for (const int error : {ENOLCK, EOPNOTSUPP, ENOSYS, EINVAL}) {
        lock_error = error;
        kill_one();
        const RecoveryStore store = light();
        for (const std::string& id : store.list().value()) {
            EXPECT_TRUE(store.remove(id).is_ok());
        }
    }
}

// Two editors that started after a crash both show the question; the first answer has the copy.
TEST_F(RecoveryRunTest, ACopyIsTakenOverByOneProgramOnly) {
    const RecoveryStore store = light();
    ASSERT_TRUE(store.write("id-1", recovery_test::untitled_header(0), "text").is_ok());
    RecoveryRun one(store);
    RecoveryRun two(store);
    const std::string taken = one.claim("id-1");
    EXPECT_EQ(recovery_owner(taken), recovery_owner(one.new_id()));
    EXPECT_TRUE(two.claim("id-1").empty());
    EXPECT_TRUE(store.in_use(taken));
    EXPECT_TRUE(scan_recovery(store).empty());
    ASSERT_TRUE(store.read(taken).is_ok());
    EXPECT_EQ(store.read(taken).value().text, "text");
}

TEST_F(RecoveryRunTest, TheUnfinishedFileOfAProgramThatRunsStays) {
    const RecoveryStore store = light();
    auto run = std::make_unique<RecoveryRun>(store);
    const std::string id = copy(*run, store, "text");
    const std::string owner(recovery_owner(id));
    const std::string own = store.folder() + "/.vrec-tmp-" + owner + "-Ab3dEf";
    std::ofstream(own) << "half";
    std::ofstream(store.folder() + "/.vrec-tmp-Ab3dEf") << "half";
    EXPECT_EQ(store.remove_leftovers(), 1U);
    EXPECT_EQ(access(own.c_str(), F_OK), 0);
    run.reset();
    EXPECT_EQ(store.remove_leftovers(), 1U);
}

TEST_F(RecoveryRunTest, AProgramWithoutCopiesLeavesNothing) {
    const RecoveryStore store = light();
    { RecoveryRun run(store); }
    EXPECT_EQ(access(store.folder().c_str(), F_OK), -1);
    { copy(*std::make_unique<RecoveryRun>(store), store, "text"); }
    EXPECT_EQ(names_in(store.folder()).size(), 1U);
}

// The folder was deleted while the program ran: the next copy makes it again, and its mark too.
TEST_F(RecoveryRunTest, AMarkThatIsGoneIsMadeAgain) {
    const RecoveryStore store = light();
    RecoveryRun run(store);
    copy(run, store, "text");
    std::filesystem::remove_all(store.folder());
    const std::string id = copy(run, store, "text");
    EXPECT_TRUE(store.in_use(id));
    EXPECT_EQ(store.remove_leftovers(), 0U);
    EXPECT_TRUE(scan_recovery(store).empty());
}

// Programs that start look for leftovers while another one makes its mark.
TEST_F(RecoveryRunTest, ACleaningProgramNeverTakesTheMarkOfARunningOne) {
    const RecoveryStore store = light();
    ASSERT_TRUE(store.write("id-1", recovery_test::untitled_header(0), "text").is_ok());
    std::atomic<bool> stop{false};
    std::thread cleaner([&] {
        while (!stop) {
            store.remove_leftovers();
        }
    });
    int lost = 0;
    for (int i = 0; i < 500; ++i) {
        RecoveryRun run(store);
        run.hold();
        lost += store.in_use(run.new_id()) ? 0 : 1;
    }
    stop = true;
    cleaner.join();
    EXPECT_EQ(lost, 0);
}

} // namespace
