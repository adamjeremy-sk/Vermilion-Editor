// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The words, characters and lines of the document at hand and of what is selected in it.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <optional>
#include <vector>

#include "core/text_words.h"
#include "ui/glib_timer.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// Counts while somebody looks (set_wanted), a slice at a time between other work, so that a large
// document does not stop the window, and again after every edit and change of the selection. Main
// loop only.
class TextCounts {
public:
    // `changed` is called when document() or selection() may be another.
    explicit TextCounts(std::function<void()> changed);

    TextCounts(const TextCounts&) = delete;
    TextCounts& operator=(const TextCounts&) = delete;

    // The text that is counted from now on; null for none. The same one again changes nothing.
    void follow(GtkTextBuffer* buffer);
    void set_wanted(bool wanted);

    // Nothing until it is counted for the first time; while it is counted again the last count.
    const std::optional<TextCount>& document() const { return document_; }
    // Nothing without a selection.
    const std::optional<TextCount>& selection() const { return selection_; }

private:
    // A part of the text that is being counted: the characters from `at` to `end`.
    struct Part {
        WordCounter counter;
        int at = 0;
        int end = 0;
    };

    void count_document(unsigned wait_ms);
    void count_selection(unsigned wait_ms);
    bool step(Part& part) const;
    void work();

    std::function<void()> changed_;
    bool wanted_ = false;
    gtkx::ObjectPtr<GtkTextBuffer> buffer_;
    std::vector<gtkx::SignalConnection> signals_;
    std::optional<TextCount> document_;
    std::optional<TextCount> selection_;
    std::optional<Part> counting_document_;
    std::optional<Part> counting_selection_;
    GlibTimer document_soon_;
    GlibTimer selection_soon_;
    GlibTimer next_; // the next slice
};

} // namespace vermilion::ui
