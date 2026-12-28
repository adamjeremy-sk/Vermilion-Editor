// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The contexts of a language inside each other, as a text opens them, and what can end each one.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/language.h"

namespace vermilion {

// The patterns that are put together while a text is read, by their text: contexts at several
// places have them in common, and a large one takes a while to compile. A text can ask for any
// number of them (each here-document of a shell script has an end of its own), so the store lets go
// of all it has when it has grown too large, and what is still needed is compiled again.
class PatternStore {
public:
    explicit PatternStore(bool trusted) : trusted_(trusted) {}

    // Null when the text is no pattern, or a too long one.
    PatternPtr get(const std::string& text, bool anchored);
    // The patterns of a language that is not trusted took too long to compile: there are no more.
    bool exhausted() const { return exhausted_; }
    // What the reading of a text keeps for good, the contexts and the states, has one limit for a
    // language: a file of brackets in ever new nests took 1,100 times its size. False when these
    // bytes are too many; what is known already is used on, and nothing new is told apart.
    bool may_keep(std::size_t bytes) {
        constexpr std::size_t kMostKept = 100000000;
        if (kept_ + bytes > kMostKept) {
            return false;
        }
        kept_ += bytes;
        return true;
    }

private:
    bool trusted_;                                           // LanguagePattern::make()
    std::unordered_map<std::string, PatternPtr> by_text_[2]; // [1]: the anchored ones
    std::size_t bytes_ = 0;
    std::size_t kept_ = 0;
    std::int64_t spent_us_ = 0;
    bool exhausted_ = false;
};

// A definition at one place: inside its parent, and, where its end depends on its start, after one
// matched text. There is one object for each place, so two places are compared by their address.
class HighlightContext {
public:
    // `patterns` belongs to the caller and outlives it.
    HighlightContext(HighlightContext* parent, const ContextDefinition& definition,
                     PatternStore* patterns);

    HighlightContext(const HighlightContext&) = delete;
    HighlightContext& operator=(const HighlightContext&) = delete;

    // What `child` is inside this one; null when no more are kept. The start of the child has just
    // matched.
    HighlightContext* inside(const ContextChild& child);

    const ContextDefinition& definition() const { return definition_; }
    HighlightContext* parent() const { return parent_; }
    int depth() const { return depth_; }
    const std::string& style() const { return style_; } // "" for none

    // Null when nothing in the text ends it. Nothing ends the outermost one, the language itself,
    // whatever its file says: with it gone nothing would be open (a file of one's own crashed the
    // editor).
    PatternPtr end() const;
    // Finds the next place where something can start or end; null when there is no such pattern,
    // and every place has to be tried.
    PatternPtr any();
    // The contexts around it whose end also ends this one, from the outside in.
    const std::vector<HighlightContext*>& enders() const { return enders_; }

    bool can_be_ended() const { return can_be_ended_; }
    bool ends_parent() const { return ends_parent_; }
    bool ends_at_line_end() const { return ends_at_line_end_; }

private:
    bool extends_parent() const;
    const std::string* end_text() const;
    std::string any_text() const;

    const ContextDefinition& definition_;
    HighlightContext* parent_;
    PatternStore* patterns_;
    int depth_ = 0;
    std::string style_;
    bool no_styles_ = false; // nor has anything inside it
    bool all_extend_ = false;
    bool can_be_ended_ = false;
    bool ends_parent_ = false;
    bool ends_at_line_end_ = false;
    bool no_any_ = false;
    // The end that takes up what the start has matched, and its pattern while the store has it.
    std::string own_end_text_;
    mutable std::weak_ptr<const LanguagePattern> own_end_;
    std::weak_ptr<const LanguagePattern> any_;
    std::vector<HighlightContext*> enders_;
    // By the definition and, where it matters, by what its start has matched.
    std::map<std::pair<const ContextDefinition*, std::string>, std::unique_ptr<HighlightContext>>
        children_;
};

} // namespace vermilion
