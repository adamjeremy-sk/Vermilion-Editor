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
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glib.h>

#include "core/result.h"
#include "ui/ask_missing.h"
#include "ui/own_names.h"

namespace {

namespace fs = std::filesystem;
using vermilion::ui::ask_about_missing;
using vermilion::ui::AskedLaunch;
using vermilion::ui::without_own_names;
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
    }
    void TearDown() override {
        std::error_code error;
        fs::remove_all(folder_, error);
    }

    // `vermilion NAMES...` typed in the folder, with `keys` typed at its questions, once
    // `meanwhile` has been done at the first one, when it is given.
    Asked ask(const Names& names, const std::string& keys,
              const std::function<void()>& meanwhile = nullptr) const {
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
            const AskedLaunch launch = ask_about_missing(static_cast<int>(argv.size()), argv.data(),
                                                         [this] { return shows_; });
            std::ofstream file(out);
            for (const std::string& argument : launch.arguments) {
                file << argument << '\n';
            }
            file.close();
            _exit((launch.ends ? 1 : 0) + (launch.failed ? 2 : 0));
        }
        Asked asked;
        char buffer[4096];
        ssize_t got = 0;
        while (meanwhile && asked.screen.find("(Y/n)") == std::string::npos &&
               (got = read(terminal, buffer, sizeof buffer)) > 0) {
            asked.screen.append(buffer, static_cast<std::size_t>(got));
        }
        if (meanwhile) {
            meanwhile();
        }
        EXPECT_EQ(write(terminal, keys.data(), keys.size()), static_cast<ssize_t>(keys.size()));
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
    bool shows_ = true; // a window can come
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
TEST_F(AskMissingTest, WhereNoWindowCanComeNothingIsAsked) {
    shows_ = false;
    const Asked asked = ask({"no.txt"}, "");
    EXPECT_NE(asked.screen.find("cannot open a window: no display answers."), std::string::npos)
        << asked.screen;
    EXPECT_TRUE(asked.ends);
    EXPECT_TRUE(asked.failed);
    EXPECT_FALSE(there("no.txt"));
}

// The DISPLAY of a session that has ended (SYSTEM-9). In a process of its own: GTK starts once.
TEST_F(AskMissingTest, ADisplayThatDoesNotAnswerShowsNoWindow) {
    const pid_t child = fork();
    if (child == 0) {
        alarm(20);
        g_setenv("DISPLAY", ":987", TRUE);
        g_unsetenv("WAYLAND_DISPLAY");
        g_setenv("XDG_RUNTIME_DIR", folder_.c_str(), TRUE);
        g_setenv("DBUS_SESSION_BUS_ADDRESS", ("unix:path=" + folder_ + "/none").c_str(), TRUE);
        _exit(vermilion::ui::can_show_window("io.github.adamjeremy_sk.Nobody") ? 1 : 0);
    }
    int status = -1;
    waitpid(child, &status, 0);
    EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0) << status;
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

// The question is about one file, and yes makes no other.
TEST_F(AskMissingTest, ALinkThatComesWithTheQuestionOpenMakesNothing) {
    const std::string far = folder_ + "/far";
    ASSERT_EQ(mkdir(far.c_str(), 0755), 0);
    const Asked appeared = ask({"new.txt"}, "y\n",
                               [&] { fs::create_symlink(far + "/unnamed", folder_ + "/new.txt"); });
    EXPECT_TRUE(appeared.failed);
    EXPECT_TRUE(appeared.ends);
    EXPECT_FALSE(there("far/unnamed"));
    fs::create_symlink(far + "/agreed", folder_ + "/swap.txt");
    const Asked changed = ask({"swap.txt"}, "y\n", [&] {
        fs::remove(folder_ + "/swap.txt");
        fs::create_symlink(far + "/other", folder_ + "/swap.txt");
    });
    EXPECT_TRUE(changed.failed);
    EXPECT_NE(changed.screen.find("Could not create swap.txt"), std::string::npos)
        << changed.screen;
    EXPECT_FALSE(there("far/agreed"));
    EXPECT_FALSE(there("far/other"));
}

