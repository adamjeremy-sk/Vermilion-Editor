// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A question that comes up under somebody's hands is not answered by what they were typing.

#pragma once

#include <gtk/gtk.h>

namespace vermilion::ui {

// The keys that a new window does not take: each one until this long after it was shown, or after
// the one before. So whoever types on answers nothing, and whoever has read it can use every key.
inline constexpr unsigned kEarlyKeysMs = 500;

// Escape always goes through: it is the answer that changes nothing. The window is borrowed.
void ignore_early_keys(GtkWindow* window);

// The windows over `parent` that have come since `before` was taken: GTK shows its own questions
// without saying in which window. A list of borrowed windows.
class NewWindows {
public:
    NewWindows();
    ~NewWindows();
    NewWindows(const NewWindows&) = delete;
    NewWindows& operator=(const NewWindows&) = delete;
    // The one over `parent`, or null.
    GtkWindow* over(GtkWindow* parent) const;

private:
    GList* before_;
};

} // namespace vermilion::ui
