// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads lines when they are asked for and when there is time, and makes Pango's attributes of what
// was read.

#include "ui/own_colours.h"

#include <algorithm>
#include <string>
#include <utility>

#include "ui/languages.h"

namespace vermilion::ui {

namespace {

// How long the reading may hold a drawing up, and how long each of its turns is after that.
constexpr std::int64_t kDrawUs = 8000;
constexpr std::int64_t kTurnUs = 8000;
// Looks that take longer count: a line may take a fifth of a second (core/highlight_line.cpp), and
// some screens have a hundred lines.
constexpr std::int64_t kSlowUs = 2000;
constexpr std::int64_t kLongTurnUs = 50000;
constexpr std::size_t kMostReady = 500; // lines

std::optional<GdkRGBA> colour_of(const std::optional<std::string>& value) {
    GdkRGBA colour;
    if (!value.has_value() || gdk_rgba_parse(&colour, value->c_str()) == FALSE) {
        return std::nullopt;
    }
    return colour;
}

guint16 part_of(float value) {
    return static_cast<guint16>(std::clamp(value, 0.0F, 1.0F) * 65535 + 0.5F);
}

// What Pango is told of a part of a line.
void add_attributes(PangoAttrList* list, const TextStyle& style,
                    const std::optional<GdkRGBA>& foreground, const LineLooks::Look& part) {
    const auto add = [&](PangoAttribute* attribute) {
        attribute->start_index = static_cast<guint>(part.start);
        attribute->end_index = static_cast<guint>(part.end);
        pango_attr_list_insert(list, attribute);
    };
    if (foreground.has_value()) {
        add(pango_attr_foreground_new(part_of(foreground->red), part_of(foreground->green),
                                      part_of(foreground->blue)));
    }
    if (style.bold.has_value()) {
        add(pango_attr_weight_new(*style.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL));
    }
    if (style.italic.has_value()) {
        add(pango_attr_style_new(*style.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL));
    }
    if (style.underline.value_or(false)) {
        add(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
    }
    if (style.strikethrough.value_or(false)) {
        add(pango_attr_strikethrough_new(TRUE));
    }
    if (style.scale.has_value()) {
        add(pango_attr_scale_new(*style.scale));
    }
}

} // namespace

OwnColours::OwnColours(OwnText& text, std::function<void(int, int)> again)
    : text_(text), again_(std::move(again)), changes_(text) {}

OwnColours::~OwnColours() {
    if (source_ != 0) {
        g_source_remove(source_);
    }
}

void OwnColours::set_language(const LanguageInfo* language) {
    if (language != language_) {
        language_ = language;
        restart();
        if (language_told_) {
            language_told_();
        }
    }
}

void OwnColours::set_scheme(std::shared_ptr<const StyleScheme> scheme) {
    if (scheme != scheme_) {
        scheme_ = std::move(scheme);
        styles_.clear();
        ready_.clear();
        unmade_.clear();
        again_(0, text_.state().lines());
    }
}

void OwnColours::restart() {
    read_.reset();
    styles_.clear(); // another language gives the numbers of its looks anew
    ready_.clear();
    unmade_.clear();
    plain_to_ = plain_from_;
    told_stopped_ = false;
    ChangedLines::Change old;
    changes_.take(&old); // what is read now is the text as it is
    if (language_ != nullptr && languages().find(language_->id) != nullptr) { // or it is gone
        if (auto highlighter = languages().highlighter(language_->id)) {
            read_ = std::make_unique<HighlightText>(
                std::move(highlighter), text_.state().lines(), [this](int line) {
                    const TextState& state = text_.state();
                    const int end = line + 1 < state.lines() ? state.line_start(line + 1) - 1
                                                             : state.characters();
                    return state.piece(state.line_start(line), end);
                });
            schedule();
        } else {
            g_warning("Vermilion: the language %s: %s", language_->id.c_str(),
                      languages().read_error().c_str());
        }
    }
    again_(0, text_.state().lines());
}

void OwnColours::take_edits() {
    ChangedLines::Change change;
    if (!changes_.take(&change)) {
        return;
    }
    read_->changed(change.first, change.gone, change.come);
    // What was ready behind the edit stays so, with other numbers.
    std::map<int, Ready> behind;
    for (auto at = ready_.lower_bound(change.first); at != ready_.end();) {
        if (at->first >= change.first + change.gone) {
            behind.emplace_hint(behind.end(), at->first + change.come - change.gone,
                                std::move(at->second));
        }
        at = ready_.erase(at);
    }
    ready_.merge(behind);
    std::set<int> unmade;
    for (const int line : unmade_) {
        if (line < change.first || line >= change.first + change.gone) {
            unmade.insert(line < change.first ? line : line + change.come - change.gone);
        }
    }
    unmade_ = std::move(unmade);
    if (plain_from_ < plain_to_) { // where they are now does not matter much: more are asked again
        plain_from_ = std::min(plain_from_, change.first);
        plain_to_ = std::max(plain_to_ + change.come - change.gone, change.first + change.come);
    }
    schedule();
}

bool OwnColours::read_to(int line, std::int64_t limit_us) {
    take_edits();
    line = std::min(line, read_->lines() - 1);
    if (read_->known() <= line) {
        const std::int64_t end = g_get_monotonic_time() + limit_us;
        read_->read_past(line, [end] { return g_get_monotonic_time() < end; });
        int first = 0;
        int last = 0;
        if (read_->take_reread(&first, &last)) {
            ready_.erase(ready_.lower_bound(first), ready_.lower_bound(last));
            again_(first, last);
            if (reread_told_) {
                reread_told_(first, last);
            }
        }
        if (plain_from_ < plain_to_ && read_->known() >= std::min(plain_to_, read_->lines())) {
            again_(plain_from_, plain_to_);
            plain_to_ = plain_from_;
        }
    }
    return read_->known() > line;
}

void OwnColours::prepare(int /*first*/, int last) {
    if (read_ != nullptr && changes_.any()) {
        read_to(last - 1, kDrawUs);
    }
}

// Null for a line that is not read yet, and when there is no language.
const OwnColours::Ready* OwnColours::ready(int line) {
    if (read_ == nullptr) {
        return nullptr;
    }
    take_edits();
    if (line >= read_->known()) {
        // Once in a drawing it is waited for; those that come after it are asked for again too.
        const bool waited = plain_from_ < plain_to_;
        const std::int64_t begin = g_get_monotonic_time();
        if (waited || waited_enough() || !read_to(line, kDrawUs)) {
            plain_from_ = waited ? std::min(plain_from_, line) : line;
            plain_to_ = waited ? std::max(plain_to_, line + 1) : line + 1;
            schedule();
            return nullptr;
        }
        spent(begin);
    }
    if (waited_enough() && ready_.count(line) == 0) {
        if (std::exchange(new_drawing_, false)) {
            unmade_from_ = line;
        }
        unmade_.insert(line);
        schedule();
        return nullptr;
    }
    return &made(line);
}

// Of a known line, whatever it takes.
const OwnColours::Ready& OwnColours::made(int line) {
    if (const auto known = ready_.find(line); known != ready_.end()) {
        return known->second;
    }
    if (ready_.size() >= kMostReady) {
        ready_.clear();
    }
    const std::int64_t begin = g_get_monotonic_time();
    const Ready& one = ready_.emplace(line, made_ready(line)).first->second;
    spent(begin);
    return one;
}

void OwnColours::spent(std::int64_t since) {
    const std::int64_t took = g_get_monotonic_time() - since;
    if (took > kSlowUs) {
        spent_us_ += took;
        schedule(); // the next turn of work() forgets it: this is about one drawing
    }
}

bool OwnColours::waited_enough() const {
    return spent_us_ >= kDrawUs && !waits_;
}

// Some of the lines that were left plain.
void OwnColours::make_some() {
    const std::int64_t end = g_get_monotonic_time() + kTurnUs;
    while (!unmade_.empty() && g_get_monotonic_time() < end) {
        auto next = unmade_.lower_bound(unmade_from_);
        next = next == unmade_.end() ? unmade_.begin() : next;
        const int line = *next;
        unmade_.erase(next);
        if (line < read_->known()) { // or it is among the plain ones that wait to be read
            made(line);
        }
        again_(line, line + 1);
    }
}

const OwnColours::Style& OwnColours::style_of(LookId look) {
    const auto known = styles_.find(look);
    if (known != styles_.end()) {
        return known->second;
    }
    Style made;
    for (const std::string& name : read_->highlighter().styles(look)) {
        if (const TextStyle* one = scheme_->find(name, read_->highlighter().language())) {
            made.style = made.style.under(*one);
        }
    }
    made.foreground = colour_of(made.style.foreground);
    made.background = colour_of(made.style.background);
    made.ground = colour_of(made.style.line_background);
    return styles_.emplace(look, std::move(made)).first->second;
}

OwnColours::Ready OwnColours::made_ready(int line) {
    Ready out;
    LineLooks looks;
    read_->looks(line, &looks);
    out.classes = std::move(looks.classes);
    if (scheme_ == nullptr || looks.looks.empty()) {
        return out;
    }
    out.letters = {pango_attr_list_new(), pango_attr_list_unref};
    std::string text; // of the line, once it is needed: bytes are made characters
    int byte = 0;
    int place = 0;
    const auto place_of = [&](int to) {
        if (text.empty()) {
            text = text_.piece(text_.line_start(line), text_.line_start(line + 1));
        }
        place += static_cast<int>(g_utf8_strlen(text.data() + byte, to - byte));
        byte = to;
        return place;
    };
    for (const LineLooks::Look& part : looks.looks) {
        const Style& style = style_of(part.look);
        add_attributes(out.letters.get(), style.style, style.foreground, part);
        if (style.background.has_value()) {
            const int from = place_of(part.start);
            out.marks.push_back({from, place_of(part.end), *style.background});
        }
        if (style.ground.has_value()) {
            out.ground = style.ground;
        }
    }
    return out;
}

PangoAttrList* OwnColours::letters(int line) {
    const Ready* found = ready(line);
    return found != nullptr && found->letters ? pango_attr_list_ref(found->letters.get()) : nullptr;
}

void OwnColours::marks(int line, std::vector<OwnViewMark>& marks) {
    if (const Ready* found = ready(line)) {
        marks.insert(marks.end(), found->marks.begin(), found->marks.end());
    }
}

const GdkRGBA* OwnColours::ground(int line) {
    const Ready* found = ready(line);
    return found != nullptr && found->ground.has_value() ? &*found->ground : nullptr;
}

const std::vector<LineLooks::Classes>& OwnColours::classes_of(int line) {
    static const std::vector<LineLooks::Classes> kNone;
    if (read_ != nullptr) {
        take_edits();
    }
    const bool known = read_ != nullptr && line >= 0 && line < read_->known();
    return known ? made(line).classes : kNone;
}

int OwnColours::classes_at(int place) {
    const int line = text_.line_of(place);
    if (line != bytes_line_ || text_.number() != bytes_in_ || text_.stepping()) {
        const std::string all = text_.piece(text_.line_start(line), text_.line_start(line + 1));
        bytes_.clear();
        for (std::size_t i = 0; i < all.size(); ++i) {
            if ((static_cast<unsigned char>(all[i]) & 0xC0) != 0x80) {
                bytes_.push_back(static_cast<int>(i));
            }
        }
        bytes_line_ = line;
        bytes_in_ = text_.number();
    }
    const auto at = static_cast<std::size_t>(place - text_.line_start(line));
    if (at >= bytes_.size()) {
        return 0;
    }
    const std::vector<LineLooks::Classes>& parts = classes_of(line);
    const auto part =
        std::upper_bound(parts.begin(), parts.end(), bytes_[at],
                         [](int byte, const LineLooks::Classes& one) { return byte < one.end; });
    return part != parts.end() && part->start <= bytes_[at] ? part->classes : 0;
}

void OwnColours::finish() {
    wait_for_looks();
    while (read_ != nullptr && !read_to(read_->lines() - 1, G_USEC_PER_SEC)) {
    }
}

// After every drawing, so that the window goes on.
void OwnColours::schedule() {
    if (source_ == 0) {
        source_ = g_idle_add_full(
            GTK_TEXT_VIEW_PRIORITY_VALIDATE + 5,
            [](gpointer data) -> gboolean {
                auto* colours = static_cast<OwnColours*>(data);
                colours->source_ = 0;
                colours->work();
                return G_SOURCE_REMOVE;
            },
            this, nullptr); // the destructor removes it
    }
}

void OwnColours::work() {
    if (read_ == nullptr) {
        return;
    }
    spent_us_ = 0;
    new_drawing_ = true;
    // First what is in view and plain, then the rest.
    const bool waited = plain_from_ < plain_to_;
    take_edits();
    if (!waited && !unmade_.empty()) {
        make_some();
        schedule();
        return;
    }
    const std::int64_t begin = g_get_monotonic_time();
    const bool done = read_to((waited ? plain_to_ : read_->lines()) - 1, kTurnUs);
    if (!done && waited && read_->known() > plain_from_ &&
        g_get_monotonic_time() - begin > kLongTurnUs) {
        const int from = std::exchange(plain_from_, read_->known()); // these need not wait for all
        again_(from, plain_from_);
    }
    if (!done || !read_->complete()) {
        schedule();
    } else if (read_->highlighter().stopped() && !std::exchange(told_stopped_, true)) {
        tell_stopped_language(language_->name);
    }
}

} // namespace vermilion::ui
