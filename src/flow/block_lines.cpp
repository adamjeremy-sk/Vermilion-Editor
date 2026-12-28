// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Compares how far lines are indented, from the one asked about up and down.

#include "flow/block_lines.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>

namespace vermilion {

namespace {

constexpr int kMostOfLine = 500; // characters: the rest of a line changes nothing
constexpr int kMostContinued = 100;

struct Line {
    int indent = -1; // columns; -1 for one that says nothing: empty, or with a # at its beginning
    std::string words;

    bool says() const { return indent >= 0; }
};

bool begins_with(std::string_view text, std::string_view with) {
    return text.substr(0, with.size()) == with;
}

bool closes(const Line& line) {
    const std::string_view words = line.words;
    if (words.empty()) {
        return false;
    }
    if (std::string_view(")]}").find(words[0]) != std::string_view::npos ||
        begins_with(words, "</")) {
        return true;
    }
    const std::string_view word =
        words.substr(0, words.find_first_not_of("abcdefghijklmnopqrstuvwxyz"));
    constexpr std::string_view kWords[] = {"end", "fi", "done", "esac", "endif", "endfunction"};
    return std::find(std::begin(kWords), std::end(kWords), word) != std::end(kWords);
}

bool opens_alone(const Line& line) {
    return !line.words.empty() && line.words[0] == '{';
}

// Whether its last word, but for a comment, is a bracket that begins a block: a function that is
// handed on in the middle of a statement, a list of JSON.
bool ends_open(const std::string& words) {
    std::string_view code = words;
    code = code.substr(0, std::min(code.find(" //"), code.find(" #")));
    const std::size_t end = code.find_last_not_of(" \t");
    return end != std::string_view::npos && (code[end] == '{' || code[end] == '[');
}

// How many more ( and [ are opened than closed. What stands between quotes is left out.
int left_open(const std::string& words) {
    int open = 0;
    char quote = '\0';
    for (std::size_t i = 0; i < words.size(); ++i) {
        const char c = words[i];
        if (quote != '\0') {
            i += c == '\\' ? 1 : 0;
            quote = c == quote ? '\0' : quote;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '/' && i + 1 < words.size() && words[i + 1] == '/') {
            break;
        } else {
            open += c == '(' || c == '[' ? 1 : c == ')' || c == ']' ? -1 : 0;
        }
    }
    return open;
}

class Finder {
public:
    Finder(const EditedText& text, int tab_width, const std::function<bool(int)>& inside, int from)
        : text_(text), tab_(std::max(1, tab_width)), inside_(inside),
          lines_(text.line_of(text.characters()) + 1), low_(std::max(0, from - kBlockReach)),
          high_(std::min(lines_ - 1, from + kBlockReach)) {}

    const Line& at(int line) {
        const auto known = seen_.find(line);
        return known != seen_.end() ? known->second : seen_.emplace(line, read(line)).first->second;
    }

    // The next line that says something, from `line` on; -1 when there is none in reach.
    int next(int line, int way) {
        while (low_ <= line && line <= high_ && !at(line).says()) {
            line += way;
        }
        return low_ <= line && line <= high_ ? line : -1;
    }
    // The first above or below `line` with at most this indentation, which ends a block. Only such
    // a line is asked whether it is inside something.
    int no_deeper(int line, int way, int indent) {
        do {
            line = next(line + way, way);
        } while (line >= 0 && (at(line).indent > indent || inside(line)));
        return line;
    }
    bool inside(int line) const { return inside_ && inside_(line); }
    bool ends_in_reach(int way) const { return way < 0 ? low_ == 0 : high_ == lines_ - 1; }

    // The last line of the statement that begins at `line`: brackets may stay open over several,
    // until one of them begins a block.
    // One of Lisp, which begins with a bracket, is told by its indentation alone.
    int statement_end(int line) {
        const std::string& words = at(line).words;
        if (words.empty() || words[0] == '(' || ends_open(words)) {
            return line;
        }
        int open = left_open(words);
        for (int i = 0, now = line; open > 0 && i < kMostContinued; ++i) {
            now = next(now + 1, 1);
            if (now < 0) {
                return line;
            }
            open += left_open(at(now).words);
            if (open <= 0 || ends_open(at(now).words)) {
                return now;
            }
        }
        return line;
    }

