// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the reopen plan: which of the last tabs' files open, which are skipped, the line.

#include "core/reopen_plan.h"

#include <gtest/gtest.h>

#include <glib.h>

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/last_tabs.h"
#include "core/open_arguments.h"
#include "open_test_dir.h"

namespace {

using open_test::OpenTestDir;
using vermilion::classify_path;
using vermilion::LastTabs;
using vermilion::PathKind;
using vermilion::plan_reopen;
using vermilion::reopen_message;
using vermilion::ReopenPlan;
using Strings = std::vector<std::string>;
using Kinds = std::map<std::string, PathKind>;

LastTabs tabs_of(const Strings& paths, std::size_t active) {
    LastTabs tabs;
    tabs.paths = paths;
    tabs.active = active;
    return tabs;
}

// Plans with a made-up file system: a path not in `kinds` is a regular file.
ReopenPlan plan(const LastTabs& tabs, const Kinds& kinds = {}) {
    return plan_reopen(tabs, [&kinds](const std::string& path) {
        auto found = kinds.find(path);
        return found == kinds.end() ? PathKind::File : found->second;
    });
}

TEST(PlanReopen, EveryRegularFileOpensInOrder) {
    const ReopenPlan result = plan(tabs_of({"/d/a.txt", "/d/b.txt", "/d/c.txt"}, 1));
    EXPECT_EQ(result.paths, (Strings{"/d/a.txt", "/d/b.txt", "/d/c.txt"}));
    EXPECT_TRUE(result.messages.empty());
    EXPECT_EQ(result.active, std::optional<std::string>("/d/b.txt"));
}

TEST(PlanReopen, SkippedFilesAreNamedByTheirFullPath) {
    const ReopenPlan result = plan(tabs_of({"/d/missing.txt", "/d/old", "/d/fifo", "/d/ok.txt"}, 3),
                                   {{"/d/missing.txt", PathKind::Missing},
                                    {"/d/old", PathKind::Directory},
                                    {"/d/fifo", PathKind::Other}});
    EXPECT_EQ(result.paths, (Strings{"/d/ok.txt"}));
    EXPECT_EQ(result.messages,
              (Strings{"/d/missing.txt does not exist", "/d/old is a directory, not a file",
                       "/d/fifo is not a regular file"}));
    EXPECT_EQ(result.active, std::optional<std::string>("/d/ok.txt"));
}

TEST(PlanReopen, ASkippedActiveFileGivesTheFirstThatOpens) {
    const ReopenPlan result =
        plan(tabs_of({"/d/gone.txt", "/d/a.txt", "/d/b.txt", "/d/c.txt"}, 2),
             {{"/d/gone.txt", PathKind::Missing}, {"/d/b.txt", PathKind::Missing}});
    EXPECT_EQ(result.paths, (Strings{"/d/a.txt", "/d/c.txt"}));
    EXPECT_EQ(result.active, std::optional<std::string>("/d/a.txt"));
}

TEST(PlanReopen, NothingThatOpensGivesNoActivePath) {
    const ReopenPlan result =
        plan(tabs_of({"/d/a.txt", "/d/b"}, 1),
             {{"/d/a.txt", PathKind::Missing}, {"/d/b", PathKind::Directory}});
    EXPECT_TRUE(result.paths.empty());
    EXPECT_EQ(result.messages.size(), 2u);
    EXPECT_EQ(result.active, std::nullopt);
}

TEST(PlanReopen, APathMetAgainOpensOnce) {
    ReopenPlan result = plan(tabs_of({"/d/a.txt", "/d/b.txt", "/d/a.txt"}, 2));
    EXPECT_EQ(result.paths, (Strings{"/d/a.txt", "/d/b.txt"}));
    EXPECT_TRUE(result.messages.empty());
    EXPECT_EQ(result.active, std::optional<std::string>("/d/a.txt"));
    result = plan(tabs_of({"/d/a.txt", "/d/b.txt", "/d/a.txt"}, 1));
    EXPECT_EQ(result.active, std::optional<std::string>("/d/b.txt"));
    result = plan(tabs_of({"/d/a.txt", "/d/b.txt", "/d/b.txt"}, 2));
    EXPECT_EQ(result.paths, (Strings{"/d/a.txt", "/d/b.txt"}));
    EXPECT_EQ(result.active, std::optional<std::string>("/d/b.txt"));
}

TEST(PlanReopen, NoTabsPlanNothing) {
    const ReopenPlan result = plan(LastTabs{});
    EXPECT_TRUE(result.paths.empty());
    EXPECT_TRUE(result.messages.empty());
    EXPECT_EQ(result.active, std::nullopt);
    EXPECT_EQ(reopen_message(result), std::string(""));
}

TEST(PlanReopen, ANameThatIsNotUtf8IsShownReadably) {
    const ReopenPlan result =
        plan(tabs_of({"/tmp/caf\xe9.txt"}, 0), {{"/tmp/caf\xe9.txt", PathKind::Missing}});
    ASSERT_EQ(result.messages.size(), 1u);
    EXPECT_EQ(result.messages[0], std::string("/tmp/caf\xef\xbf\xbd.txt does not exist"));
    EXPECT_TRUE(g_utf8_validate(result.messages[0].c_str(), -1, nullptr));
}

TEST(ReopenMessage, TheLineJoinsTheSkippedFiles) {
    ReopenPlan result;
    EXPECT_EQ(reopen_message(result), std::string(""));
    result.messages = {"/d/a.txt does not exist"};
    EXPECT_EQ(reopen_message(result), std::string("Not reopened: /d/a.txt does not exist"));
    result.messages.push_back("/d/old is a directory, not a file");
    EXPECT_EQ(reopen_message(result), std::string("Not reopened: /d/a.txt does not exist; /d/old "
                                                  "is a directory, not a file"));
}

TEST(ReopenMessage, OpenedFilesAreNotNamed) {
    const ReopenPlan result =
        plan(tabs_of({"/d/a.txt", "/d/gone.txt"}, 0), {{"/d/gone.txt", PathKind::Missing}});
    EXPECT_EQ(reopen_message(result), std::string("Not reopened: /d/gone.txt does not exist"));
}

// A real folder, for classify_path.
class ReopenPlanDir : public OpenTestDir {};

TEST_F(ReopenPlanDir, TheProgramsClassifySortsRealFiles) {
    const std::string kept = make_file("kept.txt");
    const std::string folder = make_dir("old");
    const std::string gone = path_of("gone.txt");
    const ReopenPlan result = plan_reopen(tabs_of({gone, kept, folder}, 0), classify_path);
    EXPECT_EQ(result.paths, (Strings{kept}));
    EXPECT_EQ(result.messages,
              (Strings{gone + " does not exist", folder + " is a directory, not a file"}));
    EXPECT_EQ(result.active, std::optional<std::string>(kept));
    EXPECT_EQ(reopen_message(result), "Not reopened: " + gone + " does not exist; " + folder +
                                          " is a directory, not a file");
}

} // namespace
