// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// LineHighlighter: goes from one place where a context can start or end to the next.

#include "core/highlight_line.h"

#include <glib.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace vermilion {

namespace {

// A line that takes longer than this keeps what was found so far.
constexpr gint64 kLineUs = 200000;
constexpr gint64 kStrangeLineUs = 50000; // in a language that does not come with the program
constexpr int kDeepest = 1000;
constexpr int kOpenEnd = std::numeric_limits<int>::max();

std::size_t next_character(std::string_view line, std::size_t at) {
    return at < line.size()
               ? at + static_cast<std::size_t>(g_utf8_skip[static_cast<unsigned char>(line[at])])
               : at + 1;
}

} // namespace

LineHighlighter::LineHighlighter(std::shared_ptr<const Language> language)
    : language_(std::move(language)), patterns_(language_->trusted),
      root_(std::make_unique<HighlightContext>(nullptr, *language_->root, &patterns_)) {
    states_.push_back({-1, root_.get(), {}});
    looks_.emplace_back(0, nullptr);
}

LineHighlighter::~LineHighlighter() = default;

// ---- what is open
// --------------------------------------------------------------------------------

void LineHighlighter::open(HighlightContext* context, int start, int style_from) {
    Open one;
    one.context = context;
    one.start = start;
    one.style_from = style_from;
    const int from = std::max(start, 0);
    const ContextDefinition& definition = context->definition();
    if (!context->style().empty()) {
        one.has_style = true;
        one.style_op = ops_.size();
        ops_.push_back(
            {definition.style_inside ? style_from : from, kOpenEnd, &context->style(), 0, 0});
    }
    if (definition.classes_on != 0 || definition.classes_off != 0) {
        one.has_class = true;
        one.class_op = class_ops_.size();
        class_ops_.push_back(
            {from, kOpenEnd, nullptr, definition.classes_on, definition.classes_off});
    }
    open_.push_back(std::move(one));
}

// Closes the innermost context; `style_to` is where its own end begins.
void LineHighlighter::close(int end, int style_to) {
    const Open& one = open_.back();
    if (one.has_style) {
        ops_[one.style_op].end = one.context->definition().style_inside ? style_to : end;
    }
    if (one.has_class) {
        class_ops_[one.class_op].end = end;
    }
    const HighlightContext* context = one.context;
    const bool empty = one.start == end;
    open_.pop_back();
    open_.back().empty = empty ? context : nullptr;
    open_.back().empty_at = empty ? end : -1;
}

void LineHighlighter::close_down_to(std::size_t count, int end) {
    while (open_.size() > count) {
        close(end, end);
    }
}

void LineHighlighter::add_groups(const HighlightContext& context, const LanguagePattern& pattern,
                                 ContextGroup::Where where) {
    // The last goes first: where two groups overlap, the one named first stands over the other.
    const std::vector<ContextGroup>& groups = context.definition().groups;
    for (auto group = groups.rbegin(); group != groups.rend(); ++group) {
        if (group->where != where) {
            continue;
        }
        const int number = group->name.empty() ? group->number : pattern.group(group->name);
        const std::size_t from = pattern.start(number);
        const std::size_t to = pattern.end(number);
        if (from == LanguagePattern::kNone || from >= to) {
            continue;
        }
        if (!group->style.empty()) {
            ops_.push_back({static_cast<int>(from), static_cast<int>(to), &group->style, 0, 0});
        }
        if (group->classes_on != 0 || group->classes_off != 0) {
            class_ops_.push_back({static_cast<int>(from), static_cast<int>(to), nullptr,
                                  group->classes_on, group->classes_off});
        }
    }
}

// ---- reading
// -------------------------------------------------------------------------------------

// Whether the line has had its time; asked between any two matches.
bool LineHighlighter::late() {
    gave_up_ = gave_up_ || g_get_monotonic_time() > until_;
    return gave_up_;
}

