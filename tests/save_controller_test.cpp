// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests the order of things at a save, a close and a quit, with a window that is not there: it
// writes down what it is told, and the test gives its answers.

#include "flow/save_controller.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/document_list.h"
#include "core/external_change.h"
#include "core/open_arguments.h"
#include "flow/save_host.h"

namespace {

using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::DocumentRecord;
using vermilion::DocumentSaver;
using vermilion::FileLook;
using vermilion::PathKind;
using vermilion::PathLook;
using vermilion::ReadBack;
using vermilion::SaveController;
using vermilion::SaveHost;
using vermilion::TextFormat;
using Outcome = vermilion::DocumentSaver::Outcome;

class FakeWindow : public SaveHost {
public:
    struct Question {
        std::string message;
        std::vector<std::string> buttons;
        std::function<void(int)> answer;
    };

    explicit FakeWindow(DocumentList& list) : list_(list) {}

    std::optional<Page> page(DocumentId id) const override {
        const auto found = pages.find(id);
        return found != pages.end() ? std::optional<Page>(found->second) : std::nullopt;
    }
    std::size_t undecided(DocumentId /*id*/) const override { return places; }
    void save(DocumentId id, const std::string& path, const TextFormat& /*format*/, bool overwrite,
              bool anywhere) override {
        pages[id].saving = pages[id].busy = true;
        did.push_back("save " + path + (overwrite ? " over" : "") + (anywhere ? " anywhere" : ""));
    }
    void guess_language(DocumentId /*id*/, const std::string& path) override {
        did.push_back("language " + path);
    }
    void hide_banner(DocumentId /*id*/) override {}
    void refresh_tab(DocumentId /*id*/) override {}
    void select(DocumentId id) override { did.push_back("select " + list_.find(id)->title); }
    void close(DocumentId id) override {
        did.push_back("close " + list_.find(id)->title);
        pages.erase(id);
        list_.close(id);
    }
    void ask(const std::string& message, const std::string& /*detail*/,
             const std::vector<std::string>& buttons, std::function<void(int)> answer) override {
        questions.push_back(Question{message, buttons, std::move(answer)});
    }
    void choose_name(const DocumentRecord& record,
                     std::function<void(const std::string&)> answer) override {
        did.push_back("choose " + record.title);
        chosen = std::move(answer);
    }
    void forget_recent(const std::string& path) override { did.push_back("forget " + path); }

    std::map<DocumentId, Page> pages;
    std::size_t places = 0;
    std::vector<std::string> did;
    std::vector<Question> questions;
    std::function<void(const std::string&)> chosen;

private:
    DocumentList& list_;
};

class SaveFlowTest : public ::testing::Test {
protected:
    void SetUp() override {
        SaveController::Callbacks callbacks;
        callbacks.changed = [] {};
        callbacks.message = [](const std::string&) {};
        callbacks.error = [this](const std::string& message, const std::string&) {
            errors_.push_back(message);
        };
        callbacks.look = [this](DocumentId, const std::function<void(FileLook)>& done) {
            done(look_);
        };
        callbacks.named = [this](const std::string& path) { named_.push_back(path); };
        saves_ = std::make_unique<SaveController>(window_, list_, std::move(callbacks), 200);
        list_.set_released([this](DocumentId id) { released_.push_back(id); });
        saves_->set_looker([](const std::string&) {
            PathLook look;
            look.kind = PathKind::Missing;
            return look;
        });
    }

    // As the main window does: a question that is open to the end lets go after what is told of it.
    void TearDown() override { list_.set_released({}); }

    DocumentId file(const std::string& name, bool modified) {
        const DocumentId id = list_.add_file("/d/" + name, name, TextFormat{}, false);
        list_.set_modified(id, modified);
        window_.pages[id].modified = modified;
        return id;
    }