TEST_F(AskMissingTest, AFileThatComesWithTheQuestionOpenIsTheOne) {
    const Asked asked =
        ask({"new.txt"}, "y\n", [&] { std::ofstream(folder_ + "/new.txt") << "a"; });
    EXPECT_FALSE(asked.failed);
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "--", "new.txt"}));
    EXPECT_EQ(fs::file_size(folder_ + "/new.txt"), 1u);
}

// A file "notes" was made for it, which then did not open.
TEST_F(AskMissingTest, TheNameOfAFolderIsNotAskedAbout) {
    const Asked asked = ask({"notes/"}, "");
    EXPECT_EQ(asked.screen, "");
    EXPECT_EQ(asked.arguments, (Names{"vermilion", "notes/"}));
    EXPECT_FALSE(there("notes"));
    EXPECT_EQ(ask({"notes/", "a.txt"}, "y\n").arguments,
              (Names{"vermilion", "--", "notes/", "a.txt"}));
    EXPECT_FALSE(there("notes"));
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

// Names that only this process understands: the editor that runs would open its own.
TEST_F(AskMissingTest, TheFilesOfThisProcessGetTheNamesOfEverybody) {
    const std::string file = folder_ + "/a.txt";
    std::ofstream(file) << "a";
    const int number = open(file.c_str(), O_RDONLY | O_CLOEXEC);
    const std::string name = "/dev/fd/" + std::to_string(number);
    const std::string address = "file://" + name;
    int ends[2];
    ASSERT_EQ(pipe(ends), 0);
    const std::string tube = "/proc/self/fd/" + std::to_string(ends[0]);
    const auto settled = [](const Names& names) {
        std::vector<const char*> argv;
        for (const std::string& one : names) {
            argv.push_back(one.c_str());
        }
        return without_own_names(static_cast<int>(argv.size()), argv.data());
    };
    EXPECT_EQ(settled({"vermilion", "b.txt"}).arguments, (Names{"vermilion", "b.txt"}));
    AskedLaunch launch = settled({"vermilion", "-x", name, address});
    EXPECT_EQ(launch.arguments, (Names{"vermilion", "--", "-x", file, file}));
    EXPECT_FALSE(launch.ends);
    testing::internal::CaptureStderr();
    launch = settled({"vermilion", tube, "b.txt"});
    EXPECT_EQ(testing::internal::GetCapturedStderr(), tube + " is not a regular file\n");
    EXPECT_EQ(launch.arguments, (Names{"vermilion", "--", "b.txt"}));
    EXPECT_FALSE(launch.ends);
    EXPECT_TRUE(settled({"vermilion", tube}).ends);
    launch = settled({"vermilion", name, "--diff", "b.txt"});
    EXPECT_EQ(launch.arguments, (Names{"vermilion", "--diff", "--", file, "b.txt"}));
    EXPECT_FALSE(launch.ends);
    EXPECT_TRUE(settled({"vermilion", "--diff", name, tube}).ends);
    close(number);
    close(ends[0]);
    close(ends[1]);
}

// Without a terminal nobody can be asked: the editor says what does not exist.
TEST(AskMissing, WithoutATerminalTheArgumentsStayAsTheyAre) {
    const int before = dup(STDIN_FILENO); // a terminal, when a person runs the tests
    const int nothing = open("/dev/null", O_RDONLY | O_CLOEXEC);
    ASSERT_GE(dup2(nothing, STDIN_FILENO), 0);
    close(nothing);
    const char* argv[] = {"vermilion", "/nowhere/a.txt"};
    EXPECT_EQ(ask_about_missing(2, argv, [] { return true; }).arguments,
              (Names{"vermilion", "/nowhere/a.txt"}));
    if (before >= 0) {
        dup2(before, STDIN_FILENO);
        close(before);
    }
}

} // namespace
