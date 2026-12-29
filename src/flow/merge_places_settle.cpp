// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tells whose lines are whose after a step: what was taken out of the places of a merge, and which
// of it was put in again, for all places together.

#include <glib.h>

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "flow/merge_places.h"

namespace vermilion {

namespace {

int characters_of(std::string_view text) {
    return static_cast<int>(g_utf8_strlen(text.data(), static_cast<gssize>(text.size())));
}

// The lines of a text, without their breaks. A break at the end begins no other line.
std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        lines.push_back(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    return lines;
}

std::shared_ptr<const std::string> joined(const std::vector<std::string_view>& lines,
                                          std::size_t from, std::size_t to) {
    std::string text;
    for (std::size_t i = from; i < to; ++i) {
        text.append(lines[i]).push_back('\n');
    }
    return std::make_shared<const std::string>(std::move(text));
}

// A blank line or a brace stands in many places: by itself it says nothing of where it came from.
bool telling(std::string_view line) {
    return std::any_of(line.begin(), line.end(), [](char c) {
        return g_ascii_isalnum(c) || static_cast<unsigned char>(c) >= 0x80;
    });
}

} // namespace

class MergePlaces::Settle {
public:
    explicit Settle(MergePlaces& of) : places_(of), text_(of.text_), matches_(of.spots_.size()) {}

    void run() {
        const bool more = places_.changed_ && places_.came_to_ - places_.came_from_ > 1;
        for (Spot& spot : places_.spots_) {
            look(spot, spot.main);
            for (Part& part : spot.apart) {
                look(spot, part);
            }
        }
        if (more && std::any_of(places_.spots_.begin(), places_.spots_.end(),
                                [](const Spot& spot) { return !spot.lost.empty(); })) {
            read_lines();
            find();
        }
        for (std::size_t i = 0; i < places_.spots_.size(); ++i) {
            gather(i);
        }
    }

private:
    // A line that came whole, in characters of the text.
    struct Line {
        std::string_view text;
        int begin = 0;
        int end = 0;                   // with its break
        std::optional<std::size_t> of; // the spot it belongs to
    };

    void look(Spot& spot, Part& part);
    void lose(Spot& spot, const Part& part, std::string_view now);
    void read_lines();
    void find();
    std::optional<std::size_t> find_run(const std::vector<std::string_view>& lines, int expected);
    void find_pieces(std::size_t spot, const Lost& lost, std::vector<Lost>& left);
    void claim(std::size_t spot, std::size_t first, std::size_t count);
    void gather(std::size_t index);
    void trim(std::size_t index, const Part& part, std::vector<Part>& out) const;
    bool whole(const Part& part) const {
        return text_.starts_line(part.begin) &&
               (part.end == text_.characters() || text_.starts_line(part.end));
    }

