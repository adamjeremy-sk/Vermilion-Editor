// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Goes the steps of a PangoLayout one by one, for one line that is not wrapped; or none of them,
// when each letter is as wide as the others.

#include "ui/pango_measure.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "gtkx/object_ptr.h"
#include "ui/piece_layout.h"

namespace vermilion::ui {

namespace {

// Pango looks for the ends of sentences too, and reads on to the end of the text for each word in
// one without a full stop. So it is given a window at a time; each begins where the one before it
// found a place to wrap, at least so far from its end that what follows cannot matter there.
constexpr int kWindow = 4000; // characters
constexpr int kMargin = 200;

using Places = std::vector<PangoLogAttr>; // before each character, and behind the last

int place_to_part(const Places& found, int count) {
    int cursor = 0;
    for (int at = count - kMargin; at > count / 2; --at) {
        const PangoLogAttr& place = found[static_cast<std::size_t>(at)];
        if (place.is_line_break != 0) {
            return at;
        }
        if (cursor == 0 && place.is_cursor_position != 0) {
            cursor = at;
        }
    }
    return cursor > 0 ? cursor : count - kMargin; // one letter of thousands of characters
}

Places places_of(std::string_view line, int characters) {
    Places places(static_cast<std::size_t>(characters) + 1);
    Places found;
    const char* from = line.data();
    const char* const end = line.data() + line.size();
    for (int done = 0;;) {
        const int count = std::min(kWindow, characters - done);
        const bool last = done + count == characters;
        const char* const to = last ? end : g_utf8_offset_to_pointer(from, count);
        found.assign(static_cast<std::size_t>(count) + 1, PangoLogAttr{});
        pango_default_break(from, static_cast<int>(to - from), nullptr, found.data(), count + 1);
        const int part = last ? count : place_to_part(found, count);
        // What is known of the first place is from the window before, which saw both its sides.
        const int skip = done > 0 ? 1 : 0;
        std::copy(found.begin() + skip, found.begin() + part + 1, places.begin() + done + skip);
        if (last) {
            return places;
        }
        from = g_utf8_offset_to_pointer(from, part);
        done += part;
    }
}

// The blocks of Unicode whose letters go to the left (Hebrew, Arabic and what is kin to them).
bool goes_left(gunichar c) {
    return (c >= 0x590 && c < 0x900) || c == 0x200F || (c >= 0xFB1D && c < 0xFE00) ||
           (c >= 0xFE70 && c < 0xFEFF) || (c >= 0x10800 && c < 0x11000) ||
           (c >= 0x1E800 && c < 0x1F000);
}

// The first letter with a direction decides. Pango's own question is out of use since 1.44.
bool begins_at_the_right(PangoContext* context, std::string_view line) {
    const char* const end = line.data() + line.size();
    for (const char* at = line.data(); at < end; at = g_utf8_next_char(at)) {
        const gunichar c = g_utf8_get_char(at);
        if (g_unichar_isalpha(c) != FALSE || c == 0x200E || c == 0x200F) {
            return goes_left(c);
        }
    }
    const PangoDirection base = pango_context_get_base_dir(context);
    return base == PANGO_DIRECTION_RTL || base == PANGO_DIRECTION_WEAK_RTL;
}

struct FreeItems {
    void operator()(GList* items) const {
        g_list_free_full(items,
                         [](gpointer item) { pango_item_free(static_cast<PangoItem*>(item)); });
    }
};
struct FreeGlyphs {
    void operator()(PangoGlyphString* glyphs) const { pango_glyph_string_free(glyphs); }
};

// The steps of a PangoLayout, for any line.
MeasuredLine shaped(PangoContext* context, std::string_view line, PangoAttrList* looks) {
    MeasuredLine out;
    const int bytes = static_cast<int>(line.size());
    out.right_to_left = begins_at_the_right(context, line);
    if (line.empty()) {
        return out;
    }
    const int characters = static_cast<int>(g_utf8_strlen(line.data(), bytes));
    out.characters = characters;
    Places places = places_of(line, characters);
    const std::unique_ptr<GList, FreeItems> items(pango_itemize_with_base_dir(
        context, out.right_to_left ? PANGO_DIRECTION_RTL : PANGO_DIRECTION_LTR, line.data(), 0,
        bytes, looks, nullptr));
    const std::unique_ptr<PangoGlyphString, FreeGlyphs> glyphs(pango_glyph_string_new());
    const PangoShapeFlags flags = pango_context_get_round_glyph_positions(context) != FALSE
                                      ? PANGO_SHAPE_ROUND_POSITIONS
                                      : PANGO_SHAPE_NONE;
    std::vector<int> widths;
    const auto usual = gtkx::ObjectPtr<PangoFont>::adopt(
        pango_context_load_font(context, pango_context_get_font_description(context)));
    const PangoFont* font = nullptr;
    auto fonts = std::make_shared<LineFonts>();
    bool others = false;
    out.letters.reserve(static_cast<std::size_t>(characters));
    int at = 0;
    for (GList* i = items.get(); i != nullptr; i = i->next) {
        auto* item = static_cast<PangoItem*>(i->data);
        const char* text = line.data() + item->offset;
        if (item->analysis.font != font) {
            font = item->analysis.font;
            others = others || font != usual.get();
            fonts->parts.push_back({at, std::unique_ptr<PangoFontDescription, LineFonts::FreeFont>(
                                            pango_font_describe(item->analysis.font))});
        }
        PangoLogAttr* place = places.data() + at;
        // What the language says of it: Thai has no blanks between its words.
        pango_tailor_break(text, item->length, &item->analysis, item->offset, place,
                           item->num_chars + 1);
        widths.assign(static_cast<std::size_t>(item->num_chars), 0);
        if (*text != '\t') { // LineLayout knows how far a tab goes
            pango_shape_with_flags(text, item->length, line.data(), bytes, &item->analysis,
                                   glyphs.get(), flags);
            PangoGlyphItem shaped{};
            shaped.item = item;
            shaped.glyphs = glyphs.get();
            pango_glyph_item_get_logical_widths(&shaped, line.data(), widths.data());
        }
        for (const int width : widths) {
            if (at == 0 || place->is_cursor_position != 0) {
                Letter letter;
                letter.at = at;
                letter.level = item->analysis.level;
                letter.may_wrap = at > 0 && place->is_line_break != 0;
                // A blank without a width is one too: no row may begin before it.
                letter.blank = place->is_white != 0 || g_utf8_get_char(text) == 0x200B;
                letter.tab = *text == '\t';
                out.letters.push_back(letter);
            }
            out.letters.back().width += static_cast<float>(width) / PANGO_SCALE;
            ++at;
            ++place;
            text = g_utf8_next_char(text);
        }
    }
    if (others) {
        out.fonts = std::move(fonts);
    }
    return out;
}

// The letters of a font that are all equally wide, in each of its faces, and stand alone: nothing
// joins them or turns them. Such letters need not be shaped to be measured. A font that draws two
// of them as one, "fi" as wide as one letter, has none of them (Nimbus Mono PS).
class EvenLetters {
public:
    // Those of the context's font as it is now.
    static EvenLetters& of(PangoContext* context) {
        constexpr char kKey[] = "vermilion-even-letters";
        auto* known = static_cast<EvenLetters*>(g_object_get_data(G_OBJECT(context), kKey));
        const guint serial = pango_context_get_serial(context);
        if (known == nullptr || known->serial_ != serial) {
            known = new EvenLetters(context, serial);
            g_object_set_data_full(G_OBJECT(context), kKey, known,
                                   [](gpointer old) { delete static_cast<EvenLetters*>(old); });
        }
        return *known;
    }

