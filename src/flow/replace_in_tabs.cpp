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

// How much room the names of the documents may take in the message, in bytes.
constexpr std::size_t kMostNames = 160;

// The names, as many as there is room for, and how many more there are.
std::string joined(const std::vector<std::string>& names) {
    std::string all;
    std::size_t named = 0;
    for (; named < names.size(); ++named) {
        const std::string& name = names[named];
        if (named > 0 && all.size() + name.size() > kMostNames) {
            break;
        }
        all += (named == 0 ? "" : ", ") + name;
    }
    const std::size_t more = names.size() - named;
    return more == 0 ? all
                     : fill(tr_count("{names} and {count} more", "{names} and {count} more", more),
                            {{"names", all}, {"count", std::to_string(more)}});
}

} // namespace

// As many as a ReplaceRun over all of `text` replaces.
ReplaceInTabs::Count ReplaceInTabs::count_matches(const SearchOptions& options, std::string text,
                                                  const CancelCheck& cancelled) {
    const std::size_t size = text.size();
    const bool ends_in_line_break = size > 0 && text.back() == '\n';
    PatternWalk walk(options, std::move(text), 0);
    walk.ask(cancelled);
    Count count;
    while (walk.next() && (walk.start_byte() != size || !ends_in_line_break)) {
        ++count.matches;
    }
    count.gave_up = walk.gave_up();
    return count;
}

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
    costly_.clear();
    disturbed_ = false;
    tabs_ = host_.tabs();
    std::reverse(tabs_.begin(), tabs_.end());
    count_next();
}

// One text after the other, so that there is never more than one copy.
void ReplaceInTabs::count_next() {
    while (!tabs_.empty() && (tabs_.back().loading || tabs_.back().text->characters() == 0)) {
        if (tabs_.back().loading) { // nobody can say yet what is in it
            left_out_.push_back(tabs_.back().name);
        }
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
    const auto text = std::make_shared<std::string>(tabs_.back().text->all());
    counting_->run<Count>(
        [options = options_, text](const CancelCheck& cancelled) {
            return count_matches(options, std::move(*text), cancelled);
        },
        [this](Count count) { counted(count); }, BackgroundPriority::Normal);
}

void ReplaceInTabs::counted(Count count) {
    Tab tab = std::move(tabs_.back());
    tabs_.pop_back();
    if (count.matches == 0 && count.gave_up) {
        costly_.push_back(tab.name);
    } else if (count.matches > 0) {
        if (tab.editable) {
            found_.push_back({std::move(tab), count.matches});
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
    if (work.run->gave_up()) {
        costly_.push_back(work.tab.name);
    }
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
    std::string message =
        stopped || disturbed_ ? replace_stopped_message(replaced_) : replaced_message(replaced_);
    if (!changed_.empty()) {
        message = fill(tr("{what}: {names}"), {{"what", message}, {"names", joined(changed_)}});
    }
    if (stopped) {
        return message;
    }
    if (!costly_.empty()) {
        message = fill(tr("{what}. The pattern is too costly for all of: {names}"),
                       {{"what", message}, {"names", joined(costly_)}});
    }
    if (!left_out_.empty()) {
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
