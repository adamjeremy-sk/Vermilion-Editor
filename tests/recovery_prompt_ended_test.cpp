// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the end of the start-up question's walk (Host::ended): a fake window, the real store.

#include <gtest/gtest.h>

#include <glib.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/recovery_file.h"
#include "core/recovery_store.h"
#include "ui/recovery_prompt.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentId;
using vermilion::RecoveryHeader;
using vermilion::RecoveryProgram;
using vermilion::RecoveryStore;
using vermilion::ui::RecoveryPrompt;
using Strings = std::vector<std::string>;

const std::string kA = "aaaaaaaa-0000-4000-8000-000000000001";
const std::string kB = "bbbbbbbb-0000-4000-8000-000000000002";

std::string make_root() {
    g_autofree char* made = g_dir_make_tmp("vermilion-ended-XXXXXX", nullptr);
    return made != nullptr ? made : "";
}

RecoveryHeader untitled(const std::string& title, std::int64_t copied) {
    RecoveryHeader header;
    header.title = title;
    header.copied_us = copied;
    return header;
}

class PromptEndedTest : public ::testing::Test {
protected:
    ~PromptEndedTest() override {
        prompt.reset();
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    // A window that records what happens; each question waits until the test answers it.
    RecoveryPrompt::Host host() {
        RecoveryPrompt::Host host;
        host.ask = [this](const std::string&, const std::string&, const Strings& buttons,
                          std::function<void(int)> on_answer) {
            buttons_ = buttons;
            pending_ = std::move(on_answer);
        };
        host.close_blank = [this] { events.push_back("close_blank"); };
        host.add_document = [this](RecoveryPrompt::Document document) {
            events.push_back("add " + document.text);
            return RecoveryPrompt::Added{++last_id_, false};
        };
        host.adopt = [](DocumentId, const std::string&, std::optional<std::int64_t>) {
            return true;
        };
        host.message = [this](const std::string& text) { events.push_back("message " + text); };
        host.compare = [](RecoveryPrompt::Comparison) {};
        host.ended = [this] { events.push_back("ended"); };
        return host;
    }

    void put(const std::string& id, const RecoveryHeader& header, const std::string& text) {
        ASSERT_TRUE(store.write(id, header, text).is_ok());
    }

    void start() {
        prompt = std::make_unique<RecoveryPrompt>(store, host());
        prompt->start();
    }

    // Answers the waiting question with the button of this label.
    void answer(const std::string& label) {
        ASSERT_TRUE(pending_);
        std::function<void(int)> on_answer = std::move(pending_);
        pending_ = nullptr;
        auto button = std::find(buttons_.begin(), buttons_.end(), label);
        ASSERT_TRUE(button != buttons_.end());
        on_answer(static_cast<int>(button - buttons_.begin()));
    }

    // Runs the main loop until the condition holds, or fails after five seconds.
    static bool wait(const std::function<bool()>& condition) {
        gint64 limit = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
        while (!condition() && g_get_monotonic_time() < limit) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        return condition();
    }

    bool wait_question() {
        return wait([&] { return static_cast<bool>(pending_); });
    }

    // Runs the main loop for a while: what is going to happen has happened.
    static void settle() {
        gint64 limit = g_get_monotonic_time() + 300 * 1000;
        while (g_get_monotonic_time() < limit) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    }

    long ended_count() const { return std::count(events.begin(), events.end(), "ended"); }

    std::string root = make_root();
    RecoveryStore store{root, RecoveryProgram::Light};
    // close_blank, add, message and ended, in order.
    Strings events;
    // After the store and the events, which it uses, so it goes first.
    std::unique_ptr<RecoveryPrompt> prompt;

private:
    Strings buttons_;
    std::function<void(int)> pending_;
    DocumentId last_id_ = 0;
};

TEST_F(PromptEndedTest, WithoutCopiesTheWalkEndsInsideStart) {
    start();
    EXPECT_EQ((Strings{"ended"}), events);
    EXPECT_TRUE(prompt->finished());
    settle();
    EXPECT_EQ(1, ended_count());
}

TEST_F(PromptEndedTest, TheEndComesOnceAfterTheLastAnswerAndItsMessage) {
    put(kA, untitled("Untitled 2", 100), "kept");
    start();
    ASSERT_TRUE(wait_question());
    EXPECT_EQ(0, ended_count());
    answer("Decide Later");
    ASSERT_TRUE(wait([&] { return ended_count() > 0; }));
    ASSERT_EQ(2u, events.size());
    EXPECT_EQ(0u, events[0].rfind("message 1 recovery copy was kept.", 0));
    EXPECT_EQ("ended", events[1]);
    settle();
    EXPECT_EQ(1, ended_count());
}

TEST_F(PromptEndedTest, RecoverAllEndsOnceAfterTheLastDocument) {
    put(kA, untitled("Untitled 2", 100), "first");
    put(kB, untitled("Untitled 3", 200), "second");
    start();
    ASSERT_TRUE(wait_question());
    answer("Recover All");
    ASSERT_TRUE(wait([&] { return ended_count() > 0; }));
    EXPECT_EQ((Strings{"close_blank", "add first", "add second", "ended"}), events);
    settle();
    EXPECT_EQ(1, ended_count());
}

TEST_F(PromptEndedTest, NoEndWhenThePromptIsDestroyedDuringTheWalk) {
    put(kA, untitled("Untitled 2", 100), "open");
    start();
    ASSERT_TRUE(wait_question());
    prompt.reset();
    answer("Recover");
    settle();
    EXPECT_EQ(0, ended_count());
}

} // namespace
