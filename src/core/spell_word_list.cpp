// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WordList: a spelling word list parsed, looked up, added to, read from and written to its file.

#include "core/spell_word_list.h"

#include <glib.h>
#include <glib/gstdio.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iterator>

#include "core/editor_program.h"
#include "core/file_rewrite.h"
#include "core/path_error.h"
#include "core/regular_file.h"
#include "core/translate.h"

namespace vermilion {

namespace {

constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";

bool is_line_blank(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

std::string_view trim(std::string_view line) {
    while (!line.empty() && is_line_blank(line.front())) {
        line.remove_prefix(1);
    }
    while (!line.empty() && is_line_blank(line.back())) {
        line.remove_suffix(1);
    }
    return line;
}

// `word` in small letters.
std::string lowered(std::string_view word) {
    g_autofree char* down = g_utf8_strdown(word.data(), static_cast<gssize>(word.size()));
    return down;
}

// `word` with its first letter a capital and the rest small.
std::string titled(std::string_view word) {
    const gunichar first = g_utf8_get_char(word.data());
    char head[6];
    const int size = g_unichar_to_utf8(g_unichar_totitle(first), head);
    const char* rest = g_utf8_next_char(word.data());
    return std::string(head, static_cast<std::size_t>(size)) +
           lowered(word.substr(static_cast<std::size_t>(rest - word.data())));
}

// Whether the word has a capital and no small letter, and whether only its first letter is a
// capital.
struct Shape {
    bool capitals = false;
    bool title = false;
};

Shape shape_of(std::string_view word) {
    bool small = false;
    bool capital_after_first = false;
    bool first_capital = false;
    bool first = true;
    for (const char* at = word.data(); at < word.data() + word.size(); at = g_utf8_next_char(at)) {
        const gunichar c = g_utf8_get_char(at);
        const bool capital = g_unichar_isupper(c) || g_unichar_istitle(c);
        small = small || g_unichar_islower(c);
        if (first) {
            first_capital = capital;
        } else {
            capital_after_first = capital_after_first || capital;
        }
        first = false;
    }
    return Shape{(first_capital || capital_after_first) && !small,
                 first_capital && !capital_after_first && small};
}

// The whole file at `path`, read through RegularFile; an empty text when there is none.
Result<std::string> read_list_file(const std::string& path) {
    RegularFile file;
    const Status opened = file.open(path);
    if (!opened.is_ok()) {
        GStatBuf info;
        if (g_stat(path.c_str(), &info) != 0 && errno == ENOENT) {
            return Result<std::string>::ok(std::string());
        }
        return Result<std::string>::err(opened.error());
    }
    if (file.size() > kWordListLimit) {
        return Result<std::string>::err(read_error(path, tr(kWordListTooLarge)));
    }
    std::string text(static_cast<std::size_t>(file.size()), '\0');
    std::size_t done = 0;
    while (done < text.size()) {
        const Result<std::size_t> got = file.read(&text[done], text.size() - done);
        if (!got.is_ok()) {
            return Result<std::string>::err(got.error());
        }
        if (got.value() == 0) {
            break;
        }
        done += got.value();
    }
    text.resize(done);
    return Result<std::string>::ok(std::move(text));
}

// `text` with a line for `word` at its end, broken as its first line is.
std::string with_line(std::string text, std::string_view word) {
    const std::size_t end = text.find('\n');
    const bool windows = end != std::string::npos && end > 0 && text[end - 1] == '\r';
    const char* line_break = windows ? "\r\n" : "\n";
    if (!text.empty() && text.back() != '\n') {
        text += line_break;
    }
    text += word;
    text += line_break;
    return text;
}

} // namespace

bool is_list_word(std::string_view word) {
    if (word.empty() || word.size() > kListWordLength ||
        !g_utf8_validate(word.data(), static_cast<gssize>(word.size()), nullptr)) {
        return false;
    }
    for (const char* at = word.data(); at < word.data() + word.size(); at = g_utf8_next_char(at)) {
        const gunichar c = g_utf8_get_char(at);
        if (g_unichar_isspace(c) || g_unichar_iscntrl(c)) {
            return false;
        }
    }
    return true;
}

WordList WordList::parse(std::string_view text) {
    if (text.substr(0, kByteOrderMark.size()) == kByteOrderMark) {
        text.remove_prefix(kByteOrderMark.size());
    }
    WordList list;
    while (!text.empty()) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        const std::string_view line = trim(text.substr(0, end));
        if (is_list_word(line)) {
            list.words_.emplace_back(line);
        }
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    std::sort(list.words_.begin(), list.words_.end());
    list.words_.erase(std::unique(list.words_.begin(), list.words_.end()), list.words_.end());
    return list;
}

bool WordList::contains(std::string_view word) const {
    return std::binary_search(words_.begin(), words_.end(), word,
                              [](std::string_view a, std::string_view b) { return a < b; });
}

bool WordList::accepts(std::string_view word) const {
    if (contains(word)) {
        return true;
    }
    if (word.empty() || !g_utf8_validate(word.data(), static_cast<gssize>(word.size()), nullptr)) {
        return false;
    }
    const Shape shape = shape_of(word);
    if (shape.capitals) {
        return contains(lowered(word)) || contains(titled(word));
    }
    return shape.title && contains(lowered(word));
}

bool WordList::add(std::string_view word) {
    if (!is_list_word(word)) {
        return false;
    }
    const auto place =
        std::lower_bound(words_.begin(), words_.end(), word,
                         [](std::string_view a, std::string_view b) { return a < b; });
    if (place != words_.end() && *place == word) {
        return false;
    }
    words_.emplace(place, word);
    return true;
}

void WordList::merge(const WordList& other) {
    std::vector<std::string> all;
    all.reserve(words_.size() + other.words_.size());
    std::set_union(words_.begin(), words_.end(), other.words_.begin(), other.words_.end(),
                   std::back_inserter(all));
    words_ = std::move(all);
}

std::string WordList::text() const {
    std::string out;
    for (const std::string& word : words_) {
        out += word;
        out += '\n';
    }
    return out;
}

std::string word_list_path() {
    g_autofree char* built = g_build_filename(g_get_user_config_dir(), program().folder.c_str(),
                                              kWordListFileName, static_cast<char*>(nullptr));
    return built;
}

Result<WordList> read_word_list(const std::string& path) {
    Result<std::string> text = read_list_file(path);
    if (!text.is_ok()) {
        return Result<WordList>::err(text.error());
    }
    return Result<WordList>::ok(WordList::parse(text.value()));
}

Error word_not_added(const std::string& path, std::string_view word, const std::string& reason) {
    return Error{fill(tr("Could not add {word} to {path}: {reason}"),
                      {{"word", std::string(word)}, {"path", path}, {"reason", reason}})};
}

namespace {

// False: another program has written the list in the meantime, and nothing is written here.
Result<bool> try_add_to_word_list(const std::string& path, std::string_view word, bool last) {
    const auto refused = [&path, word](const std::string& reason) {
        return Result<bool>::err(word_not_added(path, word, reason));
    };
    if (!is_list_word(word)) {
        return refused(tr("not a word"));
    }
    const FileTurn turn(path);
    const FileMark seen = FileMark::of(path);
    Result<std::string> text = read_list_file(path);
    if (!text.is_ok()) {
        return refused(path_error_reason(path, text.error().message));
    }
    // A word written in UTF-8 into a file of another encoding would spoil it for both.
    if (!g_utf8_validate(text.value().data(), static_cast<gssize>(text.value().size()), nullptr)) {
        return refused(tr("the word list is not UTF-8 text"));
    }
    if (WordList::parse(text.value()).contains(word)) {
        return Result<bool>::ok(true);
    }
    const std::string written = with_line(std::move(text).value(), word);
    if (written.size() > kWordListLimit) {
        return refused(tr(kWordListTooLarge));
    }
    g_autofree char* folder = g_path_get_dirname(path.c_str());
    if (g_mkdir_with_parents(folder, 0700) != 0) {
        return refused(g_strerror(errno));
    }
    Result<bool> saved = rewrite_file_as_seen(path, written, last ? FileMark::of(path) : seen);
    if (!saved.is_ok()) {
        return refused(saved.error().message);
    }
    return saved;
}

} // namespace

Status add_to_word_list(const std::string& path, std::string_view word) {
    for (int i = 1;; ++i) {
        const Result<bool> added = try_add_to_word_list(path, word, i >= kMostRewrites);
        if (!added) {
            return Status::err(added.error());
        }
        if (added.value()) {
            return ok_status();
        }
    }
}

} // namespace vermilion
