// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The bracket at the cursor and the one that belongs to it.

#pragma once

#include <gtk/gtk.h>

#include "ui/glib_timer.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// Finds the pair of the bracket behind `at` ("(", "[", "{", "<" or one that closes), or else of the
// one before it, in the same line. Brackets in a comment or a string belong to others of the same
// one. False when there is none within kBracketReach characters.
bool find_bracket_pair(GtkTextBuffer* buffer, const GtkTextIter& at, GtkTextIter* bracket,
                       GtkTextIter* other);
inline constexpr int kBracketReach = 10000;

// Shades the pair at the cursor, in the scheme's style "bracket-match", soon after the cursor or
// the text has come to rest. The tag it needs is in the buffer's table while it is on and a pair
// was found. Main loop only.
class BracketShade {
public:
    // `buffer` is borrowed and outlives this object.
    explicit BracketShade(GtkTextBuffer* buffer);

    void set_on(bool on);
    bool on() const { return on_; }
    // After a change of the buffer's scheme (ui/text_colours.h).
    void restyle();

    // How long the cursor has to rest, in milliseconds.
    static constexpr unsigned kRestMs = 50;

private:
    void rest();
    void update();
    void take_off();
    void shade(const GtkTextIter& at);

    GtkTextBuffer* buffer_;
    GtkTextTag* tag_ = nullptr; // the table's
    bool on_ = false;
    GlibTimer timer_;
    gtkx::SignalConnection moved_;
    gtkx::SignalConnection changed_;
};

} // namespace vermilion::ui
