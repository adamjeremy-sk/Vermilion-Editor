// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text of a clipboard, read by us and not by GTK.

#pragma once

#include <gtk/gtk.h>

#include <functional>

#include "flow/text_wishes.h"

namespace vermilion::ui {

// Whether the clipboard offers text.
bool clipboard_has_text(GdkClipboard* clipboard);

// Reads the text of the clipboard: UTF-8, up to a NUL if there is one. `done` runs once: at once
// for a text that this program copied, or else from the main loop; with nothing when there is no
// text, and why (ClipboardMiss); silent is an owner that has not answered, or has stopped in the
// middle, for TextWishes::kLimitMs. A large text may take longer as long as more of it comes.
void read_clipboard(GdkClipboard* clipboard, TextWishes::Done done);

// Makes Paste of a class of text views read the clipboard this way, by whichever way it is asked
// for. GTK's own puts every pasted text into a buffer that it never frees (3.5 times the size of
// the text), has no limit, and lets a text that comes late go into the document that waited first.
// For class_init. It goes where the cursor was, and in the place of what was selected, when
// it was asked for, however late it comes.
void paste_plain_text(GtkTextViewClass* klass);

// The same for a click with the middle button: the primary selection, at the place of the click.
// For each view; the gesture goes with it.
void add_middle_click(GtkTextView* view);

// `listener` hears of every paste of a text that was offered and did not come, and why; empty for
// nobody.
void listen_for_missed_pastes(std::function<void(ClipboardMiss)> listener);
// For who pastes: tells the listener, if there is one.
void tell_missed_paste(ClipboardMiss miss);

} // namespace vermilion::ui
