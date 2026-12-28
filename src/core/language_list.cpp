// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// LanguageList: the heads of the language files, and the rules by which a file finds its language.

#include "core/language_list.h"

#include <gio/gio.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "core/language_reader.h"
#include "core/markup.h"
#include "core/shown_name.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// The most that reading the personal files takes, and one of them.
constexpr gint64 kPersonalUs = 2000000;
constexpr gint64 kPersonalFileUs = 500000;
// The most names of files, and of content types, that a personal file is looked up by; the
// program's own have 26. Each is compared with every file that opens.
constexpr std::size_t kMostNames = 200;

std::vector<std::string> split(const std::string& list, std::size_t most) {
    std::vector<std::string> parts;
    std::size_t from = 0;
    while (from <= list.size() && parts.size() < most) {
        const std::size_t to = std::min(list.find(';', from), list.size());
        if (to > from) {
            parts.push_back(list.substr(from, to - from));
        }
        from = to + 1;
    }
    return parts;
}

// The start of a language file, up to the end of its <metadata>, as a document of its own: the
// rest is long and is read only when the language is used.
std::string head_of(std::string_view text) {
    constexpr std::string_view kEnd = "</metadata>";
    const std::size_t end = text.find(kEnd);
    if (end == std::string_view::npos) {
        return std::string(text);
    }
    return std::string(text.substr(0, end + kEnd.size())) + "</language>";
}

// What the head of a language file says.
Result<LanguageInfo> info_of(const MarkupNode& top, std::size_t most_names) {
    using Read = Result<LanguageInfo>;
    const auto either = [&top](const char* one, const char* other) {
        const std::string* value = top.attribute(one);
        return value != nullptr ? value : top.attribute(other);
    };
    const std::string* id = top.attribute("id");
    const std::string* name = either("name", "_name");
    if (top.name != "language" || id == nullptr || name == nullptr) {
        return Read::err(Error{tr("It is not a language file")});
    }
    LanguageInfo info;
    for (const char c : *id) {
        info.id += g_ascii_tolower(c);
    }
    info.name = *name;
    const std::string* section = either("section", "_section");
    info.section = section != nullptr ? *section : "Others";
    for (const MarkupNode& part : top.children) {
        for (const MarkupNode& property : part.children) {
            const std::string* key = property.attribute("name");
            if (part.name != "metadata" || key == nullptr) {
                continue;
            }
            if (*key == "globs") {
                info.globs = split(property.text, most_names);
            } else if (*key == "mimetypes") {
                info.content_types = split(property.text, most_names);
            }
        }
    }
    return Read::ok(std::move(info));
}

Result<LanguageInfo> info_of(std::string_view file_text, std::size_t most_names) {
    const Result<MarkupNode> head = parse_markup(head_of(file_text));
    if (!head.is_ok()) {
        return Result<LanguageInfo>::err(head.error());
    }
    Result<LanguageInfo> info = info_of(head.value(), most_names);
    if (info.is_ok()) {
        info.value().text = file_text;
    }
    return info;
}

bool is_a(const std::string& type, const std::string& other) {
    return g_content_type_is_a(type.c_str(), other.c_str()) != FALSE;
}

} // namespace

Status LanguageList::add(std::string_view file_text) {
    Result<LanguageInfo> read = info_of(file_text, std::numeric_limits<std::size_t>::max());
    if (!read.is_ok()) {
        return Status::err(read.error());
    }
    return keep(std::move(read).value());
}

Status LanguageList::add_heads(std::string_view heads, WholeFile whole) {
    whole_ = std::move(whole);
    const Result<MarkupNode> list = parse_markup(std::string(heads));
    if (!list.is_ok()) {
        return Status::err(list.error());
    }
    for (const MarkupNode& file : list.value().children) {
        const std::string* name = file.attribute("name");
        if (name == nullptr || file.children.size() != 1) {
            return Status::err(Error{"the list of the language files is broken"});
        }
        Result<LanguageInfo> read =
            info_of(file.children.front(), std::numeric_limits<std::size_t>::max());
        if (!read.is_ok()) {
            return Status::err(read.error());
        }
        LanguageInfo info = std::move(read).value();
        info.file = *name;
        if (const Status kept = keep(std::move(info)); !kept.is_ok()) {
            return kept;
        }
    }
    return Status::ok(Unit{});
}

Status LanguageList::keep(LanguageInfo info) {
    const std::string key = info.id;
    if (!languages_.emplace(key, std::move(info)).second) {
        return Status::err(Error{"there is a language \"" + key + "\" already"});
    }
    by_name_.clear();
    return Status::ok(Unit{});
}

// The node stays, for whoever still points to it.
void LanguageList::drop_personal(std::map<std::string, LanguageInfo>::iterator at) {
    const std::string id = at->first;
    highlighters_.erase(id);
    at->second.text = {};
    at->second.own_text = {};
    at->second.globs = {};
    at->second.content_types = {};
    dropped_.push_back(languages_.extract(at));
    if (auto own = replaced_.extract(id); !own.empty()) {
        languages_.insert(std::move(own));
    }
    by_name_.clear();
}

