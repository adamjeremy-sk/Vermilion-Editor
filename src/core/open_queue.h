// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The line of files waiting to be opened, one at a time.

#pragma once

#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace vermilion {

// A state machine with no I/O: the caller opens the file that next() returns and calls
// finished() when that file is done (opened, refused, cancelled or failed).
class OpenQueue {
public:
    // Appends the paths in order, each marked with `remember`: whether the file goes on the list
    // of recent files when it opens (core/recent_files.h; the tabs reopened at a start do not).
    // Nothing starts.
    void push(const std::vector<std::string>& paths, bool remember = true);

    // The next path, which marks the queue busy; nothing while it is busy or empty.
    std::optional<std::string> next();

    // The file that next() returned is done: the queue is no longer busy. Does nothing when it
    // is not busy.
    void finished();

    // Forgets the waiting paths. A file that is running stays busy until finished().
    void clear();

    bool busy() const { return busy_; }

    // The mark that the running file (the one next() returned last) was pushed with; false when
    // the queue is not busy.
    bool remember() const { return busy_ && remember_; }

    // How many paths wait (the running one is not counted).
    std::size_t pending() const { return pending_.size(); }

private:
    struct Waiting {
        std::string path;
        bool remember = true;
    };

    std::deque<Waiting> pending_;
    bool busy_ = false;
    bool remember_ = false; // the mark of the running file
};

} // namespace vermilion