    float width() const { return width_; } // 0: the font's letters are not equally wide

    bool has(PangoContext* context, gunichar letter) {
        if (letter >= even_.size() || width_ == 0) {
            return false;
        }
        const std::size_t block = letter / kBlock;
        if (!tried_[block]) {
            tried_[block] = true;
            try_out(context, static_cast<gunichar>(block * kBlock));
        }
        return width_ != 0 && even_[letter];
    }

private:
    static constexpr std::size_t kBlock = 128;

    EvenLetters(PangoContext* context, guint serial) : serial_(serial) {
        const MeasuredLine some = shaped(context, "iW. ", nullptr);
        const float first = some.letters.front().width;
        const bool even = std::all_of(some.letters.begin(), some.letters.end(),
                                      [first](const Letter& one) { return one.width == first; });
        width_ = even ? first : 0;
    }

    // Signs that Unicode lets stand alone and go to the right. No blanks but the common one, no
    // marks that join the letter before them, no soft hyphen.
    static bool ordinary(gunichar c) {
        return (c >= 0x20 && c < 0x7F) || (c >= 0xA1 && c < 0x250 && c != 0xAD) ||
               (c >= 0x370 && c < 0x483 && g_unichar_isdefined(c) != FALSE) ||
               (c >= 0x48A && c < 0x530 && g_unichar_isdefined(c) != FALSE);
    }

    // Each letter beside each other one, both ways: "abacad...". It takes less than a millisecond.
    bool stand_alone(PangoContext* context, PangoAttrList* looks) const {
        std::string text;
        for (char a = '!'; a <= '~'; ++a) {
            for (char b = a; b <= '~'; ++b) {
                text += a;
                text += b;
            }
        }
        const MeasuredLine line = shaped(context, text, looks);
        return line.letters.size() == text.size() &&
               std::all_of(line.letters.begin(), line.letters.end(),
                           [this](const Letter& one) { return one.width == width_; });
    }