std::vector<LanguageRefusal> LanguageList::set_personal(std::vector<LanguageFile> files) {
    for (auto at = languages_.begin(); at != languages_.end();) {
        const auto one = at++;
        if (one->second.personal) {
            drop_personal(one);
        }
    }
    std::vector<LanguageRefusal> refused;
    std::map<std::string, std::string> file_of; // by the id
    for (LanguageFile& file : files) {
        Result<LanguageInfo> read =
            g_utf8_validate(file.text.data(), static_cast<gssize>(file.text.size()), nullptr) !=
                    FALSE
                ? info_of(file.text, kMostNames)
                : Result<LanguageInfo>::err(Error{tr("It is not a text in UTF-8")});
        if (!read.is_ok()) {
            refused.push_back({file.name, shown_name(read.error().message)});
            continue;
        }
        LanguageInfo info = std::move(read).value();
        const std::string id = info.id;
        if (const auto other = file_of.find(id); other != file_of.end()) {
            refused.push_back({file.name, fill(tr("{file} describes the same language"),
                                               {{"file", shown_name(other->second)}})});
            continue;
        }
        file_of[id] = file.name;
        if (auto own = languages_.extract(id); !own.empty()) {
            replaced_.insert(std::move(own));
            highlighters_.erase(id);
        }
        info.personal = true;
        info.name = shown_name(info.name);
        LanguageInfo& kept = languages_[id];
        kept = std::move(info);
        kept.own_text = std::move(file.text);
        kept.text = kept.own_text;
    }
    by_name_.clear();
    // One that is refused may be a part of others, which have to be read again without it.
    const gint64 until = g_get_monotonic_time() + kPersonalUs;
    for (bool again = true; again;) {
        again = false;
        for (auto at = file_of.begin(); at != file_of.end();) {
            const auto info = languages_.find(at->first);
            const gint64 now = g_get_monotonic_time();
            const bool late = now > until;
            const Status right = late ? Status::err(Error{tr("Reading the files takes too long")})
                                      : check(info->second, std::min(until, now + kPersonalFileUs));
            if (right.is_ok()) {
                ++at;
                continue;
            }
            refused.push_back({at->second, right.error().message});
            drop_personal(info);
            at = file_of.erase(at);
            again = true;
        }
    }
    return refused;
}

const LanguageInfo* LanguageList::find(const std::string& id) const {
    const auto found = languages_.find(id);
    return found != languages_.end() ? &found->second : nullptr;
}

// The personal ones first, then in the order of their names: where several fit a file, the first is
// taken.
const std::vector<const LanguageInfo*>& LanguageList::by_name() const {
    if (by_name_.empty()) {
        for (const auto& [id, info] : languages_) {
            by_name_.push_back(&info);
        }
        std::stable_sort(by_name_.begin(), by_name_.end(),
                         [](const LanguageInfo* one, const LanguageInfo* other) {
                             if (one->personal != other->personal) {
                                 return one->personal;
                             }
                             return g_ascii_strcasecmp(one->name.c_str(), other->name.c_str()) < 0;
                         });
    }
    return by_name_;
}

const LanguageInfo* LanguageList::by_content_type(const std::string& type) const {
    for (const bool exact : {true, false}) {
        for (const LanguageInfo* info : by_name()) {
            for (const std::string& own : info->content_types) {
                if (exact ? own == type : is_a(type, own)) {
                    return info;
                }
            }
        }
    }
    return nullptr;
}

const LanguageInfo* LanguageList::guess(const std::string& file_name,
                                        const std::string& content_type) const {
    std::vector<const LanguageInfo*> fitting;
    if (!file_name.empty()) {
        g_autofree char* shown = g_filename_display_name(file_name.c_str());
        for (const LanguageInfo* info : by_name()) {
            if (std::any_of(info->globs.begin(), info->globs.end(), [&](const std::string& glob) {
                    return g_pattern_match_simple(glob.c_str(), shown) != FALSE;
                })) {
                fitting.push_back(info);
            }
        }
    }
    if (content_type.empty() || (!fitting.empty() && fitting.front()->personal)) {
        return fitting.empty() ? nullptr : fitting.front();
    }
    if (fitting.empty()) {
        return by_content_type(content_type);
    }
    // The content type chooses among several, or says it more exactly (a kind of XML).
    for (const LanguageInfo* info : fitting) {
        for (const std::string& own : info->content_types) {
            if (!is_a(content_type, own)) {
                continue;
            }
            const LanguageInfo* closer = own == content_type ? info : by_content_type(content_type);
            return closer != nullptr ? closer : info;
        }
    }
    return fitting.front();
}

// The program's own languages are made of its own files alone, whatever stands before them.
Result<std::shared_ptr<const Language>> LanguageList::read(const LanguageInfo& info,
                                                           std::int64_t until) const {
    const LanguageSource source = [&](const std::string& other) -> std::optional<std::string> {
        const auto own = replaced_.find(other);
        const LanguageInfo* found =
            info.personal || own == replaced_.end() ? find(other) : &own->second;
        if (found == nullptr || (found->personal && !info.personal)) {
            return std::nullopt;
        }
        return found->file.empty() ? std::string(found->text) : whole_(found->file);
    };
    return read_language(info.id, source, !info.personal, until);
}

Status LanguageList::check(const LanguageInfo& info, std::int64_t until) const {
    const Result<std::shared_ptr<const Language>> language = read(info, until);
    return language.is_ok()
               ? Status::ok(Unit{})
               : Status::err(Error{fill(tr("It has a mistake: {what}"),
                                        {{"what", shown_name(language.error().message)}})});
}

std::shared_ptr<LineHighlighter> LanguageList::highlighter(const std::string& id) {
    std::weak_ptr<LineHighlighter>& place = highlighters_[id];
    if (std::shared_ptr<LineHighlighter> made = place.lock(); made != nullptr) {
        return made;
    }
    const LanguageInfo* info = find(id);
    if (info == nullptr) {
        read_error_ = "there is no language \"" + id + "\"";
        return nullptr;
    }
    Result<std::shared_ptr<const Language>> language =
        read(*info, std::numeric_limits<std::int64_t>::max());
    std::shared_ptr<LineHighlighter> made;
    if (language.is_ok()) {
        made = std::make_shared<LineHighlighter>(std::move(language).value());
    } else {
        read_error_ = language.error().message;
    }
    place = made;
    return made;
}

} // namespace vermilion
