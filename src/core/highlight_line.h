// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Works out the styles of a line from its text and from what the line before it left open.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/highlight_context.h"
#include "core/language.h"

namespace vermilion {

// What is open at the start of a line, as a number: the same number, the same contexts.
using LineState = int;
constexpr LineState kFirstLine = 0;

// Styles over each other, as a number: 0 for none.
using LookId = int;

struct LineLooks {
    struct Look {
        int start = 0; // in bytes; none goes over another, and what has no style has no Look
        int end = 0;
        LookId look = 0;
    };
    struct Classes {
        int start = 0;
        int end = 0;
        std::uint8_t classes = 0; // of LanguageClass
    };
    // The most parts of a line that have a look: the rest is shown plain. GTK takes a tenth of a
    // second for so many, and a minute for 40,000.
    static constexpr std::size_t kMostLooks = 2000;
    std::vector<Look> looks;
    std::vector<Classes> classes;
    bool gave_up = false; // it took too much work: its rest has the style of what was open there
};

class LineHighlighter {
public:
    explicit LineHighlighter(std::shared_ptr<const Language> language);
    ~LineHighlighter();

    LineHighlighter(const LineHighlighter&) = delete;
    LineHighlighter& operator=(const LineHighlighter&) = delete;

    const Language& language() const { return *language_; }
    // Whether it gave up for good: the patterns of a file that does not come with the program took
    // too long in line after line. No line has any style from then on.
    bool stopped() const { return slow_lines_ >= kMostSlowLines || patterns_.exhausted(); }

    // Reads `line` (UTF-8, without its line break), which starts in `state`; `first` is whether it
    // is the text's first one. Returns the state of the next line; `out` may be null. The byte
    // after the line's last one stands for its line break: a style that goes on covers it too.
    LineState read(std::string_view line, LineState state, bool first, LineLooks* out);

    // The names of the styles of a look, from the outside in: the last goes over the others.
    std::vector<std::string> styles(LookId look) const;

private:
    // A context that is open while a line is read.
    struct Open {
        HighlightContext* context = nullptr;
        int start = -1; // the byte where it started, or -1: in a line before
        std::vector<const ContextDefinition*> once; // of those that may be there once, the ones
                                                    // that have been
        // The last context inside it that had no length, against starting it again and again.
        const HighlightContext* empty = nullptr;
        int empty_at = -1;
        int style_from = 0;       // where its own style begins in this line,
        std::size_t style_op = 0; // and which of ops_ and
        std::size_t class_op = 0; // class_ops_ are its
        bool has_style = false;
        bool has_class = false;
    };
    // A style, or classes, over a part of the line: later ones go over earlier ones.
    struct Op {
        int start = 0;
        int end = 0;
        const std::string* style = nullptr;
        std::uint8_t on = 0;
        std::uint8_t off = 0;
    };
    struct State {
        LineState parent = -1;
        HighlightContext* context = nullptr;
        std::vector<const ContextDefinition*> once;
    };

    void open(HighlightContext* context, int start, int style_from);
    void close(int end, int style_to);
    void close_down_to(std::size_t count, int end);
    void add_groups(const HighlightContext& context, const LanguagePattern& pattern,
                    ContextGroup::Where where);

    bool step(std::size_t* at, bool first);
    bool late();
    bool ends_here(const HighlightContext& context, std::size_t at) const;
    const HighlightContext* ender_at(const HighlightContext& context, std::size_t at) const;
    bool cut_match(const HighlightContext& context, const LanguagePattern& pattern, std::size_t at,
                   std::size_t* end);
    bool start_child(const ContextChild& child, std::size_t* at);
    bool start_container(const ContextChild& child, std::size_t* at);
    bool start_simple(const ContextChild& child, std::size_t* at);
    void end_line();

    LineState state_of_open();
    void flatten(LineLooks* out);
    LookId look_over(LookId under, const std::string& style);

    std::shared_ptr<const Language> language_;
    PatternStore patterns_;
    std::unique_ptr<HighlightContext> root_;
    std::vector<State> states_;
    std::map<
        std::pair<LineState, std::pair<HighlightContext*, std::vector<const ContextDefinition*>>>,
        LineState>
        state_ids_;
    std::vector<std::pair<LookId, const std::string*>> looks_; // the one under it, and its style
    std::map<std::pair<LookId, std::string>, LookId> look_ids_;

    static constexpr int kMostSlowLines = 20;
    int slow_lines_ = 0; // counted for a language that is not trusted

    // Of the line that is being read.
    std::string_view line_;
    std::int64_t until_ = 0; // it may take, by the monotonic clock
    bool gave_up_ = false;
    std::vector<Open> open_;
    std::vector<Op> ops_;
    std::vector<Op> class_ops_;
};

} // namespace vermilion
