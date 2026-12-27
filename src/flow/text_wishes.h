// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Who waits for the text of a clipboard, and who gets an answer that comes.

#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "flow/glib_timer.h"

namespace vermilion {

// Why a clipboard that was asked for its text gave none.
enum class ClipboardMiss {
    NoText,  // it offers none
    Silent,  // the program that owns it did not answer in time
    Broken,  // it offered one, but it did not come whole, or is not valid
    Changed, // something else was copied before it came
    Locked,  // it came while the document could not be edited
};

// What came of asking a clipboard for its text.
struct ClipboardText {
    std::optional<std::string> text;
    ClipboardMiss miss = ClipboardMiss::NoText; // when there is no text
};

// On X11 nothing says who has answered: GTK 4.14 gives each answer to the reader that has waited
// longest. A program that is slow, or stopped, may own the clipboard when it is read, and answer
// when another one owns it, or never. So the readers are not told apart, but counted. While k of
// them were asked of an earlier owner, at most k answers are its: a text is the present owner's
// once it has come k + 1 times, and until then the clipboard is read again. As a rule k is 0.
// Elsewhere each reader gets its own answer (`exact`). A wish waits for `limit_ms` at most, from
// the last sign of life. Main loop only.
class TextWishes {
public:
    using Done = std::function<void(const ClipboardText&)>;

    static constexpr unsigned kLimitMs = 5000;

    // `read` begins one reading of the clipboard, which ends with answered() or unwanted().
    TextWishes(std::function<void()> read, bool exact, unsigned limit_ms = kLimitMs)
        : read_(std::move(read)), exact_(exact), limit_ms_(limit_ms) {}

    TextWishes(const TextWishes&) = delete;
    TextWishes& operator=(const TextWishes&) = delete;

    // The owners so far, counted. A reading notes it: with `exact` when it begins, else when the
    // first word of its answer comes.
    unsigned owner() const { return owner_; }
    bool exact() const { return exact_; }

    void ask(Done done);
    // A piece of an answer has come: the time limits begin anew.
    void heard();
    // An answer has come whole, or a reading failed; its first word came when `owner` was the
    // present one.
    void answered(unsigned owner, const ClipboardText& got);
    // A reading has ended that nobody waits for any more.
    void unwanted();
    // The clipboard has another owner, or none any more (the program ended): whoever waits is told.
    void owner_changed(bool none = false);
    bool empty() const { return waiting_.empty(); }

private:
    struct Wish {
        Done done;
        std::unique_ptr<GlibTimer> timer;
    };

    void begin();
    void limit(std::list<Wish>::iterator wish);
    void grant(const ClipboardText& got);

    std::function<void()> read_;
    bool exact_;
    unsigned limit_ms_;
    std::list<Wish> waiting_; // the one that has waited longest first
    unsigned owner_ = 0;
    std::size_t open_ = 0; // readings without an answer
    std::size_t old_ = 0;  // as many of them, at most, were asked of an earlier owner
    // How often each answer has come from the present owner or an earlier one; the text by its
    // length and hash.
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> seen_;
};

} // namespace vermilion