    MergePlaces& places_;
    EditedText& text_;
    std::string came_;
    std::vector<Line> lines_;
    std::unordered_map<std::string_view, std::vector<std::size_t>> where_;
    std::vector<std::vector<Part>> matches_; // of each spot
};

// What is left of a part that was touched, and what went from it.
void MergePlaces::Settle::look(Spot& spot, Part& part) {
    if (!part.touched) {
        return;
    }
    if (part.lines && !part.lines->empty()) {
        if (part.gone && text_.piece(part.begin, part.end) != *part.lines) {
            spot.lost.push_back(Lost{part.lines, part.begin, part.from});
        } else if (!part.gone) {
            const std::string now = text_.piece(part.begin, part.end);
            lose(spot, part, now);
            // Of a line that went with the break before it nothing is left but its own break.
            if (now == "\n" && !text_.starts_line(part.begin)) {
                part.begin = part.end;
            } else if ((places_.took_ || places_.came_to_ - places_.came_from_ > 1) &&
                       now.size() > part.lines->size() && whole(part)) {
                // Lines that were moved or pasted to its start are not of it.
                const std::string& old = *part.lines;
                const std::size_t more = now.size() - old.size();
                if (now[more - 1] == '\n' && now.compare(more, old.size(), old) == 0) {
                    part.begin += characters_of(std::string_view(now).substr(0, more));
                }
            }
        }
    }
    part.gone = false;
    part.from = 0;
}

// The lines between the same start and the same end that are not there any more, each run of them
// by itself. A line that is typed in is there still: it is the one in its place that has a letter
// in common with it at either end.
void MergePlaces::Settle::lose(Spot& spot, const Part& part, std::string_view now) {
    if (now == *part.lines) {
        return;
    }
    // Only the lines between the same start and the same end are looked at one by one.
    const std::string_view before = *part.lines;
    const std::size_t most = std::min(before.size(), now.size());
    const auto differ = std::mismatch(before.begin(), before.begin() + most, now.begin());
    std::size_t head = static_cast<std::size_t>(differ.first - before.begin());
    std::size_t tail = 0;
    while (tail < most - head && before[before.size() - 1 - tail] == now[now.size() - 1 - tail]) {
        ++tail;
    }
    const bool typing = before.size() - head - tail <= 4; // one letter went at most
    const std::size_t start = before.substr(0, head).rfind('\n');
    head = start == std::string_view::npos ? 0 : start + 1;
    const std::size_t end = before.find('\n', before.size() - tail);
    tail = end == std::string_view::npos ? 0 : before.size() - end - 1;
    const std::vector<std::string_view> old =
        split(before.substr(head, before.size() - tail - head));
    const std::vector<std::string_view> left = split(now.substr(head, now.size() - tail - head));
    std::unordered_map<std::string_view, int> there;
    for (const std::string_view line : left) {
        ++there[line];
    }
    const bool pairs = typing && old.size() <= left.size();
    std::size_t run = 0;                            // where the lines began that went together
    int at = characters_of(before.substr(0, head)); // behind the start of the part
    int run_at = at;
    for (std::size_t i = 0; i < old.size(); ++i) {
        const auto found = there.find(old[i]);
        bool stays = found != there.end() && found->second-- > 0;
        stays = stays || (pairs && !old[i].empty() && !left[i].empty() &&
                          (old[i].front() == left[i].front() || old[i].back() == left[i].back()));
        if (stays) {
            if (run < i) {
                spot.lost.push_back(Lost{joined(old, run, i), part.begin, run_at});
            }
            run = i + 1;
        }
        at += characters_of(old[i]) + 1;
        run_at = stays ? at : run_at;
    }
    if (run < old.size()) {
        spot.lost.push_back(Lost{joined(old, run, old.size()), part.begin, run_at});
    }
}

void MergePlaces::Settle::read_lines() {
    const int from = text_.line_start(text_.line_of(places_.came_from_));
    const int to = text_.line_start(text_.line_of(places_.came_to_) + 1);
    came_ = text_.piece(from, to);
    const int all = text_.characters();
    int at = from;
    for (const std::string_view text : split(came_)) {
        const int end = at + characters_of(text);
        if (at >= places_.came_from_ && end <= places_.came_to_) {
            lines_.push_back(Line{text, at, std::min(end + 1, all), std::nullopt});
        }
        at = end + 1;
    }
    // Lines that stood there before are of the place that they were of.
    const auto keep = [this](std::size_t index, const Part& part) {
        if (part.loose || part.begin == part.end || !part.lines) {
            return;
        }
        const std::string& old = *part.lines;
        const int size = characters_of(old);
        if (size > part.end - part.begin || text_.piece(part.end - size, part.end) != old) {
            return;
        }
        auto line = std::lower_bound(lines_.begin(), lines_.end(), part.end - size,
                                     [](const Line& one, int place) { return one.begin < place; });
        for (; line != lines_.end() && line->end <= part.end; ++line) {
            line->of = index;
        }
    };
    for (std::size_t i = 0; i < places_.spots_.size(); ++i) {
        keep(i, places_.spots_[i].main);
        for (const Part& part : places_.spots_[i].apart) {
            keep(i, part);
        }
    }
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        where_[lines_[i].text].push_back(i);
    }
}

