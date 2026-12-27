// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A call for after the next drawing: the window has drawn, and the keys that came are answered.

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
        source_ = g_idle_add_full(kAfterDrawing, &IdleCall::on_idle, this, nullptr);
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
    // One step behind GTK's drawing (120) and before its measuring of lines (125), which takes
    // seconds with a long text: at the usual priority this would wait for the end of that.
    static constexpr int kAfterDrawing = G_PRIORITY_HIGH_IDLE + 21;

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
