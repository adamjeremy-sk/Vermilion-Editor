// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Makes the edits of a text, puts them together to steps, and tells who listens.

#include "text/own_text.h"

#include <algorithm>
#include <utility>

namespace vermilion {

namespace {

// What is typed without a blank is a step of its own again after so many characters: some scripts
// have no blanks.
constexpr int kLongestRun = 40;

bool is_blank(std::string_view text) {
    return !text.empty() && text.find_first_not_of(" \t\n") == std::string_view::npos;
}

// A place after a change: what comes at the place itself comes before it.
int moved(int place, const TextChange& change) {
    if (place < change.at) {
        return place;
    }
    return change.added + std::max(change.at, place - change.removed);
}

} // namespace

std::string with_line_feeds(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    while (!text.empty()) {
        const std::size_t end = text.find('\r');
        out += text.substr(0, end);
        if (end == std::string_view::npos) {
            break;
        }
        out += '\n';
        text.remove_prefix(end + 1);
        if (!text.empty() && text.front() == '\n') {
            text.remove_prefix(1);
        }
    }
    return out;
}

// A listener may go, or another come, while they are told.
template <typename Call>
class OwnText::Ears {
public:
    static std::unique_ptr<Listener> add(const std::shared_ptr<Ears>& ears, Call call) {
        ears->all_.push_back(std::make_shared<Call>(std::move(call)));
        return std::make_unique<Ear>(ears, ears->all_.back());
    }

    template <typename... News>
    void tell(News... news) {
        ++telling_;
        for (std::size_t i = 0; i < all_.size(); ++i) {
            if (const std::shared_ptr<Call> call = all_[i]) {
                (*call)(news...);
            }
        }
        if (--telling_ == 0) {
            all_.erase(std::remove(all_.begin(), all_.end(), nullptr), all_.end());
        }
    }

    bool telling() const { return telling_ != 0; }

private:
    struct Ear : Listener {
        Ear(std::weak_ptr<Ears> of, std::weak_ptr<Call> call)
            : ears(std::move(of)), own(std::move(call)) {}
        ~Ear() override {
            if (const std::shared_ptr<Ears> kept = ears.lock()) {
                auto& all = kept->all_;
                const auto found = std::find(all.begin(), all.end(), own.lock());
                if (found == all.end()) {
                    return;
                }
                if (kept->telling()) {
                    *found = nullptr;
                } else {
                    all.erase(found);
                }
            }
        }
        std::weak_ptr<Ears> ears;
        std::weak_ptr<Call> own;
    };

