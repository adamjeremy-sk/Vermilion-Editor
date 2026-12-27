// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Status bar of the main window: message, Language, Tab Width, Encoding, Line Ending, Ln/Col, mode.

#pragma once

#include <gtk/gtk.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "core/text_words.h"
#include "core/translate.h"
#include "flow/glib_timer.h"
#include "gtkx/object_ptr.h"

namespace vermilion::ui {

// What the status bar shows for the active document.
struct CursorStatus {
    int line = 1;   // 1-based
    int column = 1; // 1-based, a tab counts as the columns it covers
    bool overwrite = false;
    unsigned tab_width = 4;
    bool tabs = false; // the Tab key types a tab, not spaces
    std::string language = tr("Plain Text");
    std::string encoding = "UTF-8";
    std::string line_ending = "LF"; // "Mixed" while a file keeps more than one kind
};

class StatusBar {
public:
    StatusBar();

    StatusBar(const StatusBar&) = delete;
    StatusBar& operator=(const StatusBar&) = delete;

    GtkWidget* widget() const { return box_.get(); }

    void show_document(const CursorStatus& status);

    // Hides the document panels; only the message panel stays.
    void show_no_document();

    // The word count, "1,204 words", with a selection "35 of 1,204 words"; a click shows the
    // characters and lines. Hidden without `document`, and by show_no_document().
    void show_counts(const std::optional<TextCount>& document,
                     const std::optional<TextCount>& selection);

    // Replaces the text of the message panel at the left. It goes after kMessageMs, so that what
    // was true of another tab or an earlier command does not stay. One that is `lasting` stays
    // until the next one, and comes back once, together with every other lasting one, when that has
    // been there for kOverLastingMs: a start with a file says "Opened" right after it has said what
    // is wrong with the settings and with a language file, and somebody is to read all three.
    void show_message(const std::string& message, bool lasting = false);
    // Takes a lasting message away that is true no more; another one stays.
    void end_message(const std::string& message);
    static constexpr unsigned kMessageMs = 20000;
    static constexpr unsigned kOverLastingMs = 4000;
    void set_message_ms(unsigned ms, unsigned over_lasting_ms) { // for the tests
        message_ms_ = ms;
        over_lasting_ms_ = over_lasting_ms;
    }

private:
    std::array<GtkWidget*, 6> panels() const;
    void show_lasting();
    void bring_back();

    gtkx::ObjectPtr<GtkWidget> box_;
    unsigned message_ms_ = kMessageMs;
    GlibTimer message_goes_;
    unsigned over_lasting_ms_ = kOverLastingMs;
    std::vector<std::string> lasting_; // those that are shown, or that come back
    bool lasting_shown_ = false;
    GtkWidget* message_ = nullptr;     // the labels are borrowed; box_ owns them
    GtkWidget* counts_ = nullptr;      // a menu button
    GtkWidget* counts_more_ = nullptr; // what a click on it shows
    GtkWidget* language_ = nullptr;
    GtkWidget* tab_width_ = nullptr;
    GtkWidget* encoding_ = nullptr;
    GtkWidget* line_ending_ = nullptr;
    GtkWidget* position_ = nullptr;
    GtkWidget* mode_ = nullptr;
};

} // namespace vermilion::ui