bool LineHighlighter::ends_here(const HighlightContext& context, std::size_t at) const {
    const PatternPtr end = context.end();
    return end != nullptr && end->match(line_, at, until_);
}

const HighlightContext* LineHighlighter::ender_at(const HighlightContext& context,
                                                  std::size_t at) const {
    for (const HighlightContext* ender : context.enders()) {
        if (ends_here(*ender, at)) {
            return ender;
        }
    }
    return nullptr;
}

// Where the match that `pattern` has just made at `at` ends for `context`: where a context around
// it ends in the middle, the pattern has to match what stands before that place.
bool LineHighlighter::cut_match(const HighlightContext& context, const LanguagePattern& pattern,
                                std::size_t at, std::size_t* end) {
    *end = pattern.end();
    if (!context.can_be_ended() || at >= *end) {
        return true;
    }
    for (std::size_t inner = next_character(line_, at); inner < *end;
         inner = next_character(line_, inner)) {
        if (late()) {
            return false;
        }
        if (ender_at(context, inner) != nullptr) {
            *end = inner;
            return pattern.match(line_.substr(0, inner), at, until_);
        }
    }
    return true;
}

bool LineHighlighter::start_container(const ContextChild& child, std::size_t* at) {
    const ContextDefinition& definition = *child.definition;
    if (definition.start == nullptr || open_.back().context->depth() >= kDeepest ||
        !definition.start->match(line_, *at, until_)) {
        return false;
    }
    HighlightContext* const inner = open_.back().context->inside(child);
    if (inner == nullptr) {
        return false;
    }
    HighlightContext& context = *inner;
    std::size_t end = 0;
    if (!cut_match(context, *definition.start, *at, &end)) {
        return false;
    }
    const int from = static_cast<int>(*at);
    Open& around = open_.back();
    if (*at == end && around.empty == &context && around.empty_at == from) {
        return false; // it would start and end here for ever
    }
    if (definition.once_only) {
        around.once.push_back(&definition);
    }
    open(&context, from, static_cast<int>(definition.start->end()));
    add_groups(context, *definition.start, ContextGroup::Where::Start);
    *at = end;
    return true;
}

bool LineHighlighter::start_simple(const ContextChild& child, std::size_t* at) {
    const ContextDefinition& definition = *child.definition;
    if (!definition.match->match(line_, *at, until_)) {
        return false;
    }
    HighlightContext* const inner = open_.back().context->inside(child);
    if (inner == nullptr) {
        return false;
    }
    HighlightContext& context = *inner;
    std::size_t end = 0;
    if (!cut_match(context, *definition.match, *at, &end)) {
        return false;
    }
    const int from = static_cast<int>(*at);
    if (*at == end && (!context.ends_parent() || open_.back().start == from)) {
        return false;
    }
    if (*at != end) {
        if (definition.once_only) {
            open_.back().once.push_back(&definition);
        }
        open(&context, from, from);
        add_groups(context, *definition.match, ContextGroup::Where::Match);
        close(static_cast<int>(end), static_cast<int>(end));
    }
    if (context.ends_parent()) {
        do {
            close(static_cast<int>(end), static_cast<int>(end));
        } while (open_.back().context->ends_parent());
    }
    *at = end;
    return true;
}

bool LineHighlighter::start_child(const ContextChild& child, std::size_t* at) {
    return child.definition->container() ? start_container(child, at) : start_simple(child, at);
}