    std::vector<std::shared_ptr<Call>> all_;
    int telling_ = 0;
};

OwnText::OwnText()
    : changing_(std::make_shared<Ears<Changing>>()), after_(std::make_shared<Ears<Told>>()),
      selected_(std::make_shared<Ears<Told>>()) {
    load({});
}

OwnText::~OwnText() = default;

// Not from inside the news of a change: the places of all who are still to hear it would be wrong.
bool OwnText::may_change() const {
    return !changing_->telling();
}

TextChange OwnText::change(int from, int to, std::string_view with) {
    std::string clean;
    if (with.find('\r') != std::string_view::npos) {
        clean = with_line_feeds(with);
        with = clean;
    }
    from = std::clamp(from, 0, characters());
    to = std::clamp(to, from, characters());
    TextState next = state_.replaced(from, to, with);
    const TextChange made{from, to - from, next.characters() - characters() + (to - from)};
    changing_->tell(made.at, made.removed, made.added);
    state_ = std::move(next);
    selection_ = {moved(selection_.anchor, made), moved(selection_.cursor, made)};
    return made;
}

void OwnText::load_state(TextState next) {
    if (!may_change()) {
        return;
    }
    const TextSelection before = selection_;
    ++exchanged_;
    if (characters() > 0 || next.characters() > 0) {
        changing_->tell(0, characters(), 0); // an emptied text: nothing of it is in the next
        changing_->tell(0, 0, next.characters());
    }
    state_ = next;
    selection_ = {};
    changes_.clear();
    part_steps();
    history_.begin(std::move(next));
    mark_saved();
    tell_after(before, Cause::Load);
}

bool OwnText::read_again(TextState next) {
    if (!may_change() || depth_ > 0) {
        return false;
    }
    const TextSelection before = selection_;
    const TextChange change = change_between(state_, next);
    selection_ = {};
    if (change.removed == 0 && change.added == 0) {
        mark_saved();
        if (!(selection_ == before)) {
            tell_selection();
        }
        return false;
    }
    ++exchanged_;
    changing_->tell(change.at, change.removed, change.added);
    state_ = next;
    history_.read_again(std::move(next), before);
    mark_saved();
    tell_after(before, Cause::Load);
    return true;
}

void OwnText::replace(int from, int to, std::string_view with) {
    if ((from == to && with.empty()) || !may_change()) {
        return;
    }
    const TextSelection before = selection_;
    const TextChange made = change(from, to, with);
    part_steps();
    if (depth_ > 0) {
        changes_.push_back(made);
        return;
    }
    history_.add(state_, {made}, before, selection_);
    tell_after(before);
}

void OwnText::replace_parts(int from, int to, std::string_view with,
                            const std::vector<TextChange>& parts) {
    if (parts.empty() || !may_change()) {
        return;
    }
    const TextSelection before = selection_;
    TextState next = state_.replaced(from, to, with);
    for (const TextChange& part : parts) {
        changing_->tell(part.at, part.removed, part.added);
        selection_ = {moved(selection_.anchor, part), moved(selection_.cursor, part)};
    }
    state_ = std::move(next);
    part_steps();
    if (depth_ > 0) {
        changes_.insert(changes_.end(), parts.begin(), parts.end());
        return;
    }
    history_.add(state_, parts, before, selection_);
    tell_after(before);
}

void OwnText::begin_step() {
    if (depth_++ == 0) {
        step_selection_ = selection_;
    }
}

void OwnText::end_step() {
    if (depth_ == 0 || --depth_ > 0) {
        return;
    }
    if (!changes_.empty()) {
        history_.add(state_, std::exchange(changes_, {}), step_selection_, selection_);
        tell_after(step_selection_);
    } else if (!(selection_ == step_selection_)) {
        tell_selection();
    }
}

void OwnText::select(TextSelection selection) {
    selection.anchor = std::clamp(selection.anchor, 0, characters());
    selection.cursor = std::clamp(selection.cursor, 0, characters());
    if (selection == selection_) {
        return;
    }
    part_steps();
    selection_ = selection;
    if (depth_ == 0) {
        tell_selection();
    }
}

bool OwnText::joins(Run run, int at, bool blank, bool breaks) const {
    if (run_ != run || run_at_ != at || run_length_ >= kLongestRun || breaks) {
        return false;
    }
    // A word and the blanks behind it are one step, from whichever side it comes.
    return run == Run::Back ? run_blank_ || !blank : blank || !run_blank_;
}

void OwnText::run_on(Run run, int from, int to, std::string_view with, bool blank, bool breaks) {
    if (!may_change()) {
        return;
    }
    const TextSelection before = selection_;
    const bool joined = depth_ == 0 && joins(run, run == Run::Back ? to : from, blank, breaks);
    const TextChange made = change(from, to, with);
    const int cursor = made.at + made.added;
    selection_ = {cursor, cursor};
    if (depth_ > 0) {
        changes_.push_back(made);
        return;
    }
    if (joined) {
        history_.extend(state_, made, selection_);
    } else {
        history_.add(state_, {made}, before, selection_);
        run_length_ = 0;
    }
    run_ = run;
    run_at_ = cursor;
    run_length_ += made.removed + made.added;
    run_blank_ = blank;
    tell_after(before);
}

void OwnText::type(std::string_view text, int over) {
    if (text.empty()) {
        return;
    }
    if (!selection_.empty()) {
        part_steps();
    }
    const int end = selection_.empty() ? selection_.end() + over : selection_.end();
    run_on(Run::Typing, selection_.start(), end, text, is_blank(text),
           text.find('\n') != std::string_view::npos);
}

void OwnText::rub_out(int from, int to) {
    from = std::clamp(from, 0, characters());
    to = std::clamp(to, from, characters());
    if (from == to) {
        return;
    }
    if (!selection_.empty()) {
        part_steps();
    }
    const std::string gone = piece(from, to);
    run_on(to == selection_.cursor ? Run::Back : Run::Forward, from, to, {}, is_blank(gone),
           gone.find('\n') != std::string::npos);
}

void OwnText::undo() {
    if (can_undo() && may_change()) {
        const std::uint64_t epoch = history_.epoch();
        const TextHistory::Way way = history_.undo();
        exchanged_ += history_.epoch() != epoch ? 1 : 0;
        go_to(way, Cause::Undo);
    }
}

void OwnText::redo() {
    if (can_redo() && may_change()) {
        const std::uint64_t epoch = history_.epoch();
        const TextHistory::Way way = history_.redo();
        exchanged_ += history_.epoch() != epoch ? 1 : 0;
        go_to(way, Cause::Redo);
    }
}

void OwnText::go_to(const TextHistory::Way& way, Cause cause) {
    const TextSelection before = selection_;
    part_steps();
    for (const TextChange& change : way.changes) {
        changing_->tell(change.at, change.removed, change.added);
    }
    state_ = way.state;
    selection_ = way.selection;
    tell_after(before, cause);
}

// What was saved stays a state of its own, so that an Undo can come back to it.
void OwnText::mark_saved() {
    part_steps();
    saved_ = history_.number();
}

void OwnText::tell_after(TextSelection before, Cause cause) {
    cause_ = cause;
    after_->tell();
    cause_ = Cause::Edit;
    if (!(selection_ == before)) {
        tell_selection();
    }
}

void OwnText::tell_selection() {
    if (hushes_ > 0) {
        unsaid_ = true;
    } else {
        selected_->tell();
    }
}

std::unique_ptr<EditedText::Hush> OwnText::hush() {
    struct Quiet : Hush {
        explicit Quiet(OwnText& of) : text(of) { ++text.hushes_; }
        ~Quiet() override {
            if (--text.hushes_ == 0 && std::exchange(text.unsaid_, false)) {
                text.selected_->tell();
            }
        }
        OwnText& text;
    };
    return std::make_unique<Quiet>(*this);
}

std::unique_ptr<EditedText::Listener> OwnText::listen(Changing changing) {
    return Ears<Changing>::add(changing_, std::move(changing));
}

std::unique_ptr<EditedText::Listener> OwnText::listen_after(std::function<void()> changed) {
    return Ears<Told>::add(after_, std::move(changed));
}

std::unique_ptr<EditedText::Listener> OwnText::listen_selection(std::function<void()> selected) {
    return Ears<Told>::add(selected_, std::move(selected));
}

} // namespace vermilion
