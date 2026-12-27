// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// link_contexts(): the lists of contexts opened, so that each context has its children in one row.

#include "core/language_links.h"

#include <algorithm>

namespace vermilion {

namespace {

// The largest language of the program has 5,000 children.
constexpr std::size_t kMostChildren = 100000;
constexpr std::size_t kMostLists = 100;

class Linker {
public:
    explicit Linker(LanguageEntries& entries) : entries_(entries) {}

    Status link(const std::vector<std::pair<std::string, std::string>>& replacements) {
        resolve(replacements);
        return error_.empty() ? Status::ok(Unit{}) : Status::err(Error{error_});
    }

private:
    void fail(const std::string& message) {
        if (error_.empty()) {
            error_ = message;
        }
    }

    static bool only_a_list(const ContextDefinition& definition) {
        return definition.container() && definition.start == nullptr;
    }

    // Every context that may start inside `entry`, in their order; the lists among them opened.
    void collect(const LanguageEntry& entry, std::vector<const LanguageEntry*>* open,
                 std::vector<ContextChild>* children) {
        if (std::find(open->begin(), open->end(), &entry) != open->end()) {
            fail("\"" + entry.definition->id + "\" is a part of itself");
            return;
        }
        if (open->size() >= kMostLists) {
            fail("too many contexts are inside each other");
            return;
        }
        open->push_back(&entry);
        for (const ContextReference& reference : entry.references) {
            if (++children_ > kMostChildren) {
                fail("it has too many contexts");
                return;
            }
            const auto found = entries_.find(reference.id);
            if (found == entries_.end()) {
                fail("there is no context \"" + reference.id + "\"");
                return;
            }
            const LanguageEntry& other = *found->second;
            if (reference.all || only_a_list(*other.definition)) {
                if (reference.own_style) {
                    fail("a style for every context of \"" + reference.id + "\"");
                    return;
                }
                collect(other, open, children);
            } else {
                children->push_back({other.definition, reference.style, reference.own_style});
            }
            if (!error_.empty()) {
                return;
            }
        }
        open->pop_back();
    }

    void resolve(const std::vector<std::pair<std::string, std::string>>& replacements) {
        for (const auto& [id, with] : replacements) {
            const auto other = entries_.find(with);
            if (entries_.count(id) == 0 || other == entries_.end()) {
                fail("\"" + id + "\" cannot be replaced by \"" + with + "\"");
                return;
            }
            entries_[id] = other->second;
        }
        for (const auto& [id, entry] : entries_) {
            if (id[0] != '@' || !entry->definition->children.empty()) {
                continue; // each entry once
            }
            std::vector<const LanguageEntry*> open;
            collect(*entry, &open, &entry->definition->children);
            if (!error_.empty()) {
                return;
            }
        }
    }

    LanguageEntries& entries_;
    std::size_t children_ = 0; // that collect() has looked at
    std::string error_;
};

} // namespace

Status link_contexts(LanguageEntries& entries,
                     const std::vector<std::pair<std::string, std::string>>& replacements) {
    return Linker(entries).link(replacements);
}

} // namespace vermilion