// Goes to the next place from `at` on where a context starts or ends, and lets it. False when there
// is none in the line.
bool LineHighlighter::step(std::size_t* at, bool first) {
    for (std::size_t place = *at; place <= line_.size(); place = next_character(line_, place)) {
        if (late()) {
            return false;
        }
        HighlightContext& context = *open_.back().context;
        if (const PatternPtr any = context.any(); any != nullptr) {
            if (!any->match(line_, place, until_)) {
                gave_up_ = gave_up_ || any->gave_up();
                return false;
            }
            place = any->start();
        }
        if (const HighlightContext* ender = ender_at(context, place); ender != nullptr) {
            std::size_t count = open_.size();
            while (open_[count - 1].context != ender) {
                --count;
            }
            close_down_to(count, static_cast<int>(place));
            *at = place;
            return true;
        }
        const bool ends = ends_here(context, place);
        for (const ContextChild& child : context.definition().children) {
            const ContextDefinition& definition = *child.definition;
            if ((!definition.extends_parent && ends) || (definition.first_line_only && !first)) {
                continue;
            }
            const std::vector<const ContextDefinition*>& once = open_.back().once;
            if (definition.once_only &&
                std::find(once.begin(), once.end(), &definition) != once.end()) {
                continue;
            }
            if (late()) {
                return false;
            }
            *at = place;
            if (start_child(child, at)) {
                return true;
            }
        }
        std::size_t end = 0;
        // The end again: a child may have used its pattern meanwhile.
        const PatternPtr own_end = ends ? context.end() : nullptr;
        if (ends && own_end->match(line_, place, until_) &&
            cut_match(context, *own_end, place, &end)) {
            const std::size_t style_to = own_end->start();
            add_groups(context, *own_end, ContextGroup::Where::End);
            std::size_t count = open_.size();
            while (open_[count - 1].context->ends_parent()) {
                --count;
            }
            close(static_cast<int>(end), static_cast<int>(style_to));
            close_down_to(count - 1, static_cast<int>(end));
            *at = end;
            return true;
        }
    }
    return false;
}

// Closes what does not go on in the next line.
void LineHighlighter::end_line() {
    std::size_t keep = open_.size();
    for (std::size_t i = open_.size(); i > 0; --i) {
        const HighlightContext& context = *open_[i - 1].context;
        if (context.ends_at_line_end()) {
            keep = i - 1;
        } else if (!context.can_be_ended()) {
            break;
        }
    }
    close_down_to(keep, static_cast<int>(line_.size()));
}

LineState LineHighlighter::state_of_open() {
    LineState id = -1;
    for (const Open& one : open_) {
        std::pair<LineState, std::pair<HighlightContext*, std::vector<const ContextDefinition*>>>
            key{id, {one.context, one.once}};
        auto found = state_ids_.find(key);
        if (found == state_ids_.end()) {
            const std::size_t bytes = sizeof(key) + sizeof(State) + 50 +
                                      2 * one.once.size() * sizeof(const ContextDefinition*);
            if (id != -1 && !patterns_.may_keep(bytes)) {
                return id; // the next line begins as if this one had ended here
            }
            found = state_ids_.emplace(std::move(key), static_cast<int>(states_.size())).first;
            if (id == -1 && one.once.empty()) {
                found->second = kFirstLine;
            } else {
                states_.push_back({id, one.context, one.once});
            }
        }
        id = found->second;
    }
    return id;
}

LineState LineHighlighter::read(std::string_view line, LineState state, bool first,
                                LineLooks* out) {
    line_ = line;
    open_.clear();
    ops_.clear();
    class_ops_.clear();
    // One step of a strange pattern can read the whole line, and nothing stops it on the way.
    constexpr std::size_t kLongestStrange = 50000;
    if (stopped() || (!language_->trusted && line.size() > kLongestStrange)) {
        if (out != nullptr) {
            *out = LineLooks{};
        }
        return kFirstLine;
    }
    std::vector<LineState> chain;
    for (LineState at = state; at != -1; at = states_[static_cast<std::size_t>(at)].parent) {
        chain.push_back(at);
    }
    for (auto at = chain.rbegin(); at != chain.rend(); ++at) {
        const State& one = states_[static_cast<std::size_t>(*at)];
        open(one.context, -1, 0);
        open_.back().once = one.once;
    }
    until_ = g_get_monotonic_time() + (language_->trusted ? kLineUs : kStrangeLineUs);
    gave_up_ = false;
    for (std::size_t at = 0; at <= line.size() && step(&at, first);) {
    }
    late();
    end_line();
    const LineState next = state_of_open();
    if (out != nullptr) {
        flatten(out);
        late(); // laying the styles over each other takes its time too
        out->gave_up = gave_up_;
    }
    slow_lines_ += gave_up_ && !language_->trusted ? 1 : 0;
    return next;
}

