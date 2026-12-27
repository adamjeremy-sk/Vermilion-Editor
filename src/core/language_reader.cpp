// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// read_language(): the elements of a language file one after the other, and the files they name.

#include "core/language_reader.h"

#include <glib.h>

#include <algorithm>
#include <unordered_set>
#include <utility>

#include "core/language_links.h"
#include "core/language_text.h"
#include "core/markup.h"

namespace vermilion {

namespace {

// The largest language of the program has 250,000 bytes of patterns, 5,000 children, and files that
// lead to others over 10 steps.
constexpr std::size_t kMostPatternBytes = 8000000;
constexpr int kMostFiles = 40;
constexpr std::size_t kLongestName = 200; // of an id, a style or a reference

bool is_true(const std::string* value) {
    return value != nullptr && g_ascii_strcasecmp(value->c_str(), "true") == 0;
}

// Whether an id names its language ("c:comment"); "comment:*" does not.
bool names_language(const std::string& id) {
    const std::size_t colon = id.find(':');
    return colon != std::string::npos && id.compare(colon + 1, std::string::npos, "*") != 0;
}

std::uint8_t classes_of(const std::string* names) {
    std::uint8_t found = 0;
    if (names == nullptr) {
        return found;
    }
    const std::string all = " " + *names + " ";
    const std::pair<const char*, LanguageClass> known[] = {
        {" comment ", kClassComment},
        {" string ", kClassString},
        {" path ", kClassPath},
        {" no-spell-check ", kClassNoSpellCheck}};
    for (const auto& [name, bit] : known) {
        if (all.find(name) != std::string::npos) {
            found = static_cast<std::uint8_t>(found | bit);
        }
    }
    return found;
}

// One reading of a language: its own file and those that it needs.
class Reader {
public:
    Reader(const LanguageSource& source, bool trusted, std::int64_t until)
        : source_(source), until_(until), language_(std::make_shared<Language>()) {
        language_->trusted = trusted;
    }

    Result<std::shared_ptr<const Language>> read(const std::string& id) {
        using Read = Result<std::shared_ptr<const Language>>;
        read_file(id);
        if (error_.empty()) {
            const Status linked = link_contexts(entries_, replacements_);
            if (!linked.is_ok()) {
                fail(linked.error().message);
            }
        }
        if (error_.empty()) {
            const auto root = entries_.find(language_->id + ":" + language_->id);
            if (root == entries_.end()) {
                error_ = "there is no context \"" + language_->id + ":" + language_->id + "\"";
            } else {
                language_->root = root->second->definition;
            }
        }
        if (!error_.empty()) {
            return Read::err(Error{error_});
        }
        if (g_get_monotonic_time() > until_) {
            return Read::err(Error{"its patterns take too long to read"});
        }
        return Read::ok(language_);
    }

private:
    // What holds for the rest of one file.
    struct File {
        std::string id;
        LanguageText text;
        int unnamed = 0;
    };

    std::string full_id(const File& file, const std::string& id) {
        if (id.size() > kLongestName) {
            fail("a name is too long");
            return "";
        }
        return names_language(id) ? id : file.id + ":" + id;
    }

    void fail(const std::string& message) {
        if (error_.empty()) {
            error_ = message;
        }
    }

    void read_file(const std::string& id) {
        const std::optional<std::string> text = source_(id);
        if (!text.has_value()) {
            fail("there is no language \"" + id + "\"");
            return;
        }
        Result<MarkupNode> root = parse_markup(*text);
        if (!root.is_ok()) {
            fail(root.error().message);
            return;
        }
        const MarkupNode& top = root.value();
        const std::string* own = top.attribute("id");
        const std::string* version = top.attribute("version");
        if (top.name != "language" || own == nullptr || version == nullptr || *version != "2.0") {
            fail("\"" + id + "\" is not a language file of version 2.0");
            return;
        }
        if (own->size() > kLongestName) {
            fail("a name is too long");
            return;
        }
        if (language_->id.empty()) {
            language_->id = *own;
            const std::string* name = top.attribute("name");
            name = name != nullptr ? name : top.attribute("_name");
            language_->name = name != nullptr ? *name : *own;
            const std::string* section = top.attribute("section");
            section = section != nullptr ? section : top.attribute("_section");
            language_->section = section != nullptr ? *section : "Others";
        }
        loaded_.insert(id);
        loaded_.insert(*own);
        File file{*own, LanguageText(patterns_, *own), 0};
        read_inside(&file, top, "");
    }

    void read_other(const std::string& id) {
        if (loaded_.count(id) != 0) {
            return;
        }
        if (++files_open_ > kMostFiles) {
            fail("too many files lead to further files");
            return;
        }
        read_file(id);
        --files_open_;
    }