// Whole runs first, for every place, and only then what is left of them line by line: a run says
// better whose a line is that stands in several.
void MergePlaces::Settle::find() {
    std::vector<Spot>& spots = places_.spots_;
    for (std::size_t i = 0; i < spots.size(); ++i) {
        std::vector<Lost> left;
        for (Lost& lost : spots[i].lost) {
            const std::vector<std::string_view> lines = split(*lost.lines);
            if (const auto first = find_run(lines, lost.at + lost.from)) {
                claim(i, *first, lines.size());
            } else {
                left.push_back(std::move(lost));
            }
        }
        spots[i].lost = std::move(left);
    }
    for (std::size_t i = 0; i < spots.size(); ++i) {
        std::vector<Lost> left;
        for (const Lost& lost : spots[i].lost) {
            find_pieces(i, lost, left);
        }
        spots[i].lost = std::move(left);
        // Nothing is missing any more that a larger change took away.
        if (!matches_[i].empty() && spots[i].lost.empty()) {
            spots[i].unsure = false;
        }
    }
}

// The run of lines that is nearest to where they were, among those that are nobody's yet.
std::optional<std::size_t> MergePlaces::Settle::find_run(const std::vector<std::string_view>& lines,
                                                         int expected) {
    constexpr std::size_t kMostLooks = 1000; // of a line that is there very often
    const auto rare =
        static_cast<std::size_t>(std::max_element(lines.begin(), lines.end(),
                                                  [](std::string_view a, std::string_view b) {
                                                      return a.size() < b.size();
                                                  }) -
                                 lines.begin());
    const auto found = where_.find(lines[rare]);
    if (found == where_.end()) {
        return std::nullopt;
    }
    const std::vector<std::size_t>& at = found->second;
    const auto fits = [&](std::size_t line) {
        if (line < rare || line - rare + lines.size() > lines_.size()) {
            return false;
        }
        for (std::size_t k = 0; k < lines.size(); ++k) {
            const Line& one = lines_[line - rare + k];
            if (one.of || one.text != lines[k]) {
                return false;
            }
        }
        return true;
    };
    const auto distance = [&](std::size_t line) {
        return line < rare ? 0 : std::abs(lines_[line - rare].begin - expected);
    };
    auto up = std::lower_bound(at.begin(), at.end(), expected, [&](std::size_t line, int place) {
        return line < rare || lines_[line - rare].begin < place;
    });
    auto down = up;
    for (std::size_t looks = 0; looks < kMostLooks && (up != at.end() || down != at.begin());
         ++looks) {
        const bool above =
            up == at.end() || (down != at.begin() && distance(*(down - 1)) < distance(*up));
        const std::size_t line = above ? *--down : *up++;
        if (fits(line)) {
            return line - rare;
        }
    }
    return std::nullopt;
}

void MergePlaces::Settle::find_pieces(std::size_t spot, const Lost& lost, std::vector<Lost>& left) {
    const std::vector<std::string_view> lines = split(*lost.lines);
    std::size_t kept = 0; // the first line that is neither found nor left yet
    const auto leave = [&](std::size_t to) {
        if (kept < to) {
            left.push_back(Lost{joined(lines, kept, to), lost.at, lost.from});
        }
    };
    for (std::size_t k = 0; k < lines.size(); ++k) {
        if (!telling(lines[k])) {
            continue;
        }
        const auto first = find_run({lines[k]}, lost.at + lost.from);
        if (!first) {
            continue;
        }
        const auto free = [&](std::size_t line, std::size_t of) {
            return !lines_[line].of && lines_[line].text == lines[of];
        };
        std::size_t up = 0;
        while (k - up > kept && *first > up && free(*first - up - 1, k - up - 1)) {
            ++up;
        }
        std::size_t down = 1;
        while (k + down < lines.size() && *first + down < lines_.size() &&
               free(*first + down, k + down)) {
            ++down;
        }
        claim(spot, *first - up, up + down);
        leave(k - up);
        kept = k + down;
        k = kept - 1;
    }
    leave(lines.size());
}

