// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Gives a state of the text away, and puts in what comes.

#include "ui/view_clipboard.h"

#include <algorithm>

#include "ui/clipboard_reader.h"
#include "ui/own_view.h"
#include "ui/row_scroll.h"
#include "ui/text_content.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

ViewClipboard::ViewClipboard(GtkWidget* view, OwnText& text) : view_(view), text_(text) {
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_MIDDLE);
    g_signal_connect(click, "pressed",
                     G_CALLBACK(+[](GtkGestureClick*, int, double x, double y, gpointer self) {
                         static_cast<ViewClipboard*>(self)->middle_click(x, y);
                     }),
                     this);
    gtk_widget_add_controller(view_, GTK_EVENT_CONTROLLER(click)); // it goes with the view
}

void ViewClipboard::drop() {
    waiting_.clear();
    if (view_ != nullptr && primary_) {
        GdkClipboard* primary = gtk_widget_get_primary_clipboard(view_);
        if (gdk_clipboard_get_content(primary) == primary_.get()) {
            gdk_clipboard_set_content(primary, nullptr);
        }
    }
    primary_ = {};
    view_ = nullptr;
}

bool ViewClipboard::editable() const {
    return view_ != nullptr && own_view_typing(view_).editable();
}

std::vector<PlaceRange> ViewClipboard::parts() const {
    const TextSelection selection = text_.selection();
    TextLayout& layout = own_view_layout(view_);
    std::vector<PlaceRange> parts;
    int from = selection.start();
    if (given_ || layout.has_folds()) {
        const int last = text_.line_of(selection.end());
        for (int line = text_.line_of(from); line <= last; ++line) {
            if (given_ ? !given_(line) : layout.hidden(line)) {
                parts.push_back({from, std::max(from, text_.line_start(line))});
                from = std::min(text_.line_start(line + 1), selection.end());
            }
        }
    }
    parts.push_back({from, selection.end()});
    return parts;
}

gtkx::ObjectPtr<GdkContentProvider> ViewClipboard::selected() const {
    return text_content(text_.state(), parts());
}

void ViewClipboard::copy() const {
    if (!text_.selection().empty()) {
        gdk_clipboard_set_content(gtk_widget_get_clipboard(view_), selected().get());
    }
}

void ViewClipboard::tell_primary() {
    if (!text_.selection().empty()) {
        primary_ = selected();
        gdk_clipboard_set_content(gtk_widget_get_primary_clipboard(view_), primary_.get());
    }
}

void ViewClipboard::remove() {
    const TextSelection selection = text_.selection();
    if (editable() && !selection.empty()) {
        text_.replace(selection.start(), selection.end(), {});
        own_view_scroll(view_).bring_into_view(text_.selection().cursor);
        own_view_cursor(view_).rest();
    }
}

void ViewClipboard::cut() {
    copy();
    remove();
}

void ViewClipboard::paste() {
    own_view_typing(view_).end_unfinished();
    paste_from(gtk_widget_get_clipboard(view_), text_.selection().cursor);
}

void ViewClipboard::paste_from(GdkClipboard* clipboard, int at) {
    waiting_.push_back(std::make_shared<LatePaste>(text_, at, [this] { return editable(); }));
    const std::weak_ptr<LatePaste> place = waiting_.back();
    read_clipboard(clipboard, [this, place](const ClipboardText& got) {
        const std::shared_ptr<LatePaste> here = place.lock();
        if (!here) {
            return; // the view is gone, and this object with it
        }
        waiting_.remove(here);
        const bool put = got.text && here->put_in(*got.text);
        const ClipboardMiss miss = got.text ? ClipboardMiss::Locked : got.miss;
        if (!put && miss != ClipboardMiss::NoText) {
            tell_missed_paste(miss);
        } else if (here->end() >= 0 && here->end() == text_.selection().cursor) {
            own_view_scroll(view_).bring_into_view(here->end());
            own_view_cursor(view_).rest();
        }
    });
}

// The primary selection goes to the place of the click. A click into what is selected here is
// nothing: it would be put in its own place.
void ViewClipboard::middle_click(double x, double y) {
    gboolean on = FALSE;
    g_object_get(gtk_widget_get_settings(view_), "gtk-enable-primary-paste", &on, nullptr);
    if (on == FALSE || x < own_view_scroll(view_).beside() || !editable()) {
        return;
    }
    gtk_widget_grab_focus(view_);
    own_view_typing(view_).end_unfinished();
    const int at = own_view_place_at(view_, x, y);
    const TextSelection selected = text_.selection();
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(view_);
    if (gdk_clipboard_is_local(primary) != FALSE && !selected.empty() && selected.start() <= at &&
        at <= selected.end()) {
        return;
    }
    paste_from(primary, at);
}

} // namespace vermilion::ui
