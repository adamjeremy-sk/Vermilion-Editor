// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the questions about files that do not exist, on a terminal of their own (a pty).

#include <gtest/gtest.h>

#include <fcntl.h>
#include <pty.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <glib.h>

#include "core/result.h"
#include "ui/ask_missing.h"

namespace {

namespace fs = std::filesystem;
using vermilion::ui::ask_about_missing;
using vermilion::ui::AskedLaunch;
using Names = std::vector<std::string>;

struct Asked {
    std::string screen; // everything the terminal shows
    Names arguments;    // without the program's name and the "--"
    bool ends = false;
    bool failed = false;
};

class AskMissingTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_autofree gchar* made = g_dir_make_tmp("vermilion-ask-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        folder_ = made;
        g_setenv("DISPLAY", ":0", TRUE); // it is not opened
    }
    void TearDown() override {
        g_unsetenv("DISPLAY");
        if (!display_.empty()) {
            g_setenv("DISPLAY", display_.c_str(), TRUE);
        }
        std::error_code error;
        fs::remove_all(folder_, error);
    }

    // `vermilion NAMES...` typed in the folder, with `keys` typed at its questions.
    Asked ask(const Names& names, const std::string& keys) const {
        const std::string out = folder_ + "/.arguments";
        int terminal = -1;
        const pid_t child = forkpty(&terminal, nullptr, nullptr, nullptr);
        if (child == 0) {
            alarm(20);
            if (chdir(folder_.c_str()) != 0) {
                _exit(9);
            }
            std::vector<const char*> argv = {"vermilion"};
            for (const std::string& name : names) {
                argv.push_back(name.c_str());
            }
            const AskedLaunch launch =
                ask_about_missing(static_cast<int>(argv.size()), argv.data());
            std::ofstream file(out);
            for (const std::string& argument : launch.arguments) {
                file << argument << '\n';
            }
            file.close();
            _exit((launch.ends ? 1 : 0) + (launch.failed ? 2 : 0));
        }
        EXPECT_EQ(write(terminal, keys.data(), keys.size()), static_cast<ssize_t>(keys.size()));
        Asked asked;
        char buffer[4096];
        ssize_t got = 0;
        while ((got = read(terminal, buffer, sizeof buffer)) > 0) {
            asked.screen.append(buffer, static_cast<std::size_t>(got));
        }
        int status = 0;
        waitpid(child, &status, 0);
        close(terminal);
        EXPECT_TRUE(WIFEXITED(status)) << asked.screen;
        asked.ends = WIFEXITED(status) && (WEXITSTATUS(status) & 1) != 0;
        asked.failed = WIFEXITED(status) && (WEXITSTATUS(status) & 2) != 0;
        std::ifstream file(out);
        for (std::string line; std::getline(file, line);) {
            asked.arguments.push_back(line);
        }
        fs::remove(out);
        return asked;
    }

    bool there(const std::string& name) const { return fs::exists(folder_ + "/" + name); }

    std::string folder_;

private:
    std::string display_ = g_getenv("DISPLAY") != nullptr ? g_getenv("DISPLAY") : "";
};

TEST_F(AskMissingTest, NothingIsAskedAboutFilesThatAreThere) {
    std::ofstream(folder_ + "/a.txt") << "a";
    const Asked asked = ask({"a.txt", "."}, "");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "a.txt", "."}));
    EXPECT_FALSE(asked.ends);
    EXPECT_EQ(asked.screen, "");
}

TEST_F(AskMissingTest, AYesCreatesTheFileAndANoLeavesItOut) {
    std::ofstream(folder_ + "/a.txt") << "a";
    const Asked asked = ask({"new.txt", "a.txt", "no.txt", "enter.txt"}, "y\nwhat\nn\n\n");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--", "new.txt", "a.txt", "enter.txt"}));
    EXPECT_FALSE(asked.ends);
    EXPECT_TRUE(there("new.txt"));
    EXPECT_FALSE(there("no.txt"));
    EXPECT_TRUE(there("enter.txt"));
    EXPECT_NE(asked.screen.find("'new.txt' does not exist. Create it? (Y/n) "), std::string::npos)
        << asked.screen;
}

TEST_F(AskMissingTest, TheCommandEndsWhenNoNameIsLeft) {
    EXPECT_TRUE(ask({"no.txt"}, "n\n").ends);
    EXPECT_TRUE(ask({"no.txt", "no.txt"}, "n\n").ends);    // asked about once
    EXPECT_TRUE(ask({"no.txt", "none.txt"}, "\x04").ends); // Ctrl+D
    EXPECT_FALSE(there("no.txt"));
}

TEST_F(AskMissingTest, AFileThatCannotBeCreatedIsLeftOut) {
    const Asked asked = ask({"nowhere/a.txt"}, "y\n");
    EXPECT_TRUE(asked.ends);
    EXPECT_TRUE(asked.failed);
    EXPECT_FALSE(ask({"no.txt"}, "n\n").failed);
    EXPECT_NE(asked.screen.find("Could not create nowhere/a.txt"), std::string::npos)
        << asked.screen;
}

