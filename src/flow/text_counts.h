// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The words, characters and lines of the document at hand and of what is selected in it.

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "core/text_words.h"
#include "flow/background_task.h"
#include "flow/glib_timer.h"
#include "text/own_text.h"

namespace vermilion {

// Counts while somebody looks (set_wanted), on a worker thread, and again after every edit and
// change of the selection. Main loop only.
class TextCounts {
public:
    // `changed` is called when document() or selection() may be another.
    explicit TextCounts(std::function<void()> changed);

    TextCounts(const TextCounts&) = delete;
    TextCounts& operator=(const TextCounts&) = delete;

    // The text that is counted from now on, which this object keeps; null for none. The same one
    // again changes nothing.
    void follow(std::shared_ptr<OwnText> text);
    void set_wanted(bool wanted);

    // Nothing until it is counted for the first time; while it is counted again the last count.
    const std::optional<TextCount>& document() const { return document_; }
    // Nothing without a selection.
    const std::optional<TextCount>& selection() const { return selection_; }

private:
    // One of the two counts, with the pause before it and the thread that makes it.
    struct Count {
        GlibTimer soon;
        std::unique_ptr<BackgroundScope> scope;

        void stop() {
            soon.stop();
            scope.reset();
        }
    };
    void count_document(unsigned wait_ms);
    void count_selection(unsigned wait_ms);
    void count(Count& count, unsigned wait_ms, bool selected, std::optional<TextCount>& result);

    std::function<void()> changed_;
    bool wanted_ = false;
    std::shared_ptr<OwnText> text_;
    std::unique_ptr<EditedText::Listener> edited_;
    std::unique_ptr<EditedText::Listener> selected_;
    std::optional<TextCount> document_;
    std::optional<TextCount> selection_;
    Count counting_document_;
    Count counting_selection_;
};

} // namespace vermilion
