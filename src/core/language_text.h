// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The patterns of a language file as they are written: their options, the patterns that they
// include by name, and the lists of keywords.

#pragma once

#include <optional>
#include <string>
#include <unordered_map>

#include "core/markup.h"
#include "core/result.h"

namespace vermilion {

class LanguageText {
public:
    struct Options {
        bool caseless = false;
        bool extended = false;
        bool same_names = false;
    };
    struct Patterns {
        std::optional<std::string> match;
        std::optional<std::string> start;
        std::optional<std::string> end;
    };

    // `named` are the patterns with a name so far, of every file ("c:escape"); it stays the
    // caller's and grows. `language` is the id of this file.
    LanguageText(const std::unordered_map<std::string, std::string>& named, std::string language)
        : named_(named), language_(std::move(language)) {}

    // `options` with what the attributes of `node` say.
    static Options options_of(const MarkupNode& node, Options options);

    // What a word is made of, for \%[ and \%] and around keywords: \b without it.
    void set_word_characters(const std::string& set);

    // `text` with everything that it names put in, ready to be compiled; `grouped` when it is to be
    // a part of another.
    Result<std::string> expand(const std::string& text, const Options& options, bool grouped) const;

    // The patterns of a <context>.
    Result<Patterns> patterns_of(const MarkupNode& node) const;

    Options options; // where an element says nothing

private:
    const std::unordered_map<std::string, std::string>& named_;
    std::string language_;
    std::string word_starts_ = "\\b";
    std::string word_ends_ = "\\b";
};

} // namespace vermilion
