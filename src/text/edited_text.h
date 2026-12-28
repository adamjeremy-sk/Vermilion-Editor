// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What code that works on an open text may ask of it, whoever keeps it.

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text/text_state.h"

namespace vermilion {

// What is selected: from the anchor to the cursor, whichever comes first; nothing when they are
// the same place.
struct TextSelection {
    int anchor = 0;
    int cursor = 0;

    int start() const { return std::min(anchor, cursor); }
    int end() const { return std::max(anchor, cursor); }
    bool empty() const { return anchor == cursor; }
    bool operator==(const TextSelection& other) const {
        return anchor == other.anchor && cursor == other.cursor;
    }
};

// A text that is being edited. A place in it is the number of characters before it, from 0 to
// characters(); the text is UTF-8 and every line but the last ends with an LF. Nothing here is
// about the screen: what is in view, drawn or folded is asked elsewhere. Main loop only.
class EditedText {
public:
    virtual ~EditedText() = default;

    virtual int characters() const = 0;
    virtual std::string all() const = 0;
    // The characters from `from` up to `to`.
    virtual std::string piece(int from, int to) const = 0;
    // Whether a line begins at the place.
    virtual bool starts_line(int at) const = 0;
    // The line of the place, counted from 0.
    virtual int line_of(int at) const = 0;
    // The first place of the line, or characters() when there is no such line.
    virtual int line_start(int line) const = 0;

    // How many times another text has come in the place of the whole: by a load, by reading the
    // file again, and by an Undo or a Redo that goes behind one. Whoever keeps a place in the text
    // and finds another number has lost it: what is told of such a change says nothing of where the
    // old characters went.
    virtual std::uint64_t exchanged() const = 0;

    // Both ends stay with their text through every change; what is put in at one comes before it.
    virtual TextSelection selection() const = 0;
    virtual void select(TextSelection selection) = 0;

    // Puts `with` in the place of the characters from `from` up to `to`; either may be nothing.
    virtual void replace(int from, int to, std::string_view with) = 0;

    // The same, for many small changes that are made at once: `parts` says what they are, in order,
    // each as if those before it were made. Whoever follows the text is told of them one by one,
    // and so is an Undo.
    virtual void replace_parts(int from, int to, std::string_view with,
                               const std::vector<TextChange>& parts) = 0;

    // Everything between the two is one step of Undo; a pair may lie inside another.
    virtual void begin_step() = 0;
    virtual void end_step() = 0;

    // While what this gives is kept, nobody outside the text is told what is selected; when it
    // goes they are told once, as it is then. For a step of many edits, and for one that selects
    // something else at its end. It must not outlive the text.
    class Hush {
    public:
        virtual ~Hush() = default;
    };
    virtual std::unique_ptr<Hush> hush() = 0;

    // Is told of every change before it is made, whoever makes it: at `at`, `removed` characters
    // go and `added` ones come. A replacement may be told as two changes. An Undo tells its
    // changes one after the other, each as if those before it were made, and only then makes them
    // all. So the listener must not ask the text for anything, nor change it. It goes with what
    // listen() gives, which must not outlive the text.
    using Changing = std::function<void(int at, int removed, int added)>;
    class Listener {
    public:
        virtual ~Listener() = default;
    };
    virtual std::unique_ptr<Listener> listen(Changing changing) = 0;
};

} // namespace vermilion