// "File exists" was the answer to a yes.
TEST_F(AskMissingTest, ALinkWhoseFileIsGoneGetsItsFile) {
    fs::create_symlink("real.txt", folder_ + "/link.txt");
    const Asked asked = ask({"link.txt"}, "y\n");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--", "link.txt"}));
    EXPECT_FALSE(asked.failed) << asked.screen;
    EXPECT_TRUE(fs::is_symlink(folder_ + "/link.txt"));
    EXPECT_TRUE(there("real.txt"));
}

// A plain ssh: the file was created, and then no window could open.
TEST_F(AskMissingTest, WithoutADisplayNothingIsAsked) {
    // GLib reads the folder once, in the child: a Wayland session of this computer is not found.
    const std::string runtime =
        g_getenv("XDG_RUNTIME_DIR") != nullptr ? g_getenv("XDG_RUNTIME_DIR") : "";
    g_setenv("XDG_RUNTIME_DIR", folder_.c_str(), TRUE);
    g_unsetenv("DISPLAY");
    const std::string wayland =
        g_getenv("WAYLAND_DISPLAY") != nullptr ? g_getenv("WAYLAND_DISPLAY") : "";
    g_unsetenv("WAYLAND_DISPLAY");
    const Asked asked = ask({"no.txt"}, "");
    if (!wayland.empty()) {
        g_setenv("WAYLAND_DISPLAY", wayland.c_str(), TRUE);
    }
    g_unsetenv("XDG_RUNTIME_DIR");
    if (!runtime.empty()) {
        g_setenv("XDG_RUNTIME_DIR", runtime.c_str(), TRUE);
    }
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "no.txt"}));
    EXPECT_EQ(asked.screen, "");
    EXPECT_FALSE(there("no.txt"));
}

TEST_F(AskMissingTest, OddNamesGoOnAsTheyAre) {
    const std::string raw = "caf\xE9 \x1B[31m";
    const Asked asked = ask({"--", "-x", raw}, "y\ny\n");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--", "-x", raw}));
    EXPECT_TRUE(there("-x"));
    EXPECT_TRUE(there(raw));
    EXPECT_EQ(asked.screen.find("\x1B["), std::string::npos);
}

// Yes makes the file at the end of the link, so the question names it.
TEST_F(AskMissingTest, ALinkIsAskedAboutWithTheFileThatItLeadsTo) {
    ASSERT_EQ(symlink("made/later.txt", (folder_ + "/link.txt").c_str()), 0);
    ASSERT_EQ(mkdir((folder_ + "/made").c_str(), 0755), 0);
    const Asked asked = ask({"link.txt"}, "y\n");
    EXPECT_NE(asked.screen.find("'link.txt' leads to '"), std::string::npos) << asked.screen;
    EXPECT_NE(asked.screen.find("/made/later.txt', which does not exist. Create it? (Y/n)"),
              std::string::npos)
        << asked.screen;
    EXPECT_TRUE(there("made/later.txt"));
}

TEST_F(AskMissingTest, ALinkAndItsFileAreOneQuestion) {
    ASSERT_EQ(symlink("target.txt", (folder_ + "/link.txt").c_str()), 0);
    const Asked asked = ask({"link.txt", "target.txt"}, "y\n");
    EXPECT_EQ(asked.screen.find("'target.txt' does not exist"), std::string::npos) << asked.screen;
    EXPECT_FALSE(asked.failed);
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--", "link.txt", "target.txt"}));
}

TEST_F(AskMissingTest, ANameOfAWholeTextIsShortened) {
    const std::string text(5000, 'x');
    const Asked asked = ask({text}, "n\n");
    EXPECT_LT(asked.screen.size(), 400u);
}

TEST_F(AskMissingTest, AComparisonIsNotAskedAbout) {
    const Asked asked = ask({"--diff", "no.txt", "none.txt"}, "");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--diff", "no.txt", "none.txt"}));
    EXPECT_EQ(asked.screen, "");
}

// Without a terminal nobody can be asked: the editor says what does not exist.
TEST(AskMissing, WithoutATerminalTheArgumentsStayAsTheyAre) {
    const int before = dup(STDIN_FILENO); // a terminal, when a person runs the tests
    const int nothing = open("/dev/null", O_RDONLY | O_CLOEXEC);
    ASSERT_GE(dup2(nothing, STDIN_FILENO), 0);
    close(nothing);
    const char* argv[] = {"vermilion", "/nowhere/a.txt"};
    EXPECT_EQ(ask_about_missing(2, argv).arguments, (Names{"vermilion", "/nowhere/a.txt"}));
    if (before >= 0) {
        dup2(before, STDIN_FILENO);
        close(before);
    }
}

} // namespace
