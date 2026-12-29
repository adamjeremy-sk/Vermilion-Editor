// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The colours of a text of our own by its language and scheme, as the looks of a view ask for them.

#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "core/highlight_text.h"
#include "core/language_list.h"
#include "core/style_scheme.h"
#include "text/changed_lines.h"
#include "text/own_text.h"
#include "ui/own_view.h"

namespace vermilion::ui {

// The text is read line by line as core/highlight_text.h does it: what is in view when it is laid
// out, the rest while the program has nothing else to do. A line that cannot be read in a few
// milliseconds is plain at first, and so is one whose looks would have a drawing wait after those
// of other lines have; `again` is told when it, or a line that an edit further up has coloured
// otherwise, is to be asked for once more. Main loop only.
class OwnColours {
public:
    // `text` must outlive this object. `again` gets the lines from the first up to the second.
    OwnColours(OwnText& text, std::function<void(int, int)> again);
    ~OwnColours();

    OwnColours(const OwnColours&) = delete;
    OwnColours& operator=(const OwnColours&) = delete;

    // Null (plain text) at first. The language stays where it is: in ui/languages.h's list.
    void set_language(const LanguageInfo* language);
    const LanguageInfo* language() const { return language_; }
    // Null at first: nothing is coloured.
    void set_scheme(std::shared_ptr<const StyleScheme> scheme);

    // Before the lines from `first` up to `last` are laid out: reads what edits have changed, and
    // tells of those that look otherwise now, so that none is drawn in old colours.
    void prepare(int first, int last);

    // For OwnViewLooks, or to be put together with other looks.
    PangoAttrList* letters(int line);
    void marks(int line, std::vector<OwnViewMark>& marks);
    const GdkRGBA* ground(int line);

    // The parts of a line that are something else than plain text (LanguageClass), in bytes, once
    // the line is known. They hold until the next call or the next edit.
    const std::vector<LineLooks::Classes>& classes_of(int line);
    // Those of the character at a place, a set of LanguageClass.
    int classes_at(int place);

    // Whether there is anything to read: a language, and its file is right.
    bool reads() const { return read_ != nullptr; }
    // Reads on until `line` is known, for `limit_us` at most. Whether it is known.
    bool know(int line, std::int64_t limit_us) {
        return read_ == nullptr || read_to(line, limit_us);
    }
    // What to run once the text has another language, and for lines (from the first up to the
    // second) that are something else than before because of an edit further up. One listener; null
    // for none.
    void listen(std::function<void()> language, std::function<void(int, int)> reread) {
        language_told_ = std::move(language);
        reread_told_ = std::move(reread);
    }

    // From now on no line is plain because its looks take long: for printing.
    void wait_for_looks() { waits_ = true; }
    // The same, and reads the whole text: for the tests.
    void finish();

private:
    struct Style { // of TextStyle, ready to be used
        TextStyle style;
        std::optional<GdkRGBA> foreground;
        std::optional<GdkRGBA> background;
        std::optional<GdkRGBA> ground;
    };

    // A line that was asked for, ready to be drawn again.
    struct Ready {
        std::shared_ptr<PangoAttrList> letters; // nothing for a plain one
        std::vector<OwnViewMark> marks;
        std::optional<GdkRGBA> ground;
        std::vector<LineLooks::Classes> classes;
    };

    void restart();
    void take_edits();
    bool read_to(int line, std::int64_t limit_us);
    const Ready* ready(int line);
    const Ready& made(int line);
    Ready made_ready(int line);
    const Style& style_of(LookId look);
    void schedule();
    void work();
    void make_some();
    // For the drawing: what a line took since then, and whether the others are not waited for.
    void spent(std::int64_t since);
    bool waited_enough() const;

    OwnText& text_;
    std::function<void(int, int)> again_;
    ChangedLines changes_;
    const LanguageInfo* language_ = nullptr;
    std::shared_ptr<const StyleScheme> scheme_;
    std::unique_ptr<HighlightText> read_; // null: nothing to colour
    std::map<LookId, Style> styles_;
    std::map<int, Ready> ready_; // by line: some screens full
    // Lines that were shown plain since they were not read yet: from the first up to the second.
    int plain_from_ = 0;
    int plain_to_ = 0;
    // Lines that were shown plain since the looks of others had taken long in the same drawing;
    // made first is what stands from `unmade_from_` on, which the last drawing asked for.
    std::set<int> unmade_;
    int unmade_from_ = 0;
    bool new_drawing_ = true;
    std::int64_t spent_us_ = 0; // on slow lines since the last turn of work()
    bool waits_ = false;
    guint source_ = 0;
    bool told_stopped_ = false; // tell_stopped_language(), once for each language
    std::function<void()> language_told_;
    std::function<void(int, int)> reread_told_;
    // The line that classes_at() was asked about last: the byte where each character begins.
    std::uint64_t bytes_in_ = 0; // of that state of the text
    int bytes_line_ = -1;
    std::vector<int> bytes_;
};

} // namespace vermilion::ui
