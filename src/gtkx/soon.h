// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Runs a function once, on the main loop's next pass, whatever GTK still has to lay out.

#pragma once

#include <glib.h>

#include <memory>

namespace vermilion::gtkx {

// As g_idle_add_once(), which waits until nothing else is left to do: after a large file has been
// opened GTK measures its lines for many seconds, and an answer to the person waited for that. The
// source's id, for g_source_remove(); `data` is not freed.
inline guint run_soon(GSourceOnceFunc run, gpointer data) {
    struct Call {
        GSourceOnceFunc run;
        gpointer data;
    };
    return g_idle_add_full(
        G_PRIORITY_DEFAULT,
        [](gpointer given) -> gboolean {
            const Call* call = static_cast<const Call*>(given);
            call->run(call->data);
            return G_SOURCE_REMOVE;
        },
        new Call{run, data}, [](gpointer given) { delete static_cast<Call*>(given); });
}

} // namespace vermilion::gtkx
