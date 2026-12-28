// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the Replace window's logic on a text that is not GTK's.

#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "flow/debounce_timer.h"
#include "flow/replace_controller.h"
#include "flow/search_controller.h"
#include "plain_text.h"

namespace {

using vermilion::ReplaceController;
using vermilion::ReplaceScope;
using vermilion::SearchController;

class HeldTimer : public vermilion::DebounceTimer {
public:
    void start(unsigned, std::function<void()> fire) override { fire_ = std::move(fire); }
    void stop() override { fire_ = nullptr; }
    bool fire_now() {
        const std::function<void()> fire = std::exchange(fire_, nullptr);
        if (fire) {
            fire();
        }
        return fire != nullptr;
    }

private:
    std::function<void()> fire_;
};

struct NoView : vermilion::SearchView {
    void show_matches(const std::vector<vermilion::TextMatch>*) override {}
    std::vector<vermilion::TextMatch> hidden() const override { return {}; }
};

class ReplacePlainTest : public ::testing::Test {
protected:
    void open(const std::string& text) {
        text_ = std::make_shared<PlainText>(text);
        search_.search_in({text_, std::make_shared<NoView>()});
        search_.set_text("a");
        search_.apply();
        replace_.set_replacement("bcd");
    }
    void replace_all() {
        ASSERT_EQ(replace_.start_replace_all(), vermilion::ReplaceStart::Started);
        while (timer_->fire_now()) {
        }
        EXPECT_FALSE(replace_.job_active());
        EXPECT_FALSE(text_->step_open());
        EXPECT_EQ(text_->hushes, 0);
    }

    std::shared_ptr<PlainText> text_;
    SearchController search_{std::make_unique<HeldTimer>()};
    HeldTimer* timer_ = new HeldTimer(); // owned by replace_
    ReplaceController replace_{search_, std::unique_ptr<HeldTimer>(timer_)};
};

TEST_F(ReplacePlainTest, TheWholeDocumentInOneStepAndTheCursorStays) {
    open("a1 a2\na3 a4\n");
    text_->select({5, 5}); // behind the 2
    replace_all();
    EXPECT_EQ(text_->all(), "bcd1 bcd2\nbcd3 bcd4\n");
    EXPECT_EQ(text_->selection(), (vermilion::TextSelection{9, 9}));
    EXPECT_EQ(text_->steps, 1);
}

TEST_F(ReplacePlainTest, TheSelectionAloneTwice) {
    open("a1 a2\na3 a4\n");
    text_->select({3, 8});
    replace_.capture_selection();
    EXPECT_EQ(replace_.scope(), ReplaceScope::SelectionOnly);
    replace_all();
    EXPECT_EQ(text_->all(), "a1 bcd2\nbcd3 a4\n");
    search_.set_text("bcd");
    replace_.set_replacement("a");
    replace_all(); // the range has grown with what was put into it
    EXPECT_EQ(text_->all(), "a1 a2\na3 a4\n");
}

TEST_F(ReplacePlainTest, ARangeDoesNotGoOverToAnotherText) {
    open("a1 a2\na3 a4\n");
    text_->select({3, 8});
    replace_.capture_selection();
    open("aaaaaaaaaaaa");
    EXPECT_EQ(replace_.start_replace_all(), vermilion::ReplaceStart::Refused);
    EXPECT_EQ(text_->all(), "aaaaaaaaaaaa");
}

} // namespace
