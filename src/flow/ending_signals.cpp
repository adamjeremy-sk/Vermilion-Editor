// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Takes the signals, tells the main loop, and has an alarm end what does not answer.

#include "flow/ending_signals.h"

#include <glib-unix.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <utility>

namespace vermilion {

namespace {

std::atomic<int> told_at{-1}; // the pipe's end to write to

// Nothing but what a signal's handler may call. The handler is gone after its first call
// (SA_RESETHAND), and nobody handles the alarm: each ends the program.
void on_signal(int number) {
    const int error = errno;
    ::alarm(EndingSignals::kMostSeconds);
    const auto told = static_cast<unsigned char>(number);
    static_cast<void>(::write(told_at.load(), &told, 1) == 1);
    errno = error;
}

} // namespace

EndingSignals::EndingSignals(std::function<void()> last) : last_(std::move(last)) {
    if (g_unix_open_pipe(ends_, FD_CLOEXEC, nullptr) == FALSE) {
        return; // they end the program as before
    }
    g_unix_set_fd_nonblocking(ends_[0], TRUE, nullptr);
    g_unix_set_fd_nonblocking(ends_[1], TRUE, nullptr);
    told_at = ends_[1];
    source_ = g_unix_fd_add_full(G_PRIORITY_HIGH, ends_[0], G_IO_IN, &EndingSignals::on_told, this,
                                 nullptr);
    constexpr std::array<int, 3> numbers = {SIGTERM, SIGHUP, SIGINT};
    for (std::size_t i = 0; i < taken_.size(); ++i) {
        Taken& one = taken_[i];
        one.number = numbers[i];
        if (::sigaction(one.number, nullptr, &one.before) != 0 ||
            one.before.sa_handler == SIG_IGN) {
            continue;
        }
        struct sigaction own {};
        own.sa_handler = &on_signal;
        own.sa_flags = SA_RESTART | static_cast<int>(SA_RESETHAND);
        sigemptyset(&own.sa_mask);
        one.set = ::sigaction(one.number, &own, nullptr) == 0;
    }
}

EndingSignals::~EndingSignals() {
    for (const Taken& one : taken_) {
        if (one.set) {
            ::sigaction(one.number, &one.before, nullptr);
        }
    }
    if (source_ != 0) {
        g_source_remove(source_);
    }
    told_at = -1;
    for (const int end : ends_) {
        if (end != -1) {
            ::close(end);
        }
    }
}

gboolean EndingSignals::on_told(gint fd, GIOCondition /*condition*/, gpointer self) {
    unsigned char number = 0;
    if (::read(fd, &number, 1) != 1) {
        return G_SOURCE_CONTINUE;
    }
    static_cast<EndingSignals*>(self)->last_();
    ::signal(number, SIG_DFL);
    ::raise(number);
    return G_SOURCE_CONTINUE;
}

} // namespace vermilion
