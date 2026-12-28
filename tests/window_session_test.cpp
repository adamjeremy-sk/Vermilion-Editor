// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests the order of a start and a quit with the real opener and real files, and a window that only
// writes down what it is told: no display.

#include "flow/window_session.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "core/editor_program.h"
#include "core/last_tabs.h"
#include "core/open_arguments.h"
#include "core/settings_file.h"
#include "flow/file_opener.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::FileOpener;
using vermilion::LastTabs;
using vermilion::ScanResult;
using vermilion::SettingsFile;
using vermilion::StartChoice;
using vermilion::WindowSession;

class WindowSessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> folder(
            g_dir_make_tmp("vermilion-session-XXXXXX", nullptr), &g_free);
        ASSERT_TRUE(folder);
        root_ = folder.get();
        opener_ = std::make_unique<FileOpener>(
            FileOpener::Callbacks{
                [](const std::string&) {},
                [](const std::string&, const std::string&) {},
                [this](const std::string& path) {
                    const vermilion::DocumentRecord* open = list_.find_by_path(path);
                    if (open != nullptr) {
                        list_.set_active(open->id);
                    }
                    return open != nullptr;
                },
                [this](const std::string& path, const std::string& title, const ScanResult& scan,
                       bool remember) {
                    remembered_ += remember ? 1 : 0;
                    session_->before_file_opens();
                    const std::optional<DocumentId> front = list_.active();
                    const bool row = opener_->long_row();
                    const bool behind = (row || opener_->late() != nullptr) && front;
                    if (behind && row) {
                        session_->opens_behind();
                    }
                    const DocumentId id = list_.add_file(path, title, scan.format, false);
                    if (behind) {
                        list_.set_active(*front);
                    }
                    opened(title);
                    pages_[id] = WindowSession::Page{loading_, 1};
                    did_.push_back("open " + title);
                },
                [this] {
                    session_->on_opener_idle();
                    ++idle_;
                },
                {},
                [this](const std::string& path) { return list_.find_by_path(path) != nullptr; },
                [this] { session_->before_next_file(); }},
            FileOpener::Asker());
        make_session();
    }

    void TearDown() override {
        session_.reset();
        opener_.reset();
        std::error_code error;
        fs::remove_all(root_, error);
    }

    void make_session() {
        session_ = std::make_unique<WindowSession>(
            list_, *opener_, state_path(),
            WindowSession::Callbacks{
                [this] { did_.emplace_back("ask"); },
                [this](const std::string& text) { did_.push_back("say " + text); },
                [this](DocumentId id) -> std::optional<WindowSession::Page> {
                    const auto page = pages_.find(id);
                    return page != pages_.end() ? std::optional<WindowSession::Page>(page->second)
                                                : std::nullopt;
                },
                [this](DocumentId id) {
                    did_.push_back("close " + list_.find(id)->title);
                    pages_.erase(id);
                    list_.close(id);
                },
                [this](DocumentId id) {
                    did_.push_back("show " + list_.find(id)->title);
                    list_.set_active(id);
                },
                [this](DocumentId id) {
                    did_.push_back("select " + list_.find(id)->title);
                    list_.set_active(id);
                }});
    }

    std::string state_path() const { return root_ + "/state.ini"; }

    std::string file(const std::string& name) const {
        std::ofstream(root_ + "/" + name) << "text\n";
        return root_ + "/" + name;
    }

    DocumentId blank() {
        const DocumentId id = list_.add_untitled();
        pages_[id] = WindowSession::Page{};
        session_->set_blank(id);
        return id;
    }

    // The tabs that the last quit kept.
    void keep(const std::vector<std::string>& paths, std::size_t active) const {
        DocumentList before;
        std::vector<DocumentId> order;
        for (const std::string& path : paths) {
            order.push_back(before.add_file(path, "x", vermilion::TextFormat{}, false));
        }
        SettingsFile state(state_path());
        vermilion::store_last_tabs(vermilion::collect_last_tabs(order, order.at(active), before),
                                   state, vermilion::program().group.c_str());
        ASSERT_TRUE(state.save().is_ok());
    }

    std::vector<std::string> kept() const {
        SettingsFile state(state_path());
        state.load();
        const vermilion::ReopenPlan plan = vermilion::plan_reopen(
            vermilion::load_last_tabs(state, vermilion::program().group.c_str()));
        std::vector<std::string> names;
        for (const std::string& path : plan.paths) {
            names.push_back(fs::path(path).filename().string() +
                            (plan.active == path ? " active" : ""));
        }
        return names;
    }

    bool wait_idle(int times) const {
        const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
        while (idle_ < times && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        settle();
        return idle_ >= times;
    }
    static void settle() {
        const gint64 end = g_get_monotonic_time() + 50 * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    }

    using Did = std::vector<std::string>;
    std::string root_;
    DocumentList list_;
    std::map<DocumentId, WindowSession::Page> pages_;
    Did did_;
    int idle_ = 0;
    bool loading_ = false;
    int remembered_ = 0; // files for the recent list
    std::function<void(const std::string&)> opened = [](const std::string&) {};
    std::unique_ptr<FileOpener> opener_;
    std::unique_ptr<WindowSession> session_; // after opener_, which it uses
};

