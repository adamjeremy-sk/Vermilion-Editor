// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What is still to be done when the system asks the program to end.

#pragma once

#include <signal.h>

#include <array>
#include <functional>

#include <glib.h>

namespace vermilion {

// SIGTERM (a logout, a shutdown, `kill`, and what GLib raises when the session's bus has gone),
// SIGHUP (its terminal was closed) and SIGINT (Ctrl+C there) end the program at once by themselves.
// While this object lives, `last` runs first, from the main loop, and then the same signal ends
// the program as it would have: nothing is cleaned up and no question comes. A main loop that does
// not answer changes nothing of that: after kMostSeconds, or at a second one of the same signals,
// the program ends all the same. A signal that was ignored when the program started (nohup) stays
// so. One object at a time; main thread.
class EndingSignals {
public:
    static constexpr unsigned kMostSeconds = 5;

    explicit EndingSignals(std::function<void()> last);
    ~EndingSignals();

    EndingSignals(const EndingSignals&) = delete;
    EndingSignals& operator=(const EndingSignals&) = delete;

private:
    struct Taken {
        int number = 0;
        struct sigaction before {};
        bool set = false;
    };
    static gboolean on_told(gint fd, GIOCondition condition, gpointer self);

    std::function<void()> last_;
    std::array<Taken, 3> taken_;
    int ends_[2] = {-1, -1}; // a pipe: the signal's number goes through it
    guint source_ = 0;
};

} // namespace vermilion