    // All of a block at once, in each face: to try one takes as long.
    void try_out(PangoContext* context, gunichar first) {
        std::vector<gunichar> letters;
        std::string text;
        for (gunichar c = first; c < first + kBlock && c < even_.size(); ++c) {
            if (ordinary(c)) {
                char bytes[6];
                text.append(bytes, static_cast<std::size_t>(g_unichar_to_utf8(c, bytes)));
                letters.push_back(c);
                even_[c] = true;
            }
        }
        for (const PangoWeight weight : {PANGO_WEIGHT_NORMAL, PANGO_WEIGHT_BOLD}) {
            for (const PangoStyle style : {PANGO_STYLE_NORMAL, PANGO_STYLE_ITALIC}) {
                PangoAttrList* looks = pango_attr_list_new();
                pango_attr_list_insert(looks, pango_attr_weight_new(weight));
                pango_attr_list_insert(looks, pango_attr_style_new(style));
                const MeasuredLine line = shaped(context, text, looks);
                if (first == 0 && !stand_alone(context, looks)) {
                    width_ = 0;
                }
                pango_attr_list_unref(looks);
                for (std::size_t i = 0; i < letters.size(); ++i) {
                    even_[letters[i]] = even_[letters[i]] &&
                                        line.letters.size() == letters.size() &&
                                        line.letters[i].width == width_;
                }
            }
        }
    }

    guint serial_;
    float width_ = 0;
    std::array<bool, 0x530> even_{};
    std::array<bool, 0x530 / kBlock + 1> tried_{};
};

// Whether the looks leave the letters of a font with even ones as wide as they are.
bool keeps_widths(PangoAttrList* looks) {
    bool keeps = true;
    if (looks != nullptr) {
        PangoAttrList* none = pango_attr_list_filter(
            looks,
            [](PangoAttribute* one, gpointer all) -> gboolean {
                switch (one->klass->type) {
                case PANGO_ATTR_FOREGROUND:
                case PANGO_ATTR_BACKGROUND:
                case PANGO_ATTR_UNDERLINE:
                case PANGO_ATTR_STRIKETHROUGH:
                    break;
                case PANGO_ATTR_WEIGHT: { // the two that were tried
                    const int weight = pango_attribute_as_int(one)->value;
                    *static_cast<bool*>(all) =
                        *static_cast<bool*>(all) &&
                        (weight == PANGO_WEIGHT_NORMAL || weight == PANGO_WEIGHT_BOLD);
                    break;
                }
                case PANGO_ATTR_STYLE:
                    *static_cast<bool*>(all) =
                        *static_cast<bool*>(all) &&
                        pango_attribute_as_int(one)->value != PANGO_STYLE_OBLIQUE;
                    break;
                default:
                    *static_cast<bool*>(all) = false;
                }
                return FALSE; // it stays in the list
            },
            &keeps);
        g_clear_pointer(&none, pango_attr_list_unref);
    }
    return keeps;
}

// Fills `out` when every letter of the line is an even one or a tab; false otherwise.
bool measure_evenly(PangoContext* context, std::string_view line, PangoAttrList* looks, bool wrap,
                    MeasuredLine* out) {
    EvenLetters& even = EvenLetters::of(context);
    if (even.width() == 0 || out->right_to_left || !keeps_widths(looks)) {
        return false;
    }
    out->letters.reserve(line.size());
    const float width = even.width();
    const char* const end = line.data() + line.size();
    int place = 0;
    bool behind_blank = false;
    for (const char* at = line.data(); at < end; at = g_utf8_next_char(at), ++place) {
        const gunichar c = g_utf8_get_char(at);
        Letter letter;
        letter.at = place;
        letter.tab = c == '\t';
        if (!letter.tab && !even.has(context, c)) {
            out->letters.clear();
            return false;
        }
        letter.width = letter.tab ? 0 : width;
        letter.blank = letter.tab || c == ' ';
        letter.may_wrap = behind_blank && !letter.blank;
        behind_blank = letter.blank;
        out->letters.push_back(letter);
    }
    out->characters = place;
    if (wrap && place > 0) {
        const Places places = places_of(line, place);
        for (std::size_t i = 1; i < out->letters.size(); ++i) {
            out->letters[i].may_wrap = places[i].is_line_break != 0;
        }
    }
    return true;
}

} // namespace

MeasuredLine pango_measure(PangoContext* context, std::string_view line, PangoAttrList* looks,
                           bool wrap) {
    MeasuredLine out;
    out.right_to_left = begins_at_the_right(context, line);
    return line.empty() || measure_evenly(context, line, looks, wrap, &out)
               ? out
               : shaped(context, line, looks);
}

} // namespace vermilion::ui
