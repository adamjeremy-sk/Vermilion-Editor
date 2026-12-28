// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// All the states that a text has been in, and the way from one to another.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "text/edited_text.h"
#include "text/text_state.h"

namespace vermilion {

// At `at`, `removed` characters went and `added` ones came.
struct TextChange {
    int at = 0;
    int removed = 0;
    int added = 0;

    bool operator==(const TextChange& other) const {
        return at == other.at && removed == other.removed && added == other.added;
    }
};

// Every step keeps the state after it, whole (TextState shares what is the same), with a note of
// what it changed, which serves those who follow the text and not to bring it back. Adam, 27
// December 2026: speed goes before memory here, so Undo holding much after long work is by design.
//
// The states are a tree: who undoes and then writes something else begins a branch, and what was
// undone stays in its own. Undo goes to the state before; Redo to the one after it that was left
// last.
class TextHistory {
public:
    // Nothing but this state, with a number that none had before.
    void begin(TextState state);

    // A step was made from the current state to `state`, by `changes` in their order. `before` and
    // `after` are what was selected.
    void add(TextState state, std::vector<TextChange> changes, TextSelection before,
             TextSelection after);
    // The last step went on: it leads to `state` now. Only right after an add().
    void extend(TextState state, TextChange change, TextSelection after);

    bool can_undo() const { return steps_[current_].before != kNone; }
    bool can_redo() const { return steps_[current_].next != kNone; }

    // What to tell, in order, and what there is then.
    struct Way {
        std::vector<TextChange> changes;
        TextState state;
        TextSelection selection;
    };
    // Goes there. Only when it can.
    Way undo();
    Way redo();

    // Of the current state; two states never have the same.
    std::uint64_t number() const { return steps_[current_].number; }
    std::size_t states() const { return steps_.size(); }

private:
    static constexpr std::size_t kNone = static_cast<std::size_t>(-1);
    // A state, and the step that led to it.
    struct Step {
        TextState state;
        std::uint64_t number = 0;
        std::size_t before = kNone; // the state it was made from
        std::size_t next = kNone;   // where Redo goes
        std::vector<TextChange> changes;
        TextSelection selected_before;
        TextSelection selected_after;
    };

    std::vector<Step> steps_{1};
    std::size_t current_ = 0;
    std::uint64_t last_number_ = 0;
};

} // namespace vermilion
