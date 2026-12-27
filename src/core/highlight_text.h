// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Follows a text while it changes: for each line, what the lines before it left open, and whether
// the line is shown as it should be.

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/highlight_line.h"

namespace vermilion {

// Eight bytes for a line, whatever stands in it: its styles are worked out when they are asked for.
class HighlightText {
public:
    // The text of a line, without its line break.
    using LineText = std::function<std::string(int line)>;

    // `highlighter` may serve any number of texts, one after the other: on the main thread.
    HighlightText(std::shared_ptr<LineHighlighter> highlighter, int lines, LineText text);

    const LineHighlighter& highlighter() const { return *highlighter_; }
    int lines() const { return static_cast<int>(states_.size()); }

    // The lines from `first` on changed: `removed` of them are gone and `added` stand there now.
    // Typing in a line is one removed and one added.
    void changed(int first, int removed, int added);

    // The lines read so far: those before known() can be asked for their styles.
    int known() const { return known_; }
    bool complete() const { return known_ == lines(); }
    // Reads on, until known() is past `line` or `go_on` says no; it is asked after each line.
    void read_past(int line, const std::function<bool()>& go_on);

    // The styles of a known line.
    void looks(int line, LineLooks* out);

    // Whether a known line is shown otherwise than its styles are now. The caller shows them and
    // says so.
    bool stale(int line) const;
    void set_shown(int line);
    // Whether a line was never shown with its styles, so that there is nothing to take off.
    bool bare(int line) const { return shown_[static_cast<std::size_t>(line)] == kBare; }
    // The styles were taken off every line.
    void nothing_shown();

    // The lines, from `first` up to `last`, that read_past() found to start with something else
    // open than before; since the last time it was asked. False when there are none.
    bool take_reread(int* first, int* last);

private:
    static constexpr LineState kChanged = -1; // no state of a line: it has to be shown again
    static constexpr LineState kBare = -2;

    LineState read_line(int line, LineLooks* out);

    // A line of more bytes is not read twice, for the state after it and then for its styles.
    static constexpr std::size_t kLongLine = 4096;

    std::shared_ptr<LineHighlighter> highlighter_;
    LineText text_;
    std::vector<LineState> states_; // at the start of each line; right before known_
    std::vector<LineState> shown_;  // the state with which the line is shown, or none
    int known_ = 1;                 // the first line starts with nothing open
    // From here to there, each state still follows from the one before it: when the reading comes
    // to one of them and finds the same state, everything up to the end is right again.
    int kept_from_ = 0;
    int kept_to_ = 0;
    LineLooks long_looks_; // of this line, the last long one that was read,
    int long_line_ = -1;
    LineState long_state_ = kChanged; // when it began with this state
    int reread_from_ = 0;             // for take_reread()
    int reread_to_ = 0;
};

} // namespace vermilion
