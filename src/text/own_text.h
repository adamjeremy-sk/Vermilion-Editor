// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text of an open document: what is written, what is selected, and every step back.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text/edited_text.h"
#include "text/text_history.h"
#include "text/text_state.h"

namespace vermilion {

// Every CR LF and every lone CR made one LF.
std::string with_line_feeds(std::string_view text);

// Its lines end with LF alone: what is put in with other line ends gets that.
//
// Everybody who has to do with the document works on the one of these, on the main loop; whoever
// needs more time takes its state() and reads that on another thread.
//
// A step of Undo is what lies between begin_step() and end_step(), or a single replace(), or what
// type() and rub_out() put together: a word with the blanks behind it. Undo goes back to the text
// and the selection from before the step, however large it was, without playing anything back;
// who follows the changes is told of each.
class OwnText : public EditedText {
public:
    OwnText();
    ~OwnText() override;

    OwnText(const OwnText&) = delete;
    OwnText& operator=(const OwnText&) = delete;

    const TextState& state() const { return state_; }
    // Another number for each state; an Undo gives the number that state had. While a step is open
    // it is the one from before.
    std::uint64_t number() const { return history_.number(); }
    bool stepping() const { return depth_ > 0; }

    // Another text, valid UTF-8, with nothing to undo and the cursor at its start: a document that
    // is opened.
    void load(std::string_view text) { load_state(TextState(text)); }
    void load_state(TextState text); // the same with one that is made already
    // The file has another text now: a step of Undo, with the cursor at the start. False when it is
    // the same text, which changes nothing.
    bool read_again(TextState text);
    std::uint64_t epoch() const { return history_.epoch(); } // TextHistory::epoch()

    std::uint64_t exchanged() const override { return exchanged_; }

    int characters() const override { return state_.characters(); }
    std::string all() const override { return state_.all(); }
    std::string piece(int from, int to) const override { return state_.piece(from, to); }
    bool starts_line(int at) const override { return state_.starts_line(at); }
    int line_of(int at) const override { return state_.line_of(at); }
    int line_start(int line) const override { return state_.line_start(line); }
    TextSelection selection() const override { return selection_; }
    void select(TextSelection selection) override;
    void replace(int from, int to, std::string_view with) override;
    void replace_parts(int from, int to, std::string_view with,
                       const std::vector<TextChange>& parts) override;
    void begin_step() override;
    void end_step() override;
    std::unique_ptr<Hush> hush() override;
    std::unique_ptr<Listener> listen(Changing changing) override;

    // What the keyboard puts in the place of the selection, or of `over` characters behind the
    // cursor when nothing is selected.
    void type(std::string_view text, int over = 0);
    // What Backspace and Delete take away: from `from` up to `to`, beside the cursor.
    void rub_out(int from, int to);
    // The next type() or rub_out() is a step of its own: the cursor was moved, or time went by.
    void part_steps() { run_ = Run::None; }

    // They do nothing while a step is open.
    bool can_undo() const { return depth_ == 0 && history_.can_undo(); }
    bool can_redo() const { return depth_ == 0 && history_.can_redo(); }
    void undo();
    void redo();
    const TextHistory& history() const { return history_; }

    // The text is as it was at the last mark_saved(), or load(). An Undo can bring that back.
    bool modified() const { return !changes_.empty() || history_.number() != saved_; }
    void mark_saved();

    // What the news of listen_after() is about, while it is told.
    enum class Cause { Edit, Undo, Redo, Load };
    Cause cause() const { return cause_; }
    // Told after every edit outside a step, every step, Undo, Redo and load(): the text is another
    // one. And when something else is selected, or the cursor is elsewhere, but not during a hush.
    std::unique_ptr<Listener> listen_after(std::function<void()> changed);
    std::unique_ptr<Listener> listen_selection(std::function<void()> selected);

private:
    template <typename Call>
    class Ears; // who listens to one kind of news
    using Told = std::function<void()>;
    enum class Run { None, Typing, Back, Forward };

    bool may_change() const;
    TextChange change(int from, int to, std::string_view with);
    bool joins(Run run, int at, bool blank, bool breaks) const;
    void run_on(Run run, int from, int to, std::string_view with, bool blank, bool breaks);
    void go_to(const TextHistory::Way& way, Cause cause);
    void tell_after(TextSelection before, Cause cause = Cause::Edit);
    void tell_selection();

    TextState state_;
    TextSelection selection_;
    TextHistory history_;
    std::uint64_t saved_ = 0;
    std::uint64_t exchanged_ = 0;
    Cause cause_ = Cause::Edit;
    int depth_ = 0;                   // of begin_step()
    std::vector<TextChange> changes_; // of the step that is open
    TextSelection step_selection_;    // from before it
    Run run_ = Run::None;             // what the last step was, if the next may join it
    int run_at_ = 0;                  // where that would have to go on
    int run_length_ = 0;
    bool run_blank_ = false; // it ended with a blank
    int hushes_ = 0;
    bool unsaid_ = false; // the selection is another one since they began
    std::shared_ptr<Ears<Changing>> changing_;
    std::shared_ptr<Ears<Told>> after_;
    std::shared_ptr<Ears<Told>> selected_;
};

} // namespace vermilion
