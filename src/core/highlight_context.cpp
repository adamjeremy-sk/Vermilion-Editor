// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// HighlightContext: the rules of extend-parent and end-parent, settled once for each place.

#include "core/highlight_context.h"

#include <glib.h>

#include <algorithm>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace vermilion {

namespace {

const PatternPtr& never() {
    static const PatternPtr pattern = LanguagePattern::make("(?!)", true).value();
    return pattern;
}

// The most text of patterns that the store keeps; compiled they need several times that. And how
// long the patterns of a language that is not trusted may take to compile, all together.
constexpr std::size_t kMostBytes = 2000000;
constexpr std::int64_t kStrangeUs = 1000000;

} // namespace

PatternPtr PatternStore::get(const std::string& text, bool anchored) {
    auto& patterns = by_text_[anchored ? 1 : 0];
    if (const auto known = patterns.find(text); known != patterns.end()) {
        return known->second;
    }
    if (exhausted_) {
        return nullptr;
    }
    bytes_ += text.size();
    if (bytes_ > kMostBytes) {
        by_text_[0].clear();
        by_text_[1].clear();
        bytes_ = text.size();
    }
    const std::int64_t before = g_get_monotonic_time();
    Result<PatternPtr> made = LanguagePattern::make(text, anchored, trusted_);
    spent_us_ += g_get_monotonic_time() - before;
    exhausted_ = !trusted_ && spent_us_ > kStrangeUs;
    return patterns.emplace(text, made.is_ok() ? std::move(made).value() : nullptr).first->second;
}

HighlightContext::HighlightContext(HighlightContext* parent, const ContextDefinition& definition,
                                   PatternStore* patterns)
    : definition_(definition), parent_(parent), patterns_(patterns) {
    // The root cannot be ended, and what stands right inside it is never ended by it.
    const bool deep = parent != nullptr && parent->parent_ != nullptr;
    depth_ = parent != nullptr ? parent->depth_ + 1 : 0;
    all_extend_ = parent == nullptr || (parent->all_extend_ && parent->extends_parent());
    can_be_ended_ = deep && (!definition.extends_parent || !all_extend_);
    ends_parent_ = deep && definition.ends_parent;
    ends_at_line_end_ = parent != nullptr && definition.ends_at_line_end;
    for (HighlightContext* at = this; at->can_be_ended_; at = at->parent_) {
        if (!at->extends_parent()) {
            enders_.push_back(at->parent_);
        }
    }
    std::reverse(enders_.begin(), enders_.end());
}

bool HighlightContext::extends_parent() const {
    return parent_ == nullptr || parent_->parent_ == nullptr || definition_.extends_parent;
}

HighlightContext* HighlightContext::inside(const ContextChild& child) {
    const ContextDefinition& definition = *child.definition;
    const LanguagePattern* start = definition.start.get();
    const auto group = [start](int number) {
        const std::size_t from = start->start(number);
        const std::size_t to = start->end(number);
        return from == LanguagePattern::kNone ? std::pair<std::size_t, std::size_t>(0, 0)
                                              : std::pair<std::size_t, std::size_t>(from, to);
    };
    std::string matched;
    if (!definition.end_text.empty()) {
        matched = start->matched(group(0).first, group(0).second);
    }
    const auto known = children_.find({&definition, matched});
    if (known != children_.end()) {
        return known->second.get();
    }
    // It lists all around it that can end it.
    if (!patterns_->may_keep(sizeof(HighlightContext) + 150 + matched.size() * 2 +
                             (enders_.size() + 1) * sizeof(void*))) {
        return nullptr;
    }
    std::unique_ptr<HighlightContext>& place = children_[{&definition, matched}];
    {
        place = std::make_unique<HighlightContext>(this, definition, patterns_);
        place->no_styles_ = no_styles_ || (child.own_style && child.style.empty());
        if (!no_styles_) {
            place->style_ = child.own_style ? child.style : definition.style;
        }
        if (!definition.end_text.empty()) {
            place->own_end_text_ =
                with_start(definition.end_text, [&](const std::string& name) -> std::string {
                    gint64 number = 0;
                    const bool numbered = g_ascii_string_to_signed(name.c_str(), 10, 0, G_MAXINT,
                                                                   &number, nullptr) != FALSE;
                    const auto part =
                        group(numbered ? static_cast<int>(number) : start->group(name));
                    return start->matched(part.first, part.second);
                });
        }
    }
    return place.get();
}

PatternPtr HighlightContext::end() const {
    if (parent_ == nullptr) {
        return nullptr;
    }
    if (definition_.end_text.empty()) {
        return definition_.end;
    }
    PatternPtr end = own_end_.lock();
    if (end == nullptr) {
        end = patterns_->get(own_end_text_, true);
        end = end != nullptr ? end : never();
        own_end_ = end;
    }
    return end;
}

const std::string* HighlightContext::end_text() const {
    if (parent_ == nullptr) {
        return nullptr;
    }
    if (!definition_.end_text.empty()) {
        return &own_end_text_;
    }
    return definition_.end != nullptr ? &definition_.end->text() : nullptr;
}

// Every end once: contexts of one kind can be inside each other a thousand times.
std::string HighlightContext::any_text() const {
    std::string text;
    std::unordered_set<std::string_view> ends;
    const auto add = [&text](std::string_view one) {
        text += text.empty() ? "" : "|";
        text += one;
    };
    const auto add_end = [&](std::string_view one) {
        if (ends.insert(one).second) {
            add(one);
        }
    };
    if (end_text() != nullptr) {
        add_end(*end_text());
    }
    for (const HighlightContext* at = this; at->can_be_ended_; at = at->parent_) {
        if (at->extends_parent() || text.size() > LanguagePattern::kLongest) {
            continue;
        }
        if (at->parent_->end_text() != nullptr) {
            add_end(*at->parent_->end_text());
        } else if (at->parent_->ends_at_line_end_) {
            add_end("$");
        }
    }
    for (const ContextChild& child : definition_.children) {
        const PatternPtr& starts =
            child.definition->container() ? child.definition->start : child.definition->match;
        if (text.size() > LanguagePattern::kLongest) {
            break; // refused as it is: a file can name one long pattern any number of times
        }
        if (starts != nullptr) {
            add(starts->text());
        }
    }
    return "(" + text + ")";
}

PatternPtr HighlightContext::any() {
    PatternPtr any = no_any_ ? nullptr : any_.lock();
    if (any == nullptr && !no_any_) {
        any = patterns_->get(any_text(), false);
        any_ = any;
        no_any_ = any == nullptr; // two have groups of the same name, or it is too long
    }
    return any;
}

} // namespace vermilion
