// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A call for when the main loop has nothing more urgent to do: the window has drawn, and the keys
// that came are answered.

#pragma once

#include <glib.h>

#include <functional>
#include <utility>

namespace vermilion {

class IdleCall {
public:
    IdleCall() = default;
    ~IdleCall() { stop(); }

    IdleCall(const IdleCall&) = delete;
    IdleCall& operator=(const IdleCall&) = delete;

    // Calls `run` once, in place of a call that still waits. It may start the next one, or destroy
    // this.
    void start(std::function<void()> run) {
        stop();
        run_ = std::move(run);
        source_ = g_idle_add(&IdleCall::on_idle, this);
    }

    void stop() {
        if (source_ != 0) {
            g_source_remove(source_);
            source_ = 0;
        }
    }

    // True while a call is waiting.
    bool pending() const { return source_ != 0; }

private:
    static gboolean on_idle(gpointer data) {
        auto* self = static_cast<IdleCall*>(data);
        self->source_ = 0;
        const std::function<void()> run = std::move(self->run_);
        run();
        return G_SOURCE_REMOVE;
    }

    guint source_ = 0;
    std::function<void()> run_;
};

} // namespace vermilion
