// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Who waits for the text of a clipboard, and who gets an answer that comes.

#pragma once

#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <string>

#include "flow/glib_timer.h"

namespace vermilion {

// What came of asking a clipboard for its text.
struct ClipboardText {
    std::optional<std::string> text; // nothing when it has none, or did not answer
    bool silent = false;             // the program that owns it did not answer in time
};

// GTK 4.14 on X11 gives an answer of the clipboard to the reader that has waited longest, whoever
// asked for it: after one owner that never answered, every reader got the text meant for the next.
// So the readers are not told apart: an answer goes to the wish that has waited longest and is
// still wanted. A wish is no longer wanted when its time is over, or when the clipboard got another
// owner since: then its answer, if one ever comes, is another text than the person saw. Main loop
// only.
class TextWishes {
public:
    using Done = std::function<void(const ClipboardText&)>;

    static constexpr unsigned kLimitMs = 5000;

    explicit TextWishes(unsigned limit_ms = kLimitMs) : limit_ms_(limit_ms) {}

    TextWishes(const TextWishes&) = delete;
    TextWishes& operator=(const TextWishes&) = delete;

    void ask(Done done);
    // An answer begins: whom it is for; empty when nobody waits for it any more.
    Done take();
    // The clipboard has another owner: whoever waits is told that there is no text.
    void owner_changed();
    bool empty() const { return waiting_.empty(); }

private:
    struct Wish {
        Done done;
        std::unique_ptr<GlibTimer> timer;
    };

    unsigned limit_ms_;
    std::list<Wish> waiting_; // the one that has waited longest first
};

} // namespace vermilion