void MergePlaces::Settle::claim(std::size_t spot, std::size_t first, std::size_t count) {
    for (std::size_t i = first; i < first + count; ++i) {
        lines_[i].of = spot;
    }
    Part part;
    part.begin = lines_[first].begin;
    part.end = lines_[first + count - 1].end;
    matches_[spot].push_back(std::move(part));
}

// The part without the lines that are of other places.
void MergePlaces::Settle::trim(std::size_t index, const Part& part, std::vector<Part>& out) const {
    Part rest = part;
    auto line = std::lower_bound(lines_.begin(), lines_.end(), part.begin,
                                 [](const Line& one, int place) { return one.begin < place; });
    for (; line != lines_.end() && line->end <= part.end; ++line) {
        if (!line->of || *line->of == index) {
            continue;
        }
        if (rest.begin < line->begin) {
            Part before = rest;
            before.end = line->begin;
            out.push_back(std::move(before));
        }
        rest.begin = line->end;
    }
    if (rest.begin < rest.end) {
        out.push_back(std::move(rest));
    }
}

// All that stands of a place: those that touch are one, and one of them is where the place is.
void MergePlaces::Settle::gather(std::size_t index) {
    Spot& spot = places_.spots_[index];
    std::vector<Part>& found = matches_[index];
    const bool any = spot.main.touched || !found.empty() ||
                     std::any_of(spot.apart.begin(), spot.apart.end(),
                                 [](const Part& part) { return part.touched; });
    if (!any) {
        return;
    }
    const bool had = spot.main.lines != nullptr;
    const int at = spot.main.begin;
    std::vector<Part> parts;
    // What was put in where nothing was left is the place's, unless its own lines have come.
    const auto take = [&](const Part& part) {
        const bool own = std::any_of(found.begin(), found.end(), [&](const Part& one) {
            return one.begin < part.end && part.begin < one.end;
        });
        if (part.begin < part.end &&
            !(part.loose && (own || (!found.empty() && spot.lost.empty())))) {
            trim(index, part, parts);
        }
    };
    take(spot.main);
    const int main_at = parts.empty() ? -1 : parts.front().begin;
    std::for_each(spot.apart.begin(), spot.apart.end(), take);
    parts.insert(parts.end(), found.begin(), found.end());
    if (parts.empty()) {
        Part empty;
        empty.begin = empty.end = at;
        empty.lines = had ? std::make_shared<const std::string>() : nullptr;
        empty.touched = false;
        spot.main = std::move(empty);
        spot.apart.clear();
        return;
    }
    std::sort(parts.begin(), parts.end(),
              [](const Part& a, const Part& b) { return a.begin < b.begin; });
    std::vector<Part> together;
    for (Part& part : parts) {
        if (!together.empty() && part.begin <= together.back().end) {
            together.back().end = std::max(together.back().end, part.end);
            together.back().touched = true;
        } else {
            together.push_back(std::move(part));
        }
    }
    for (Part& part : together) {
        // A line that shares its line with one outside is looked at again when it is whole.
        if (part.touched && whole(part)) {
            part.lines = std::make_shared<const std::string>(text_.piece(part.begin, part.end));
        }
        part.touched = !whole(part);
        part.loose = false;
        if (!part.lines) {
            part.lines = std::make_shared<const std::string>();
        }
    }
    auto main = std::find_if(together.begin(), together.end(), [main_at](const Part& part) {
        return part.begin <= main_at && main_at < part.end;
    });
    if (main == together.end()) {
        main = std::max_element(together.begin(), together.end(), [](const Part& a, const Part& b) {
            return a.end - a.begin < b.end - b.begin;
        });
    }
    spot.main = std::move(*main);
    together.erase(main);
    spot.apart = std::move(together);
}

void MergePlaces::settle() {
    const auto touched = [](const Spot& spot) {
        return spot.main.touched || std::any_of(spot.apart.begin(), spot.apart.end(),
                                                [](const Part& part) { return part.touched; });
    };
    if (changed_ || std::any_of(spots_.begin(), spots_.end(), touched)) {
        Settle(*this).run();
    }
    changed_ = false;
    took_ = false;
}

} // namespace vermilion
