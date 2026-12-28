// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The languages that the editor knows: what each is called, which files are written in it, and,
// once it is needed, how it is highlighted.

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/highlight_line.h"
#include "core/result.h"

namespace vermilion {

struct LanguageInfo {
    std::string id;
    std::string name;
    std::string section; // "Source", "Script", "Markup" ...
    std::vector<std::string> globs;
    std::vector<std::string> content_types;
    std::string_view text; // of its file; empty when only `file` is known
    std::string own_text;  // what `text` points into, for a personal language
    std::string file;      // the name of the file that has the text, for a listed language
    bool personal = false; // from a file of the person at the computer, not the program's own
};

// A file with a language, and why a file is not used.
struct LanguageFile {
    std::string name;
    std::string text;
};
struct LanguageRefusal {
    std::string file;
    std::string reason;
};

class LanguageList {
public:
    // Takes in a language file, whose text stays where it is as long as this object lives. What is
    // wrong with it otherwise: it is no language file, or its id is there already.
    Status add(std::string_view file_text);

    // The text of a language file, by its name; nothing when it cannot be had.
    using WholeFile = std::function<std::optional<std::string>(const std::string& file)>;
    // Takes in every language of `heads`, a list of the starts of language files
    // (ui/language_heads.cmake). `whole` is asked for a file's text each time its language is read.
    Status add_heads(std::string_view heads, WholeFile whole);

    // Takes `files` as the personal languages, in the place of those before. One with the id of a
    // language that is there already goes before it, but not for the program's own languages that
    // are made of it. Each is read whole, and one that is not right is refused; so is what
    // takes more than half a second, or comes after the first two. What find() and guess() gave
    // before stays a language, though an empty one if it was personal.
    std::vector<LanguageRefusal> set_personal(std::vector<LanguageFile> files);

    // Null when there is no such language.
    const LanguageInfo* find(const std::string& id) const;
    // The language of a file, from its name without the folder and from the content type of that
    // name; either may be empty. Null when none fits. A personal one whose pattern of file names
    // fits goes before all others.
    const LanguageInfo* guess(const std::string& file_name, const std::string& content_type) const;

    // How the language is highlighted: the same for every text as long as one of them holds it,
    // and read again after that. Null when its file does not describe it rightly; read_error()
    // says why.
    std::shared_ptr<LineHighlighter> highlighter(const std::string& id);
    const std::string& read_error() const { return read_error_; }

private:
    Result<std::shared_ptr<const Language>> read(const LanguageInfo& info,
                                                 std::int64_t until) const;
    Status keep(LanguageInfo info);
    Status check(const LanguageInfo& info, std::int64_t until) const;
    void drop_personal(std::map<std::string, LanguageInfo>::iterator at);
    const LanguageInfo* by_content_type(const std::string& type) const;
    const std::vector<const LanguageInfo*>& by_name() const;

    WholeFile whole_;
    std::map<std::string, LanguageInfo> languages_;
    std::map<std::string, LanguageInfo> replaced_; // the program's own, behind personal ones
    std::vector<std::map<std::string, LanguageInfo>::node_type> dropped_; // empty, but still there
    mutable std::vector<const LanguageInfo*> by_name_;                    // empty after add()
    std::map<std::string, std::weak_ptr<LineHighlighter>> highlighters_;
    std::string read_error_;
};

} // namespace vermilion