    // Where the line that begins the block is `line`: an { of its own stands under its words.
    int with_words(int line) {
        if (!opens_alone(at(line))) {
            return line;
        }
        const int above = next(line - 1, -1);
        return above >= 0 && at(above).indent == at(line).indent && !closes(at(above)) ? above
                                                                                       : line;
    }
    // The first line of the statement that `line` is in: brackets that are open above it.
    int statement_start(int line) {
        for (int i = 0; i < kMostContinued && at(line).indent > 0; ++i) {
            const int above = no_deeper(line, -1, at(line).indent - 1);
            if (above < 0 || statement_end(above) < line) {
                break;
            }
            line = above;
        }
        return line;
    }
    // Down from the last line of what begins the block.
    std::optional<BlockLines> down_from(int first, int head_end, int indent) {
        const int end = no_deeper(head_end, 1, indent);
        if (end < 0) {
            if (!ends_in_reach(1)) {
                return std::nullopt;
            }
            return BlockLines{first, last_of(head_end, lines_ - 1, indent)};
        }
        return BlockLines{first, closes(at(end)) ? end : last_of(head_end, end - 1, indent)};
    }

private:
    // Up from `line`, over what was passed: a note before the next function is not of this one.
    int last_of(int head_end, int line, int indent) {
        while (line > head_end && at(line).indent <= indent) {
            --line;
        }
        return line;
    }

    Line read(int line) {
        const int start = text_.line_start(line);
        std::string all =
            text_.piece(start, std::min(text_.line_start(line + 1), start + kMostOfLine));
        const std::size_t end = all.find_last_not_of(" \t\r\n");
        if (end == std::string::npos) {
            return {};
        }
        all.resize(end + 1);
        int indent = 0;
        std::size_t i = 0;
        for (; all[i] == ' ' || all[i] == '\t'; ++i) {
            indent = all[i] == '\t' ? (indent / tab_ + 1) * tab_ : indent + 1;
        }
        return {all[0] == '#' ? -1 : indent, all.substr(i)};
    }

    const EditedText& text_;
    int tab_;
    const std::function<bool(int)>& inside_;
    int lines_;
    int low_;
    int high_;
    std::map<int, Line> seen_;
};

} // namespace

std::optional<BlockLines> block_around(const EditedText& text, int line, int tab_width,
                                       const std::function<bool(int)>& inside) {
    Finder find(text, tab_width, inside, line);
    int here = find.next(line, 1);
    while (here >= 0 && find.inside(here)) {
        here = find.next(here + 1, 1);
    }
    here = here >= 0 ? here : find.next(line, -1);
    if (here < 0) {
        return std::nullopt;
    }
    const bool on_it = here == line;
    here = find.statement_start(here);
    const int indent = find.at(here).indent;
    if (on_it) { // does it begin a block?
        int head_end = find.statement_end(here);
        int under = find.next(head_end + 1, 1);
        if (under >= 0 && !opens_alone(find.at(here)) && opens_alone(find.at(under)) &&
            find.at(under).indent == indent) {
            head_end = under;
            under = find.next(under + 1, 1);
        }
        if (under >= 0 && find.at(under).indent > indent) {
            return find.down_from(find.with_words(here), head_end, indent);
        }
    }
    if (closes(find.at(here))) {
        const int above = find.next(here - 1, -1);
        if (above >= 0 && find.at(above).indent > indent) {
            const int first = find.no_deeper(here, -1, indent);
            return first < 0 ? std::nullopt
                             : std::optional<BlockLines>(
                                   {find.with_words(find.statement_start(first)), here});
        }
    }
    if (indent == 0) {
        return std::nullopt;
    }
    int first = find.no_deeper(here, -1, indent - 1);
    if (first < 0) {
        return std::nullopt;
    }
    const int own = find.at(first).indent;
    first = find.statement_start(first); // a function's words may take several lines
    return find.down_from(find.with_words(first), here, std::max(own, find.at(first).indent));
}

} // namespace vermilion