    // Whether a pattern of so many bytes more is not too much.
    bool take_bytes(std::size_t bytes) {
        bytes_ += bytes;
        if (bytes_ > kMostPatternBytes) {
            fail("its patterns are too long");
        }
        return bytes_ <= kMostPatternBytes;
    }

    void read_inside(File* file, const MarkupNode& node, const std::string& parent) {
        for (const MarkupNode& child : node.children) {
            if (!error_.empty()) {
                return;
            }
            if (child.name == "context") {
                read_context(file, child, parent);
            } else if (child.name == "replace") {
                read_replace(*file, child);
            } else if (child.name == "define-regex") {
                read_pattern(file, child);
            } else if (child.name == "style") {
                read_style(*file, child);
            } else if (child.name == "keyword-char-class") {
                file->text.set_word_characters(child.text);
            } else if (child.name == "default-regex-options") {
                file->text.options = LanguageText::options_of(child, {});
            } else {
                read_inside(file, child, parent);
            }
        }
    }

    void read_replace(const File& file, const MarkupNode& node) {
        const std::string* id = node.attribute("id");
        const std::string* with = node.attribute("ref");
        if (id == nullptr || with == nullptr) {
            fail("a <replace> without its id or its ref");
            return;
        }
        replacements_.emplace_back(*id, full_id(file, *with));
    }

    void read_pattern(File* file, const MarkupNode& node) {
        const std::string* id = node.attribute("id");
        if (id == nullptr) {
            fail("a <define-regex> without an id");
            return;
        }
        Result<std::string> text =
            file->text.expand(node.text, LanguageText::options_of(node, file->text.options), true);
        if (!text.is_ok()) {
            fail(text.error().message);
            return;
        }
        if (take_bytes(text.value().size())) {
            patterns_[full_id(*file, *id)] = std::move(text).value();
        }
    }

    void read_style(const File& file, const MarkupNode& node) {
        const std::string* id = node.attribute("id");
        const std::string* above = node.attribute("map-to");
        if (id == nullptr) {
            fail("a <style> without an id");
            return;
        }
        if (above == nullptr) {
            return;
        }
        if (!names_language(*above)) {
            fail("the style \"" + *id + "\" maps to \"" + *above + "\", which names no language");
            return;
        }
        const std::string other = above->substr(0, above->find(':'));
        if (!other.empty()) {
            read_other(other);
        }
        language_->style_above[full_id(file, *id)] = *above;
    }

    void read_context(File* file, const MarkupNode& node, const std::string& parent) {
        const std::string* style_ref = node.attribute("style-ref");
        const std::string style = style_ref != nullptr ? full_id(*file, *style_ref) : "";
        const bool ignores_style = is_true(node.attribute("ignore-style"));
        if (const std::string* ref = node.attribute("ref"); ref != nullptr) {
            ContextReference reference;
            reference.style = style;
            reference.own_style = ignores_style || style_ref != nullptr;
            read_reference(*file, *ref, is_true(node.attribute("original")), std::move(reference),
                           parent);
            return;
        }
        if (ignores_style) {
            fail("ignore-style belongs to a reference");
            return;
        }
        const std::string* given = node.attribute("id");
        const std::string id = full_id(
            *file, given != nullptr ? *given : "unnamed-" + std::to_string(file->unnamed++));
        if (entries_.count(id) != 0) {
            fail("the id \"" + id + "\" is there twice");
            return;
        }
        if (const std::string* group = node.attribute("sub-pattern"); group != nullptr) {
            read_group(node, *group, style, parent);
            return;
        }
        define(file, node, id, style, parent);
    }

    void read_reference(const File& file, const std::string& ref, bool original,
                        ContextReference reference, const std::string& parent) {
        if (names_language(ref)) {
            read_other(ref.substr(0, ref.find(':')));
            if (!error_.empty()) {
                return;
            }
        }
        reference.id = full_id(file, ref);
        constexpr std::string_view kAll = ":*";
        if (reference.id.size() > kAll.size() &&
            reference.id.compare(reference.id.size() - kAll.size(), kAll.size(), kAll) == 0) {
            reference.all = true;
            reference.id.resize(reference.id.size() - kAll.size());
        }
        if (reference.all && reference.own_style) {
            fail("a style for every context of \"" + reference.id + "\"");
            return;
        }
        if (original) {
            reference.id.insert(0, "@");
        }
        const auto inside = entries_.find(parent);
        if (inside == entries_.end() || !inside->second->definition->container()) {
            fail("the reference to \"" + reference.id + "\" is not inside a container");
            return;
        }
        inside->second->references.push_back(std::move(reference));
    }