    // The save of the page ends like this; what the controller does about it comes a little later.
    void end_save(DocumentId id, Outcome outcome) {
        SaveHost::Page& page = window_.pages[id];
        page.saving = page.busy = false;
        page.modified = outcome != Outcome::Saved;
        page.read_back = outcome == Outcome::Saved ? ReadBack::Same : ReadBack::None;
        saves_->on_saved(id, outcome, std::string());
        settle();
    }

    // Runs the main loop until nothing has been due for a while.
    static void settle() {
        const gint64 end = g_get_monotonic_time() + 60 * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    }

    bool wait_for(const std::function<bool()>& done) {
        const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
        while (!done() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        return done();
    }

    void answer(int button) {
        ASSERT_FALSE(window_.questions.empty());
        const std::function<void(int)> given = std::move(window_.questions.front().answer);
        window_.questions.erase(window_.questions.begin());
        given(button);
        settle();
    }

    using Did = std::vector<std::string>;
    DocumentList list_;
    FakeWindow window_{list_};
    FileLook look_ = FileLook::Same;
    std::vector<std::string> errors_;
    std::vector<DocumentId> released_;
    std::vector<std::string> named_;
    std::unique_ptr<SaveController> saves_; // after its host
};

TEST_F(SaveFlowTest, ATabWithoutChangesClosesUnasked) {
    saves_->request_close(file("a", false));
    settle();
    EXPECT_EQ(window_.did, Did{"close a"});
    EXPECT_TRUE(window_.questions.empty());
}

TEST_F(SaveFlowTest, ACloseSavesFirstAndClosesAfterAGoodSave) {
    const DocumentId id = file("a", true);
    saves_->request_close(id);
    settle();
    ASSERT_EQ(window_.questions.size(), 1U);
    EXPECT_EQ(window_.questions[0].buttons.size(), 3U);
    answer(0);
    EXPECT_EQ(window_.did, Did{"save /d/a"});
    end_save(id, Outcome::Saved);
    EXPECT_EQ(window_.did, (Did{"save /d/a", "close a"}));
}

TEST_F(SaveFlowTest, ACloseAskedForAgainAsksOneQuestion) {
    const DocumentId id = file("a", true);
    saves_->request_close(id);
    saves_->request_close(id); // before the look at its file has ended
    settle();
    saves_->request_close(id);
    settle();
    EXPECT_EQ(window_.questions.size(), 1U);
    answer(2);
    saves_->request_close(id);
    settle();
    EXPECT_EQ(window_.questions.size(), 1U) << "after the answer it may be asked again";
}

TEST_F(SaveFlowTest, ACloseStopsAtAFailedSaveAndAtCancel) {
    const DocumentId id = file("a", true);
    saves_->request_close(id);
    settle();
    answer(2);
    EXPECT_TRUE(window_.did.empty());
    saves_->request_close(id);
    settle();
    answer(0);
    end_save(id, Outcome::Failed);
    EXPECT_EQ(window_.did, Did{"save /d/a"});
    EXPECT_EQ(errors_.size(), 1U);
    EXPECT_NE(list_.find(id), nullptr);
}

// The window works while a save runs, so somebody can go on in a tab that was given up.
TEST_F(SaveFlowTest, WhatIsTypedAfterCloseWithoutSavingIsAskedAbout) {
    const DocumentId a = file("a", true);
    const DocumentId b = file("b", true);
    bool quit = false;
    saves_->ask_before_quit([&quit] { quit = true; });
    settle();
    answer(1);
    answer(0);
    ++window_.pages[a].edits;
    end_save(b, Outcome::Saved);
    EXPECT_FALSE(quit);
    ASSERT_EQ(window_.questions.size(), 1U);
    EXPECT_EQ(window_.did, (Did{"select a", "select b", "save /d/b", "select a"}));
    answer(1); // and once more for the text as it is now
    EXPECT_TRUE(quit);
}

// The file went while a question stood: its text is in this tab alone now.
TEST_F(SaveFlowTest, AFileThatGoesDuringTheQuestionsIsAskedAbout) {
    const DocumentId a = file("a", false);
    file("b", true);
    bool quit = false;
    saves_->ask_before_quit([&quit] { quit = true; });
    settle();
    ASSERT_EQ(window_.questions.size(), 1U);
    list_.set_deleted_on_disk(a, true); // as the look finds it
    look_ = FileLook::Gone;
    answer(1);
    EXPECT_FALSE(quit);
    ASSERT_EQ(window_.questions.size(), 1U);
    answer(1);
    EXPECT_TRUE(quit);
}

TEST_F(SaveFlowTest, AQuitAsksAboutEachChangedDocumentInTurn) {
    const DocumentId a = file("a", true);
    file("b", false);
    file("c", true);
    bool quit = false;
    saves_->ask_before_quit([&quit] { quit = true; });
    settle();
    ASSERT_EQ(window_.questions.size(), 1U); // one at a time
    answer(0);
    EXPECT_TRUE(window_.questions.empty()); // the save comes first
    end_save(a, Outcome::Saved);
    ASSERT_EQ(window_.questions.size(), 1U);
    EXPECT_FALSE(quit);
    answer(1);
    EXPECT_TRUE(quit);
    EXPECT_EQ(window_.did, (Did{"select a", "save /d/a", "select c"}));
}

TEST_F(SaveFlowTest, CancelStopsAQuitAndItCanBeAskedForAgain) {
    file("a", true);
    int quits = 0;
    saves_->ask_before_quit([&quits] { ++quits; });
    settle();
    answer(2);
    EXPECT_EQ(quits, 0);
    saves_->ask_before_quit([&quits] { ++quits; });
    settle();
    answer(1);
    EXPECT_EQ(quits, 1);
}

TEST_F(SaveFlowTest, AChangedFileIsWrittenOverOnlyAfterTheQuestion) {
    const DocumentId id = file("a", true);
    std::optional<bool> saved;
    saves_->save(id, [&saved](bool well) { saved = well; });
    end_save(id, Outcome::ChangedOnDisk);
    ASSERT_EQ(window_.questions.size(), 1U);
    EXPECT_FALSE(saved.has_value());
    answer(0);
    EXPECT_EQ(window_.did, (Did{"save /d/a", "save /d/a over"}));
    end_save(id, Outcome::Saved);
    EXPECT_EQ(saved, std::optional<bool>(true));
}

TEST_F(SaveFlowTest, OpenPlacesOfAMergeAreAskedAboutOnce) {
    const DocumentId id = file("a", true);
    window_.places = 2;
    saves_->save(id);
    ASSERT_EQ(window_.questions.size(), 1U);
    EXPECT_TRUE(window_.did.empty());
    answer(0);
    EXPECT_EQ(window_.did, Did{"save /d/a"});
    EXPECT_TRUE(window_.questions.empty());
}

TEST_F(SaveFlowTest, AnUntitledDocumentGetsItsNameFirst) {
    const DocumentId id = list_.add_untitled();
    window_.pages[id].modified = true;
    list_.set_modified(id, true);
    const std::string title = list_.find(id)->title;
    std::optional<bool> saved;
    saves_->save(id, [&saved](bool well) { saved = well; });
    ASSERT_EQ(window_.did, Did{"choose " + title});
    window_.chosen("/d/new.txt");
    ASSERT_TRUE(wait_for([this] { return window_.did.size() == 2; }));
    EXPECT_EQ(window_.did[1], "save /d/new.txt anywhere");
    end_save(id, Outcome::Saved);
    EXPECT_EQ(window_.did.back(), "language /d/new.txt");
    EXPECT_EQ(list_.find(id)->path, "/d/new.txt");
    EXPECT_EQ(named_, std::vector<std::string>{"/d/new.txt"});
    EXPECT_EQ(saved, std::optional<bool>(true));
}

TEST_F(SaveFlowTest, ADismissedSaveAsSavesNothingAndStopsTheQuit) {
    const DocumentId id = list_.add_untitled();
    window_.pages[id].modified = true;
    list_.set_modified(id, true);
    bool quit = false;
    saves_->ask_before_quit([&quit] { quit = true; });
    settle();
    answer(0);
    ASSERT_TRUE(window_.chosen);
    window_.chosen(std::string());
    settle();
    EXPECT_FALSE(quit);
    EXPECT_TRUE(list_.find(id)->path.empty());
    // The dialog is over: another one can be opened, which only one can be at a time.
    window_.did.clear();
    saves_->save_as(id);
    saves_->save_as(id);
    EXPECT_EQ(window_.did.size(), 1U);
}

TEST_F(SaveFlowTest, ANameChosenAfterTheControllerIsGoneDoesNothing) {
    const DocumentId id = file("a", true);
    bool told = false;
    saves_->save_as(id, [&told](bool) { told = true; });
    ASSERT_TRUE(window_.chosen);
    saves_.reset();
    window_.chosen("/d/b");
    settle();
    EXPECT_FALSE(told);
    EXPECT_EQ(window_.did, Did{"choose a"});
}

// Under an open "Save Anyway?" the automatic reload put the other program's text into the window,
// and the answer wrote that.
TEST_F(SaveFlowTest, NothingTouchesTheTextWhileAQuestionAboutItIsOpen) {
    const DocumentId id = file("a", false);
    const DocumentId other = file("b", false);
    saves_->save(id);
    end_save(id, Outcome::ChangedOnDisk);
    ASSERT_EQ(window_.questions.size(), 1u);
    EXPECT_TRUE(list_.held(id));
    EXPECT_FALSE(list_.held(other));
    window_.questions[0].answer(0);
    EXPECT_TRUE(window_.pages[id].busy); // the save has the text before anything else can come
    settle();
    EXPECT_TRUE(list_.held(id));
    end_save(id, Outcome::Saved);
    EXPECT_FALSE(list_.held(id));
    EXPECT_FALSE(released_.empty());
}

TEST_F(SaveFlowTest, WhatWaitedForAQuestionComesAfterACancel) {
    const DocumentId id = file("a", true);
    window_.places = 1;
    saves_->save(id);
    ASSERT_EQ(window_.questions.size(), 1u);
    EXPECT_TRUE(list_.held(id));
    settle();
    EXPECT_TRUE(released_.empty());
    window_.questions[0].answer(2);
    settle();
    EXPECT_FALSE(list_.held(id));
    EXPECT_EQ(released_, std::vector<DocumentId>{id});
}

// From the dialog for the name until the save has begun, also while the name is looked at.
TEST_F(SaveFlowTest, ANewNameIsForTheTextThatItWasAskedFor) {
    const DocumentId id = file("a", false);
    saves_->save_as(id);
    EXPECT_TRUE(list_.held(id));
    window_.chosen("/d/new");
    EXPECT_TRUE(list_.held(id));
    ASSERT_TRUE(wait_for([&] { return window_.pages[id].busy; }));
    end_save(id, Outcome::Saved);
    EXPECT_FALSE(list_.held(id));

    const DocumentId second = file("b", false);
    saves_->save_as(second);
    EXPECT_TRUE(list_.held(second));
    window_.chosen("");
    settle();
    EXPECT_FALSE(list_.held(second));
}

// A share that never answers held the document for good.
TEST_F(SaveFlowTest, ASilentNameHoldsTheTextForALimitedTime) {
    const auto answer = std::make_shared<std::atomic<bool>>(false);
    saves_->set_looker([answer](const std::string&) {
        while (!*answer) {
            g_usleep(1000);
        }
        PathLook look;
        look.kind = PathKind::Missing;
        return look;
    });
    const DocumentId id = file("a", false);
    saves_->save_as(id);
    window_.chosen("/share/new");
    EXPECT_TRUE(list_.held(id));
    ASSERT_TRUE(wait_for([&] { return !list_.held(id); }));
    window_.pages[id].edits = 7; // another text has come
    window_.did.clear();
    *answer = true;
    settle();
    EXPECT_TRUE(window_.did.empty()) << "that one was not meant";
}

TEST_F(SaveFlowTest, ALateNameStillGetsTheTextThatItWasFor) {
    const auto answer = std::make_shared<std::atomic<bool>>(false);
    saves_->set_looker([answer](const std::string&) {
        while (!*answer) {
            g_usleep(1000);
        }
        PathLook look;
        look.kind = PathKind::Missing;
        return look;
    });
    const DocumentId id = file("a", false);
    saves_->save_as(id);
    window_.chosen("/share/new");
    ASSERT_TRUE(wait_for([&] { return !list_.held(id); }));
    window_.did.clear();
    *answer = true;
    settle();
    EXPECT_EQ(window_.did, Did{"save /share/new anywhere"});
}

// Nobody is asked about a text that another one is about to replace.
TEST_F(SaveFlowTest, ACloseAndAQuitWaitForALoad) {
    const DocumentId id = file("a", true);
    window_.pages[id].loading = window_.pages[id].busy = true;
    saves_->request_close(id);
    settle();
    EXPECT_TRUE(window_.questions.empty());
    window_.pages[id].loading = window_.pages[id].busy = false;
    ASSERT_TRUE(wait_for([&] { return window_.questions.size() == 1; }));
    window_.questions[0].answer(2);
    window_.pages[id].loading = window_.pages[id].busy = true;
    saves_->ask_before_quit([] {});
    settle();
    EXPECT_EQ(window_.questions.size(), 1u);
    window_.pages[id].loading = window_.pages[id].busy = false;
    ASSERT_TRUE(wait_for([&] { return window_.questions.size() == 2; }));
}

// The name for Save As was still being looked at: a close and a quit went by without a word.
TEST_F(SaveFlowTest, ACloseAndAQuitWaitForANameThatIsLookedAt) {
    for (const bool quit : {false, true}) {
        const auto answer = std::make_shared<std::atomic<bool>>(false);
        saves_->set_looker([answer](const std::string&) {
            while (!*answer) {
                g_usleep(1000);
            }
            PathLook look;
            look.kind = PathKind::Missing;
            return look;
        });
        const DocumentId id = file(quit ? "b" : "a", quit); // changed or not
        window_.did.clear();
        saves_->save_as(id);
        window_.chosen(quit ? "/share/b" : "/share/a");
        bool gone = false;
        if (quit) {
            saves_->ask_before_quit([&gone] { gone = true; });
        } else {
            saves_->request_close(id);
        }
        settle();
        EXPECT_TRUE(window_.questions.empty());
        EXPECT_NE(list_.find(id), nullptr);
        EXPECT_FALSE(gone);
        *answer = true;
        ASSERT_TRUE(wait_for([&] { return window_.pages[id].busy; }));
        settle();
        end_save(id, Outcome::Saved);
        ASSERT_TRUE(wait_for([&] { return quit ? gone : list_.find(id) == nullptr; }));
        EXPECT_TRUE(window_.questions.empty());
    }
}

// A quit that comes while the person is asked is one from before the question.
TEST_F(SaveFlowTest, ACloseWhileAQuestionIsOpenAsksNoSecondOne) {
    const DocumentId id = file("a", true);
    saves_->request_close(id);
    settle();
    ASSERT_EQ(window_.questions.size(), 1u);
    saves_->request_close(id);
    settle();
    EXPECT_EQ(window_.questions.size(), 1u);
    window_.questions[0].answer(2);
    settle();
    EXPECT_EQ(window_.questions.size(), 1u);
    EXPECT_NE(list_.find(id), nullptr);
}

} // namespace
