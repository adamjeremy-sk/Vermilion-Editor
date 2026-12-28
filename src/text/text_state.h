// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A whole text as it is at one moment. It never changes: an edit makes another one, which shares
// all that is the same.

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace vermilion {

// The text is UTF-8 and lies in many small pieces, the leaves of a balanced tree whose nodes know
// how many characters and line breaks are below them. So a place or a line is found, and an edit
// made, in a few steps however long the text is, and a copy costs nothing: Undo keeps one for each
// step (UndoSteps), and a search, a save or a recovery copy reads its own on any thread while
// somebody goes on typing. Two that came from one another hold twice only the pieces that differ.
//
// A place is the number of characters before it, from 0 to characters(); a line ends with an LF
// and nothing else. A place outside the text is taken for the nearer end. Every function may be
// called from any thread.
class TextState {
public:
    TextState() = default; // empty
    // `text` is valid UTF-8.
    explicit TextState(std::string_view text);

    int characters() const;
    std::size_t bytes() const;
    // How many lines there are: one more than line breaks.
    int lines() const;

    std::string all() const;
    // The characters from `from` up to `to`.
    std::string piece(int from, int to) const;
    // Gives them to `take` in order, one part after the other, without a copy; a part ends between
    // two characters. Until `take` says false.
    void read(int from, int to, const std::function<bool(std::string_view)>& take) const;

    // The line of a place, from 0, and the first place of a line; characters() when there is no
    // such line.
    int line_of(int at) const;
    int line_start(int line) const;
    bool starts_line(int at) const;

    // The text with `with`, valid UTF-8, in the place of the characters from `from` up to `to`.
    TextState replaced(int from, int to, std::string_view with) const;

    // Whether both are the same one: not another that happens to have the same characters.
    bool same_as(const TextState& other) const { return root_ == other.root_; }

    // For the tests: whether the tree is as it is meant to be.
    bool sound() const;

private:
    struct Node;
    using Link = std::shared_ptr<const Node>;
    struct Tree; // what is done with nodes

    explicit TextState(Link root) : root_(std::move(root)) {}

    Link root_; // null for an empty text
};

} // namespace vermilion
