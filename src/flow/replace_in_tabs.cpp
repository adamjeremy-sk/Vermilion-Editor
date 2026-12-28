// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Goes through the open documents twice: to count, and to replace.

#include "flow/replace_in_tabs.h"

#include <glib.h>

#include <algorithm>
#include <utility>

#include "core/pattern_walk.h"
#include "core/search_messages.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// As ReplacePacing has it.
constexpr std::int64_t kSliceUs = 25000;
constexpr unsigned kGapMs = 5;

// As many as a ReplaceRun over all of `text` replaces.
std::uint64_t count_matches(const SearchOptions& options, std::string text,
                            const CancelCheck& cancelled) {
    const auto size = static_cast<std::size_t>(text.size());
    const bool ends_in_line_break = size > 0 && text.back() == '\n';
    PatternWalk walk(options, std::move(text), 0);
    walk.ask(cancelled);
    std::uint64_t count = 0;
    while (walk.next() && (walk.start_byte() != size || !ends_in_line_break)) {
        ++count;
    }
    return count;
}

std::string joined(const std::vector<std::string>& names) {
    std::string all;
    for (const std::string& name : names) {
        all += (all.empty() ? "" : ", ") + name;
    }
    return all;
}

} // namespace

ReplaceInTabs::ReplaceInTabs(Host host, std::unique_ptr<DebounceTimer> timer)
    : host_(std::move(host)), timer_(std::move(timer)) {}

ReplaceInTabs::~ReplaceInTabs() {
    timer_->stop();
    if (work_.has_value()) {
        work_->tab.text->end_step();
    }
}

void ReplaceInTabs::start(const SearchOptions& options, const std::string& replacement) {
    if (active()) {
        return;
    }
    step_ = Step::Counting;
    options_ = options;
    replacement_ = replacement;
    found_.clear();
    left_out_.clear();
    changed_.clear();
    total_ = 0;
    replaced_ = 0;
    gave_up_ = false;
    disturbed_ = false;
    tabs_ = host_.tabs();
    std::reverse(tabs_.begin(), tabs_.end());
    count_next();
}

// One text after the other, so that there is never more than one copy.
void ReplaceInTabs::count_next() {
    while (!tabs_.empty() && tabs_.back().text->characters() == 0) {
        tabs_.pop_back();
    }
    if (tabs_.empty()) {
        counting_.reset();
        if (found_.size() > 1) {
            step_ = Step::Choosing;
            host_.choose(found_);
        } else {
            replace(found_.empty() ? std::vector<DocumentId>{}
                                   : std::vector<DocumentId>{found_.front().tab.id});
        }
        return;
    }
    if (counting_ == nullptr) {
        counting_ = std::make_unique<BackgroundScope>();
    }
    counting_->run<std::uint64_t>(
        [options = options_, text = tabs_.back().text->all()](const CancelCheck& cancelled) {
            return count_matches(options, text, cancelled);
        },
        [this](std::uint64_t matches) { counted(matches); }, BackgroundPriority::Normal);
}

void ReplaceInTabs::counted(std::uint64_t matches) {
    Tab tab = std::move(tabs_.back());
    tabs_.pop_back();
    if (matches > 0) {
        if (tab.editable) {
            found_.push_back({std::move(tab), matches});
        } else {
            left_out_.push_back(tab.name);
        }
    }
    count_next();
}

// All of them are locked before the first is changed: what was asked about stays as it was.
void ReplaceInTabs::replace(const std::vector<DocumentId>& wanted) {
    if (step_ != Step::Counting && step_ != Step::Choosing) {
        return;
    }
    step_ = Step::Replacing;
    tabs_.clear();
    for (auto one = found_.rbegin(); one != found_.rend(); ++one) {
        if (std::find(wanted.begin(), wanted.end(), one->tab.id) == wanted.end()) {
            continue;
        }
        if (host_.lock(one->tab.id)) {
            total_ += one->matches;
            tabs_.push_back(std::move(one->tab));
        } else {
            left_out_.push_back(one->tab.name);
        }
    }
    work_on_next();
}

void ReplaceInTabs::work_on_next() {
    if (tabs_.empty()) {
        finish(false);
        return;
    }
    Work work;
    work.tab = std::move(tabs_.back());
    tabs_.pop_back();
    EditedText& text = *work.tab.text;
    if (text.characters() == 0) { // it was emptied while the question was open
        host_.unlock(work.tab.id);
        work_on_next();
        return;
    }
    text.begin_step();
    work.run = std::make_unique<ReplaceRun>(text, options_, replacement_, 0, text.characters());
    work.changes = text.listen([run = work.run.get()](int at, int removed, int added) {
        run->edited(at, removed, added);
    });
    work_ = std::move(work);
    timer_->start(kGapMs, [this] { slice(); });
}

void ReplaceInTabs::slice() {
    const std::int64_t deadline = g_get_monotonic_time() + kSliceUs;
    ReplaceSlice made;
    {
        const std::unique_ptr<EditedText::Hush> hush = work_->tab.text->hush();
        made = work_->run->slice(0, deadline);
    }
    replaced_ += made.replaced;
    if (made.finished) {
        end_work();
        work_on_next();
        return;
    }
    timer_->start(kGapMs, [this] { slice(); });
    host_.progress();
}

// The cursor stays where it was in the text.
void ReplaceInTabs::end_work() {
    if (!work_.has_value()) {
        return;
    }
    const Work work = std::move(*work_);
    work_.reset();
    work.tab.text->end_step();
    if (work.run->count() > 0) {
        changed_.push_back(work.tab.name);
        work.tab.text->select({work.run->cursor(), work.run->cursor()});
    }
    gave_up_ = gave_up_ || work.run->gave_up();
    disturbed_ = disturbed_ || work.run->disturbed();
    host_.unlock(work.tab.id);
}

void ReplaceInTabs::cancel() {
    if (active()) {
        finish(true);
    }
}

void ReplaceInTabs::finish(bool stopped) {
    timer_->stop();
    counting_.reset();
    end_work();
    if (step_ == Step::Replacing) {
        for (const Tab& tab : tabs_) {
            host_.unlock(tab.id);
        }
    }
    const std::string message = outcome(stopped);
    tabs_.clear();
    found_.clear();
    step_ = Step::Idle;
    host_.done(message);
}

std::string ReplaceInTabs::outcome(bool stopped) const {
    std::string message = gave_up_ && !stopped    ? replace_gave_up_message(replaced_, false)
                          : stopped || disturbed_ ? replace_stopped_message(replaced_)
                                                  : replaced_message(replaced_);
    if (!changed_.empty()) {
        message = fill(tr("{what}: {names}"), {{"what", message}, {"names", joined(changed_)}});
    }
    if (!left_out_.empty() && !stopped) {
        message = fill(tr("{what}. Left out, because it cannot be edited now: {names}"),
                       {{"what", message}, {"names", joined(left_out_)}});
    }
    return message;
}

std::string ReplaceInTabs::status() const {
    switch (step_) {
    case Step::Counting:
        return match_count_message(0, -1);
    case Step::Replacing:
        return replacing_message(replaced_, total_);
    default:
        return {};
    }
}

} // namespace vermilion
