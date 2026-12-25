// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for make_open_request: sorting the arguments.

#include <gtest/gtest.h>

#include <sys/stat.h>

#include <optional>
#include <string>
#include <vector>

#include "core/open_arguments.h"
#include "look_at_all.h"
#include "open_test_dir.h"

namespace {

using open_test::OpenTestDir;
using vermilion::ArgumentFile;
using vermilion::make_open_request;
using vermilion::OpenRequest;
using Strings = std::vector<std::string>;

ArgumentFile arg(const std::string& name, const std::string& path) {
    return ArgumentFile{name, path};
}

// Every argument has been looked at.
OpenRequest request_of(const std::vector<ArgumentFile>& arguments) {
    return make_open_request(arguments, look_at_all(arguments));
}

TEST_F(OpenTestDir, NoArgumentsGiveAnEmptyRequest) {
    OpenRequest request = request_of({});
    EXPECT_TRUE(request.paths.empty());
    EXPECT_TRUE(request.missing.empty());
    EXPECT_TRUE(request.messages.empty());
}

TEST_F(OpenTestDir, FilesKeepTheirOrder) {
    std::string b = make_file("b.txt");
    std::string a = make_file("a.txt");
    OpenRequest request = request_of({arg("b.txt", b), arg("a.txt", a)});
    EXPECT_EQ(request.paths, (Strings{b, a}));
    EXPECT_TRUE(request.missing.empty());
    EXPECT_TRUE(request.messages.empty());
}

TEST_F(OpenTestDir, ThePathOfAFileThatIsGivenTwiceCountsOnce) {
    std::string a = make_file("a.txt");
    std::string b = make_file("b.txt");
    OpenRequest request = request_of({arg("a.txt", a), arg("b.txt", b), arg("./a.txt", a)});
    EXPECT_EQ(request.paths, (Strings{a, b}));
}

TEST_F(OpenTestDir, AMissingNameIsRememberedWithItsPlace) {
    std::string a = make_file("a.txt");
    std::string b = make_file("b.txt");
    std::string fresh = path_of("fresh.txt");
    OpenRequest request = request_of({arg("a.txt", a), arg("fresh.txt", fresh), arg("b.txt", b)});
    EXPECT_EQ(request.paths, (Strings{a, b}));
    ASSERT_EQ(request.missing.size(), 1u);
    EXPECT_EQ(request.missing[0].name, std::string("fresh.txt"));
    EXPECT_EQ(request.missing[0].path, fresh);
    EXPECT_TRUE(request.messages.empty());
}

TEST_F(OpenTestDir, ThePathOfAMissingNameCountsOnce) {
    std::string fresh = path_of("fresh.txt");
    OpenRequest request = request_of({arg("fresh.txt", fresh), arg("./fresh.txt", fresh)});
    ASSERT_EQ(request.missing.size(), 1u);
    EXPECT_EQ(request.missing[0].name, std::string("fresh.txt"));
}

TEST_F(OpenTestDir, AFolderIsRefusedWithItsName) {
    std::string dir = make_dir("src");
    std::string a = make_file("a.txt");
    OpenRequest request = request_of({arg("src", dir), arg("a.txt", a), arg("src/", dir)});
    EXPECT_EQ(request.paths, (Strings{a}));
    EXPECT_EQ(request.messages, (Strings{"src is a directory, not a file"}));
}

TEST_F(OpenTestDir, APipeIsRefusedAsNotRegular) {
    ASSERT_EQ(::mkfifo(path_of("pipe").c_str(), 0600), 0);
    OpenRequest request = request_of({arg("pipe", path_of("pipe"))});
    EXPECT_TRUE(request.paths.empty());
    EXPECT_EQ(request.messages, (Strings{"pipe is not a regular file"}));
}

TEST_F(OpenTestDir, AnArgumentWithoutAPathIsRefusedEachTime) {
    std::string a = make_file("a.txt");
    ArgumentFile web{"https://example.org/a", std::nullopt};
    OpenRequest request = request_of({web, arg("a.txt", a), web});
    EXPECT_EQ(request.paths, (Strings{a}));
    EXPECT_EQ(request.messages, (Strings{vermilion::not_local_message("https://example.org/a"),
                                         vermilion::not_local_message("https://example.org/a")}));
}

TEST_F(OpenTestDir, RefusalsKeepTheArgumentOrder) {
    std::string dir = make_dir("src");
    ASSERT_EQ(::mkfifo(path_of("pipe").c_str(), 0600), 0);
    OpenRequest request = request_of(
        {arg("pipe", path_of("pipe")), ArgumentFile{"x://y", std::nullopt}, arg("src", dir)});
    EXPECT_EQ(request.messages,
              (Strings{"pipe is not a regular file", vermilion::not_local_message("x://y"),
                       "src is a directory, not a file"}));
}

// A share that does not answer (LB-31): its file goes to the opener in its place, which waits for
// it, whatever it is.
TEST_F(OpenTestDir, APathThatHasNotAnsweredIsAmongTheFilesToOpen) {
    const std::string a = make_file("a.txt");
    const std::vector<ArgumentFile> arguments = {arg("dead", "/share/dead"), arg("a.txt", a),
                                                 arg("last", "/share/last")};
    std::vector<std::optional<vermilion::PathLook>> looks = look_at_all(arguments);
    looks[0].reset();
    looks.pop_back();
    const OpenRequest request = make_open_request(arguments, looks);
    EXPECT_EQ(request.paths, (Strings{"/share/dead", a, "/share/last"}));
    EXPECT_TRUE(request.missing.empty());
    EXPECT_TRUE(request.messages.empty());
}

} // namespace