    void read_group(const MarkupNode& node, const std::string& name, const std::string& style,
                    const std::string& parent) {
        const auto inside = entries_.find(parent);
        if (inside == entries_.end()) {
            fail("a sub-pattern outside a context");
            return;
        }
        ContextDefinition* definition = inside->second->definition;
        ContextGroup group;
        const std::string* where = node.attribute("where");
        const std::string place = where != nullptr ? *where : "";
        if (place == "start") {
            group.where = ContextGroup::Where::Start;
        } else if (place == "end") {
            group.where = ContextGroup::Where::End;
        } else if (!place.empty() && place != "default") {
            fail("a sub-pattern in \"" + place + "\"");
            return;
        }
        if (definition->container() == (group.where == ContextGroup::Where::Match)) {
            fail("a sub-pattern of \"" + definition->id + "\" in the wrong place");
            return;
        }
        gint64 number = 0;
        if (g_ascii_string_to_signed(name.c_str(), 10, 0, G_MAXINT, &number, nullptr) != FALSE) {
            group.number = static_cast<int>(number);
        } else {
            group.name = name;
        }
        group.style = style;
        group.classes_on = classes_of(node.attribute("class"));
        group.classes_off = classes_of(node.attribute("class-disabled"));
        definition->groups.push_back(std::move(group));
    }

    PatternPtr compile(const std::string& text) {
        if (!take_bytes(text.size())) {
            return nullptr;
        }
        if (g_get_monotonic_time() > until_) {
            fail("its patterns take too long to read");
            return nullptr;
        }
        Result<PatternPtr> made = LanguagePattern::make(text, true, language_->trusted);
        if (!made.is_ok()) {
            fail(made.error().message);
            return nullptr;
        }
        return std::move(made).value();
    }

    void define(File* file, const MarkupNode& node, const std::string& id, const std::string& style,
                const std::string& parent) {
        ContextDefinition& made = language_->definitions.emplace_back();
        made.id = id;
        if (node.children.empty()) {
            made.match = compile("$^"); // <context id="..."/>, there to be replaced by another
            made.extends_parent = false;
        } else {
            made.style = style;
            made.classes_on = classes_of(node.attribute("class"));
            made.classes_off = classes_of(node.attribute("class-disabled"));
            const auto flag = [&node](const char* name, bool otherwise) {
                const std::string* value = node.attribute(name);
                return value != nullptr ? is_true(value) : otherwise;
            };
            made.extends_parent = flag("extend-parent", true);
            made.ends_parent = flag("end-parent", false);
            made.ends_at_line_end = flag("end-at-line-end", false);
            made.first_line_only = flag("first-line-only", false);
            made.once_only = flag("once-only", false);
            made.style_inside = flag("style-inside", false);
            read_patterns(file, node, &made);
        }
        if (!error_.empty()) {
            return;
        }
        entries_[id] = entries_["@" + id] =
            std::make_shared<LanguageEntry>(LanguageEntry{&made, {}});
        if (const auto inside = entries_.find(parent); inside != entries_.end()) {
            inside->second->references.push_back({id, "", false, false});
        }
        read_inside(file, node, id);
    }

    void read_patterns(File* file, const MarkupNode& node, ContextDefinition* made) {
        Result<LanguageText::Patterns> read = file->text.patterns_of(node);
        if (!read.is_ok()) {
            fail(read.error().message);
            return;
        }
        const LanguageText::Patterns& texts = read.value();
        if (texts.match.has_value() && (texts.start.has_value() || texts.end.has_value())) {
            fail("\"" + made->id + "\" has a match and a start or an end");
            return;
        }
        if (texts.end.has_value() && !texts.start.has_value()) {
            fail("\"" + made->id + "\" has an end and no start");
            return;
        }
        for (const std::optional<std::string>& text : {texts.match, texts.start}) {
            if (text.has_value() && needs_start(*text)) {
                fail("\"" + made->id + "\" cannot use what its own start has matched");
                return;
            }
        }
        if (texts.match.has_value()) {
            made->match = compile(*texts.match);
        }
        if (texts.start.has_value()) {
            made->start = compile(*texts.start);
        }
        if (texts.end.has_value()) {
            if (needs_start(*texts.end)) {
                made->end_text = *texts.end;
            } else {
                made->end = compile(*texts.end);
            }
        }
    }

    const LanguageSource& source_;
    std::int64_t until_;
    std::shared_ptr<Language> language_;
    LanguageEntries entries_;
    std::unordered_map<std::string, std::string> patterns_; // of <define-regex>
    std::vector<std::pair<std::string, std::string>> replacements_;
    std::unordered_set<std::string> loaded_;
    std::size_t bytes_ = 0; // of the patterns so far
    int files_open_ = 0;
    std::string error_;
};

} // namespace

Result<std::shared_ptr<const Language>> read_language(const std::string& id,
                                                      const LanguageSource& source, bool trusted,
                                                      std::int64_t until) {
    return Reader(source, trusted, until).read(id);
}

} // namespace vermilion
