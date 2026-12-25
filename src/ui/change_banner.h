// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The strip above a document's text that says its file changed on disk, with two or three buttons.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>

#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// A horizontal box with a label and three text buttons, in this order: the first is the main answer
// (for example "Reload"), the second the other one (for example "Keep mine"), the third an extra
// one that is shown only when it has a label (for example "Show diff"). Before them stands "Merge",
// also shown only when it has a label. It has the style class
// "vm-change-banner" and starts hidden. It decides nothing: a click calls the matching callback and
// the owner hides the banner, or not. GtkInfoBar is deprecated in GTK 4, hence a plain box.
class ChangeBanner {
public:
    struct Callbacks {
        std::function<void()> primary;    // the first button was clicked
        std::function<void()> secondary;  // the second button was clicked
        std::function<void()> third;      // the third button was clicked
        std::function<void()> merge = {}; // the button before the first was clicked
    };

    // The callbacks may hide the banner or show it again; they must not destroy the banner or the
    // page that owns it (the click is still being handled).
    explicit ChangeBanner(Callbacks callbacks);
    ~ChangeBanner();

    ChangeBanner(const ChangeBanner&) = delete;
    ChangeBanner& operator=(const ChangeBanner&) = delete;

    GtkWidget* widget() const { return box_.get(); }

    // Sets the text and the button labels and makes the banner visible. The third button is shown
    // with `third_label` when it is not empty and hidden when it is, and so is the one before the
    // first with `merge_label`. Showing a banner that is
    // already visible replaces what it says, those two included.
    void show(const std::string& text, const std::string& primary_label,
              const std::string& secondary_label, const std::string& third_label,
              const std::string& merge_label = {});

    void hide();
    // Says nothing from now on, and hides once the window has been drawn three times: for the end
    // of a load. The view below grows with it, and GTK 4.14 lays the lines of a text that it has
    // not drawn yet out over and over when it changes its height: a file of 6 MB took gigabytes.
    void hide_after_drawing();
    // False from either on.
    bool visible() const;
    // After hide_after_drawing(), until it has gone.
    bool leaving() const { return leaving_ != 0; }

    // The text that is shown; empty after hide().
    const std::string& text() const { return text_; }

private:
    void stay();

    Callbacks callbacks_;
    gtkx::ObjectPtr<GtkWidget> box_; // the page's box owns it too
    GtkWidget* label_ = nullptr;     // borrowed; owned by box_
    GtkWidget* merge_ = nullptr;     // borrowed; owned by box_
    GtkWidget* primary_ = nullptr;   // borrowed; owned by box_
    GtkWidget* secondary_ = nullptr; // borrowed; owned by box_
    GtkWidget* third_ = nullptr;     // borrowed; owned by box_
    std::string text_;
    guint leaving_ = 0; // the tick callback of hide_after_drawing(), or 0
    int frames_left_ = 0;
    gtkx::SignalConnection merge_clicked_;
    gtkx::SignalConnection primary_clicked_;
    gtkx::SignalConnection secondary_clicked_;
    gtkx::SignalConnection third_clicked_;
};

} // namespace vermilion::ui