TEST_F(WindowSessionTest, TheRecoveryQuestionComesBeforeTheTabsOfTheLastQuit) {
    keep({file("a.txt"), file("b.txt"), file("c.txt")}, 1);
    const std::string title = list_.find(blank())->title;
    session_->start(true, StartChoice::ReopenTabs);
    settle();
    EXPECT_EQ(did_, Did{"ask"}); // nothing opens while the question is there
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_, (Did{"ask", "close " + title, "open a.txt", "open b.txt", "open c.txt",
                         "show b.txt"}));
    session_->start(true, StartChoice::ReopenTabs);
    session_->recovery_ended();
    settle();
    EXPECT_EQ(did_.size(), 6U); // once
}

TEST_F(WindowSessionTest, NoTabsReopenUnlessSettingsAndThePlainStartSaySo) {
    keep({file("a.txt")}, 0);
    session_->start(true, StartChoice::BlankPage);
    session_->recovery_ended();
    settle();
    EXPECT_EQ(did_, Did{"ask"});
    make_session();
    session_->start(false, StartChoice::ReopenTabs);
    session_->recovery_ended();
    settle();
    EXPECT_EQ(did_, (Did{"ask", "ask"}));
}

TEST_F(WindowSessionTest, ATouchedBlankPageStays) {
    const DocumentId id = blank();
    pages_[id].characters = 3;
    list_.set_modified(id, true);
    session_->open_command_line({file("a.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_, Did{"open a.txt"});
    EXPECT_NE(list_.find(id), nullptr);
}

TEST_F(WindowSessionTest, WhatWasRefusedIsSaidWhenTheFilesHaveLoaded) {
    loading_ = true;
    session_->open_command_line({file("a.txt")}, {"one", "two"}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_, Did{"open a.txt"});
    pages_.begin()->second.loading = false;
    session_->show_pending_messages(); // as after every change of the tabs
    session_->show_pending_messages();
    settle();
    EXPECT_EQ(did_, (Did{"open a.txt", "say one; two"}));
    session_->open_command_line({}, {"three"}, true);
    EXPECT_EQ(did_.back(), "say three"); // no file to wait for
}

TEST_F(WindowSessionTest, ATabWhoseFileIsGoneIsNamedAndAnotherIsShown) {
    keep({file("a.txt"), root_ + "/gone.txt"}, 1);
    session_->start(true, StartChoice::ReopenTabs);
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    ASSERT_EQ(did_.size(), 4U);
    EXPECT_EQ(did_[1], "open a.txt");
    EXPECT_EQ(did_[2], "show a.txt");
    EXPECT_NE(did_[3].find("gone.txt"), std::string::npos);
}

TEST_F(WindowSessionTest, AQuitKeepsTheTabsAsTheyWereBeforeItsQuestions) {
    session_->open_command_line({file("a.txt"), file("b.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    ASSERT_TRUE(list_.set_active(list_.records()[0].id));
    const WindowSession::QuitTabs quit = session_->tabs_at_quit();
    list_.set_active(list_.records()[1].id); // the question about b.txt selects it
    session_->remember_tabs(quit);
    EXPECT_EQ(kept(), (std::vector<std::string>{"a.txt active", "b.txt"}));
}

TEST_F(WindowSessionTest, AQuitBeforeTheTabsReopenedForgetsNone) {
    keep({file("a.txt"), file("b.txt")}, 0);
    session_->start(true, StartChoice::ReopenTabs); // the recovery question is still open
    session_->remember_tabs(session_->tabs_at_quit());
    EXPECT_EQ(kept(), (std::vector<std::string>{"a.txt active", "b.txt"}));
}

// Every file but the first belongs to a long row.
TEST_F(WindowSessionTest, TheLastFileOfALongRowComesToTheFrontAtItsEnd) {
    opener_->make_rows_long();
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt"), file("d.txt")}, {},
                                true);
    ASSERT_TRUE(wait_idle(1));
    ASSERT_EQ(list_.records().size(), 4U);
    EXPECT_EQ(did_.back(), "select d.txt");
    EXPECT_EQ(list_.find(*list_.active())->title, "d.txt");
}

TEST_F(WindowSessionTest, ALongRowLeavesTheTabWhereThePersonHasTyped) {
    opener_->make_rows_long();
    std::string typed_in;
    opened = [this, &typed_in](const std::string& title) {
        if (title == "c.txt") { // the third file has gone behind; the person types in front
            typed_in = list_.find(*list_.active())->title;
            list_.set_modified(*list_.active(), true);
        }
    };
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt"), file("d.txt")}, {},
                                true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_.back(), "open d.txt");
    EXPECT_NE(typed_in, "c.txt");
    EXPECT_EQ(list_.find(*list_.active())->title, typed_in);
}

// Each file of a short row came to the front, and took the letter that was on its way.
TEST_F(WindowSessionTest, WhoeverTypesInAShortRowStaysWhereTheyType) {
    const DocumentId mine = list_.add_file(file("mine.txt"), "mine.txt", {}, false);
    pages_[mine] = WindowSession::Page{};
    session_->typed();
    session_->open_command_line({file("a.txt"), file("b.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_, (std::vector<std::string>{"open a.txt", "open b.txt"}));
    EXPECT_EQ(list_.active(), std::optional<DocumentId>(mine));
    session_->open_command_line({}, {"said"}, true);
    opened = [this](const std::string& title) {
        if (title == "c.txt") {
            session_->typed(); // in c.txt, which has just come
        }
    };
    g_usleep(static_cast<gulong>(WindowSession::kTypingUs));
    session_->open_command_line({file("c.txt"), file("d.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(list_.find(*list_.active())->title, "c.txt");
}

TEST_F(WindowSessionTest, AFileThatHasATabDoesNotComeToTheFrontWhileSomebodyTypes) {
    const std::string there = file("a.txt");
    pages_[list_.add_file(there, "a.txt", {}, false)] = WindowSession::Page{};
    const DocumentId mine = list_.add_file(file("mine.txt"), "mine.txt", {}, false);
    pages_[mine] = WindowSession::Page{};
    session_->typed();
    session_->open_command_line({there}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.active(), std::optional<DocumentId>(mine));
    g_usleep(static_cast<gulong>(WindowSession::kTypingUs));
    session_->open_command_line({there}, {}, true);
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(list_.find(*list_.active())->title, "a.txt");
}

// A letter, and then File > Open while the others still come.
TEST_F(WindowSessionTest, WhatThePersonChoosesAfterTypingComesToTheFront) {
    for (const bool has_tab : {false, true}) {
        const DocumentId mine = list_.add_file(file("mine.txt"), "mine.txt", {}, false);
        pages_[mine] = WindowSession::Page{};
        const std::string chosen = file(has_tab ? "there.txt" : "chosen.txt");
        if (has_tab) {
            pages_[list_.add_file(chosen, "there.txt", {}, false)] = WindowSession::Page{};
            list_.set_active(mine);
        }
        opened = [&](const std::string& title) {
            if (title == "a.txt" || title == "c.txt") {
                session_->typed();
                list_.set_modified(*list_.active(), true);
                session_->chosen();
                opener_->open_chosen({chosen});
            }
        };
        session_->open_command_line({file(has_tab ? "c.txt" : "a.txt"), file("b.txt")}, {}, true);
        ASSERT_TRUE(wait_idle(has_tab ? 2 : 1));
        EXPECT_EQ(list_.find(*list_.active())->path, chosen);
    }
}

TEST_F(WindowSessionTest, AChosenFileThatDoesNotOpenBringsNoOtherToTheFront) {
    opener_->make_rows_long();
    const DocumentId mine = list_.add_file(file("mine.txt"), "mine.txt", {}, false);
    pages_[mine] = WindowSession::Page{};
    opened = [&](const std::string& title) {
        if (title == "a.txt") {
            list_.set_active(mine);
            session_->typed();
            list_.set_modified(mine, true);
            session_->chosen();
            opener_->open_chosen({root_ + "/gone.txt"});
        }
    };
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.active(), std::optional<DocumentId>(mine));
}

TEST_F(WindowSessionTest, WhatIsChosenWhileTheLastTabsComeBackStaysInFront) {
    keep({file("p.txt"), file("q.txt")}, 0);
    blank();
    const std::string chosen = file("chosen.txt");
    opened = [&](const std::string& title) {
        if (title == "p.txt") {
            session_->chosen();
            opener_->open_chosen({chosen});
        }
    };
    session_->start(true, StartChoice::ReopenTabs);
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.find(*list_.active())->path, chosen);
}

TEST_F(WindowSessionTest, TheLastTabsStayBehindWhoeverHasBegunToType) {
    keep({file("a.txt"), file("b.txt")}, 1);
    const DocumentId mine = blank();
    session_->start(true, StartChoice::ReopenTabs);
    list_.set_modified(mine, true);
    session_->typed();
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.records().size(), 3U);
    EXPECT_EQ(list_.active(), std::optional<DocumentId>(mine));
}

TEST_F(WindowSessionTest, ALongRowLeavesATabThatThePersonHasChosen) {
    opener_->make_rows_long();
    opened = [this](const std::string& title) {
        if (title == "c.txt") {
            list_.add_untitled(); // Ctrl+N
        }
    };
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt"), file("d.txt")}, {},
                                true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(did_.back(), "open d.txt");
    EXPECT_EQ(list_.find(*list_.active())->title, "Untitled 1");
}

// A file whose share does not answer yet: the opener goes past it after a moment.
class SlowSessionTest : public WindowSessionTest {
protected:
    void SetUp() override {
        WindowSessionTest::SetUp();
        opener_->set_waits(20, 60000);
        opener_->set_looker([go = go_](const std::string& path) {
            while (path.find("slow") != std::string::npos && !*go) {
                g_usleep(500);
            }
            return vermilion::look_at_path(path);
        });
    }
    void TearDown() override {
        *go_ = true;
        WindowSessionTest::TearDown();
    }
    void reopen(std::size_t active) {
        keep({file("a.txt"), file("slow.txt"), file("c.txt")}, active);
        session_->start(true, StartChoice::ReopenTabs);
        session_->recovery_ended();
        ASSERT_TRUE(wait_idle(1));
    }
    std::shared_ptr<std::atomic<bool>> go_ = std::make_shared<std::atomic<bool>>(false);
};

TEST_F(SlowSessionTest, ATabThatHasNotComeIsKeptAtAQuit) {
    reopen(1);
    session_->remember_tabs(session_->tabs_at_quit());
    EXPECT_EQ(kept(), (std::vector<std::string>{"a.txt", "slow.txt active", "c.txt"}));
}

TEST_F(SlowSessionTest, ATabThatComesWhileTheQuitAsksIsKept) {
    reopen(0);
    const WindowSession::QuitTabs quit = session_->tabs_at_quit();
    *go_ = true;
    ASSERT_TRUE(wait_idle(2));
    session_->remember_tabs(quit);
    std::vector<std::string> names = kept();
    EXPECT_EQ(names.size(), 3U);
    EXPECT_NE(std::find(names.begin(), names.end(), "slow.txt"), names.end());
}

TEST_F(SlowSessionTest, TheActiveTabComesToTheFrontAlsoWhenItIsLate) {
    reopen(1);
    ASSERT_FALSE(did_.empty());
    EXPECT_EQ(did_.back(), "show a.txt");
    *go_ = true;
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(did_.back(), "show slow.txt");
}

TEST_F(SlowSessionTest, WhatWasSaidIsNotSaidAgainForALateTab) {
    keep({file("a.txt"), file("slow.txt"), root_ + "/gone.txt"}, 0);
    session_->start(true, StartChoice::ReopenTabs);
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    const Did before = did_;
    EXPECT_NE(before.back().find("gone.txt"), std::string::npos);
    *go_ = true;
    ASSERT_TRUE(wait_idle(2));
    ASSERT_EQ(did_.size(), before.size() + 1);
    EXPECT_EQ(did_.back(), "open slow.txt");
}

TEST_F(SlowSessionTest, TheBlankPageWaitsForAFileThatIsLate) {
    const std::string title = list_.find(blank())->title;
    session_->open_command_line({file("slow.txt"), root_ + "/gone.txt"}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_TRUE(did_.empty());
    *go_ = true;
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(did_, (Did{"close " + title, "open slow.txt"}));
}

TEST_F(WindowSessionTest, ABlankPageOfThePersonStaysForAFileOpenedLater) {
    session_->open_command_line({root_ + "/gone.txt"}, {}, true);
    ASSERT_TRUE(wait_idle(1));
    blank();
    opener_->open_paths({file("a.txt")}); // File > Open, long after the start
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(did_, Did{"open a.txt"});
}

TEST_F(WindowSessionTest, OnlyFilesOpenedNowAreRemembered) {
    keep({file("a.txt")}, 0);
    session_->start(true, StartChoice::ReopenTabs);
    session_->recovery_ended();
    ASSERT_TRUE(wait_idle(1));
    session_->open_command_line({file("b.txt")}, {}, false);
    ASSERT_TRUE(wait_idle(2));
    EXPECT_EQ(remembered_, 0);
    session_->open_command_line({file("c.txt")}, {}, true);
    ASSERT_TRUE(wait_idle(3));
    EXPECT_EQ(remembered_, 1);
}

TEST_F(WindowSessionTest, AProgramWithoutTabsWritesNone) {
    keep({file("a.txt")}, 0);
    vermilion::EditorProgram other = vermilion::program();
    const vermilion::EditorProgram before = other;
    other.keeps_tabs = false;
    vermilion::set_program(other);
    session_->remember_tabs(session_->tabs_at_quit());
    vermilion::set_program(before);
    EXPECT_EQ(kept(), std::vector<std::string>{"a.txt active"});
}

// Tabs that reopen for longer than a moment: whoever has begun to work meanwhile stays there.
TEST_F(WindowSessionTest, ReopenedTabsLeaveThePersonWhereTheyWork) {
    for (const bool types : {true, false}) {
        opener_->make_rows_long();
        std::string works_in;
        opened = [this, types, &works_in](const std::string& title) {
            if (title == "c.txt" && types) {
                list_.set_modified(*list_.active(), true);
            } else if (title == "c.txt") {
                list_.add_untitled(); // Ctrl+N
            }
            if (title == "c.txt") {
                works_in = list_.find(*list_.active())->title;
            }
        };
        std::vector<std::string> files;
        for (const char* name : {"a.txt", "b.txt", "c.txt", "d.txt"}) {
            files.push_back(file(name));
        }
        keep(files, 1);
        make_session();
        session_->start(true, StartChoice::ReopenTabs);
        session_->recovery_ended();
        ASSERT_TRUE(wait_idle(types ? 1 : 2));
        EXPECT_EQ(list_.find(*list_.active())->title, works_in);
        while (!list_.records().empty()) {
            list_.close(list_.records().front().id);
        }
        pages_.clear();
    }
}

// On a slow share each answer comes only when the file before it is open, so that none ever waits:
// the row is as long as any other (a run on GitHub, 28 December 2026).
TEST_F(WindowSessionTest, FilesThatTrickleInLeaveThePersonWhereTheyWork) {
    opener_->make_rows_long();
    opener_->set_looker([](const std::string& path) {
        g_usleep(path.back() == 't' ? 40000UL * static_cast<gulong>(path[path.size() - 5] - 'a')
                                    : 0);
        return vermilion::look_at_path(path);
    });
    DocumentId works_in = 0;
    opened = [this, &works_in](const std::string& title) {
        if (title == "c.txt") {
            works_in = list_.add_untitled(); // Ctrl+N
        }
    };
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt"), file("d.txt")}, {},
                                true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.active(), works_in);
}

TEST_F(WindowSessionTest, ALongRowWhoseLastFileIsRefusedEndsWithTheOneBefore) {
    opener_->make_rows_long();
    session_->open_command_line({file("a.txt"), file("b.txt"), file("c.txt"), root_ + "/gone.txt"},
                                {}, true);
    ASSERT_TRUE(wait_idle(1));
    EXPECT_EQ(list_.find(*list_.active())->title, "c.txt");
}

} // namespace
