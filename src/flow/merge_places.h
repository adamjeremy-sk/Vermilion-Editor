// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The places of a document where a merge left both versions to choose from.

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/diff_engine.h"
#include "core/text_merge.h"
#include "text/edited_text.h"

namespace vermilion {

// Each place is known by its lines in the file's text, which does not change, and by its lines in
// the document, wherever they go. It is always whole lines: when an edit joins a line of it with
// one outside, that line belongs to it, and two places that share a line count as one. Lines typed
// right below a place are outside it, those typed at its start or in the place of its lines are in
// it, whole lines pasted at its start are not. Lines that are taken away are remembered, and belong
// to it again where they are put in.
//
// So a place may be in several parts, or stand behind one that it was before. A comparison, which
// goes through both texts in order, cannot show that: it then gets the part that it can show, or
// none, and never a line that is of another place; and the place is undecided as long as its lines
// are apart, whatever they say. When in doubt a place is undecided. Main loop only.
class MergePlaces {
public:
    // No places. `text` (borrowed) must outlive this object.
    explicit MergePlaces(EditedText& text) : text_(text) {}

    MergePlaces(const MergePlaces&) = delete;
    MergePlaces& operator=(const MergePlaces&) = delete;

    // The places are these from now on: `a` the lines of `theirs` (LF line endings), `b` those of
    // `text`, the whole document as it is.
    void set(std::shared_ptr<const std::string> theirs, const std::string& text,
             const std::vector<DiffPlace>& places);
    void clear();
    bool empty() const { return spots_.empty(); }

    // The text whose lines the places name.
    const std::shared_ptr<const std::string>& theirs() const { return theirs_; }

    // The places as lines of both texts, in order; `text` is the whole document now.
    std::vector<DiffPlace> now(const std::string& text);

    // How many of them still have other lines than the file has there.
    std::size_t undecided(const std::string& text);

    // Forgets place `index` of now().
    void decide(const std::string& text, std::size_t index);

    // Lines of a place that stand together.
    struct Part {
        int begin = 0; // in the document, in characters
        int end = 0;
        std::shared_ptr<const std::string> lines; // as they last were whole; null: never any
        bool touched = true;                      // by the changes since the last settle()
        bool gone = false;                        // so that nothing of the lines is left there
        bool loose = false;                       // and what stands there now was put in later
        int from = 0;                             // they stood so many characters behind `begin`
    };
    // Lines that were taken out of a place: they stood `from` characters behind `at`.
    struct Lost {
        std::shared_ptr<const std::string> lines;
        int at = 0;
        int from = 0;
    };
    struct Spot {
        LineSpan theirs;
        Part main;               // may be empty: the place is there all the same
        std::vector<Part> apart; // others, in order
        std::vector<Lost> lost;
        bool unsure = false; // other text came in the place of more than its lines
    };

    // The places as they are, to be brought back once the document has the same text again. To be
    // asked for after every step: what was cut in one and put in by another is found again then.
    struct State {
        std::shared_ptr<const std::string> theirs;
        std::vector<Spot> spots; // in the order of the file
    };
    State state();
    void restore(const State& state);

    // The places were `before` when `edit` was made in the document. By itself a place cannot
    // tell a line that came just before a place from one typed at its start, so the program's own
    // edits are followed here. `their_end`: the line of theirs() after the lines that the edit is
    // about, when it is about any.
    void follow(const State& before, const TextEdit& edit, std::optional<std::size_t> their_end);

private:
    // now(), and for each of its places the spots that it is made of.
    struct Group {
        DiffPlace place;
        std::size_t first = 0;
        std::size_t last = 0; // not included
        bool unsure = false;
    };
    std::vector<Group> groups(const std::string& text);
    void drop(std::size_t first, std::size_t last);
    void changing(int at, int removed, int added);
    void changing(Part& part, bool& unsure, int at, int removed, int added);
    // Brings the spots to the text as it is after the last step (merge_places_settle.cpp).
    void settle();
    class Settle;
    // Which spots a comparison can show as they stand, and which are out of order.
    struct Order {
        std::vector<char> shown;
        std::vector<char> crossed;
    };
    Order order() const;

    EditedText& text_;
    std::unique_ptr<EditedText::Listener> changes_; // while there are any
    std::shared_ptr<const std::string> theirs_;
    std::vector<Spot> spots_; // in the order of the file
    // What the changes since the last settle() put in lies between the two.
    bool changed_ = false;
    bool took_ = false; // they took something away, too
    int came_from_ = 0;
    int came_to_ = 0;
};

} // namespace vermilion