// ---- what it looks like
// --------------------------------------------------------------------------

LookId LineHighlighter::look_over(LookId under, const std::string& style) {
    if (under != 0 && *looks_[static_cast<std::size_t>(under)].second == style) {
        return under;
    }
    const auto [found, added] =
        look_ids_.try_emplace({under, style}, static_cast<LookId>(looks_.size()));
    if (added) {
        looks_.emplace_back(under, &found->first.second);
    }
    return found->second;
}

std::vector<std::string> LineHighlighter::styles(LookId look) const {
    std::vector<std::string> names;
    for (LookId at = look; at != 0; at = looks_[static_cast<std::size_t>(at)].first) {
        names.push_back(*looks_[static_cast<std::size_t>(at)].second);
    }
    std::reverse(names.begin(), names.end());
    return names;
}

// From parts that lie over each other to parts one after the other.
void LineHighlighter::flatten(LineLooks* out) {
    out->looks.clear();
    out->classes.clear();
    const int size = static_cast<int>(line_.size()) + 1; // the line break is a place too
    // The parts in the order of their starts, those over others later: they were made so, except
    // for the groups of one match.
    const auto sweep = [this, size](std::vector<Op>* ops, const auto& take) {
        std::vector<int> places;
        for (Op& op : *ops) {
            op.end = std::min(op.end, size);
            if (op.start < op.end) {
                places.push_back(op.start);
                places.push_back(op.end);
            }
        }
        std::sort(places.begin(), places.end());
        places.erase(std::unique(places.begin(), places.end()), places.end());
        std::vector<std::vector<std::size_t>> starting(places.size());
        for (std::size_t i = 0; i < ops->size(); ++i) {
            if ((*ops)[i].start < (*ops)[i].end) {
                const auto at = std::lower_bound(places.begin(), places.end(), (*ops)[i].start);
                starting[static_cast<std::size_t>(at - places.begin())].push_back(i);
            }
        }
        std::vector<std::size_t> active; // sorted: from the lowest to the highest
        for (std::size_t p = 0; p + 1 < places.size(); ++p) {
            active.erase(std::remove_if(active.begin(), active.end(),
                                        [&](std::size_t i) { return (*ops)[i].end <= places[p]; }),
                         active.end());
            for (const std::size_t i : starting[p]) {
                active.insert(std::upper_bound(active.begin(), active.end(), i), i);
            }
            if (!language_->trusted && p % 64 == 63 && late()) {
                return; // the rest is plain
            }
            if (!active.empty() && !take(places[p], places[p + 1], active)) {
                return;
            }
        }
    };
    sweep(&ops_, [&](int start, int end, const std::vector<std::size_t>& active) {
        LookId look = 0;
        for (const std::size_t i : active) {
            look = look_over(look, *ops_[i].style);
        }
        if (!out->looks.empty() && out->looks.back().end == start &&
            out->looks.back().look == look) {
            out->looks.back().end = end;
        } else {
            out->looks.push_back({start, end, look});
        }
        return out->looks.size() < LineLooks::kMostLooks;
    });
    sweep(&class_ops_, [&](int start, int end, const std::vector<std::size_t>& active) {
        unsigned classes = 0;
        for (const std::size_t i : active) {
            classes = (classes | class_ops_[i].on) & ~unsigned{class_ops_[i].off};
        }
        if (classes == 0) {
            return true;
        }
        if (!out->classes.empty() && out->classes.back().end == start &&
            out->classes.back().classes == classes) {
            out->classes.back().end = end;
        } else {
            out->classes.push_back({start, end, static_cast<std::uint8_t>(classes)});
        }
        return true;
    });
}

} // namespace vermilion
