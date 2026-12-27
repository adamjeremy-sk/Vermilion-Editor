// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the ways around what GTK keeps (src/ui/kept_by_gtk.h), on a real display (they skip
// without one).

#include "ui/kept_by_gtk.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "gtkx/object_ptr.h"
#include "ui/diff_text_view.h"
#include "ui/editor_text_view.h"

namespace {

bool g_display = false;

class KeptByGtkTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        buffer_ = vermilion::gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
        gtk_text_buffer_set_text(text(), "one two three", -1);
    }

    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    GtkTextBuffer* text() const { return GTK_TEXT_BUFFER(buffer_.get()); }

    // Shows `view` with an entry above it.
    void show(GtkWidget* view) {
        view_ = GTK_TEXT_VIEW(view);
        window_ = gtk_window_new();
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        entry_ = gtk_entry_new();
        gtk_box_append(GTK_BOX(box), entry_);
        gtk_box_append(GTK_BOX(box), view);
        gtk_window_set_child(GTK_WINDOW(window_), box);
        gtk_window_present(GTK_WINDOW(window_));
        while (g_main_context_iteration(nullptr, FALSE) != FALSE) {
        }
    }

    static void settle() {
        const gint64 end = g_get_monotonic_time() + 300 * G_GINT64_CONSTANT(1000);
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
    }

    void select(int from, int to) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(text(), &start, from);
        gtk_text_buffer_get_iter_at_offset(text(), &end, to);
        gtk_text_buffer_select_range(text(), &end, &start);
    }

    std::string whole() const {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(text(), &start, &end);
        char* got = gtk_text_buffer_get_text(text(), &start, &end, TRUE);
        std::string result = got;
        g_free(got);
        return result;
    }

    GdkClipboard* clipboard() const { return gtk_widget_get_clipboard(GTK_WIDGET(view_)); }
    bool clipboard_holds_a_buffer() const {
        // The clipboard itself also names what GTK could make of the text.
        GdkContentFormats* formats =
            gdk_content_provider_ref_formats(gdk_clipboard_get_content(clipboard()));
        const bool found =
            gdk_content_formats_contain_gtype(formats, GTK_TYPE_TEXT_BUFFER) != FALSE;
        gdk_content_formats_unref(formats);
        return found;
    }
    std::string clipboard_text() const {
        GdkContentProvider* content = gdk_clipboard_get_content(clipboard()); // borrowed
        GValue value = G_VALUE_INIT;
        g_value_init(&value, G_TYPE_STRING);
        std::string found;
        if (content != nullptr && gdk_content_provider_get_value(content, &value, nullptr)) {
            found = g_value_get_string(&value);
        }
        g_value_unset(&value);
        return found;
    }

    vermilion::gtkx::ObjectPtr<GtkTextBuffer> buffer_;
    GtkWidget* window_ = nullptr;
    GtkWidget* entry_ = nullptr;
    GtkTextView* view_ = nullptr;
};

TEST_F(KeptByGtkTest, AReleasedTextIsEmptyAndNobodyHearsOfIt) {
    int heard = 0;
    g_signal_connect(
        text(), "changed",
        G_CALLBACK(+[](GtkTextBuffer*, gpointer count) { ++*static_cast<int*>(count); }), &heard);
    vermilion::ui::release_text(text());
    EXPECT_EQ(whole(), "");
    EXPECT_EQ(heard, 0);
    EXPECT_FALSE(gtk_text_buffer_get_can_undo(text()));
}

// By the signals and by the actions of the view's own menu.
TEST_F(KeptByGtkTest, EveryWayToCopyAndCutPutsPlainTextOnTheClipboard) {
    show(vermilion::ui::editor_text_view_new(buffer_.get()));
    select(0, 3);
    g_signal_emit_by_name(view_, "copy-clipboard");
    EXPECT_EQ(clipboard_text(), "one");
    EXPECT_FALSE(clipboard_holds_a_buffer());
    select(4, 7);
    gtk_widget_activate_action(GTK_WIDGET(view_), "clipboard.copy", nullptr);
    EXPECT_EQ(clipboard_text(), "two");
    EXPECT_FALSE(clipboard_holds_a_buffer());
    g_signal_emit_by_name(view_, "cut-clipboard");
    EXPECT_EQ(whole(), "one  three");
    EXPECT_EQ(clipboard_text(), "two");
    EXPECT_FALSE(clipboard_holds_a_buffer());
    g_signal_emit_by_name(view_, "copy-clipboard"); // nothing is selected now
    EXPECT_EQ(clipboard_text(), "two");
}

TEST_F(KeptByGtkTest, CutInAReadOnlyViewOnlyCopies) {
    show(vermilion::ui::diff_text_view_new());
    gtk_text_view_set_buffer(view_, text());
    gtk_text_view_set_editable(view_, FALSE);
    select(0, 3);
    g_signal_emit_by_name(view_, "cut-clipboard");
    EXPECT_EQ(clipboard_text(), "one");
    EXPECT_FALSE(clipboard_holds_a_buffer());
    EXPECT_EQ(whole(), "one two three");
}

// Every program of a display shares one primary selection, and a test beside this one that selects
// something takes it away from the entry, as X means it. That is not so for a whole second; a
// selection that the text itself takes back is.
TEST_F(KeptByGtkTest, AnEntryTakesItsSelectionAndTheTextKeepsItsOwn) {
    show(vermilion::ui::editor_text_view_new(buffer_.get()));
    gtk_editable_set_text(GTK_EDITABLE(entry_), "word");
    int from = 0;
    int to = 0;
    for (int i = 0; i < 50 && to != 4; ++i) {
        g_usleep(static_cast<gulong>(i) * 1000);
        gtk_widget_grab_focus(GTK_WIDGET(view_));
        select(4, 7);
        {
            const vermilion::ui::KeepSelection keep(view_, entry_);
            gtk_widget_grab_focus(entry_); // this selects too
            gtk_editable_select_region(GTK_EDITABLE(entry_), 0, -1);
        }
        while (g_main_context_iteration(nullptr, FALSE) != FALSE) {
        }
        gtk_editable_get_selection_bounds(GTK_EDITABLE(entry_), &from, &to);
    }
    EXPECT_EQ(from, 0);
    EXPECT_EQ(to, 4);
    GtkTextIter start;
    GtkTextIter end;
    ASSERT_TRUE(gtk_text_buffer_get_selection_bounds(text(), &start, &end));
    EXPECT_EQ(gtk_text_iter_get_offset(&start), 4);
    EXPECT_EQ(gtk_text_iter_get_offset(&end), 7);
    const vermilion::ui::KeepSelection none(nullptr, entry_);
}

// The lines that a comparison has folded are not in view, and not in what is copied.
TEST_F(KeptByGtkTest, WhatIsHiddenIsNotCopied) {
    GtkWidget* pane = vermilion::ui::diff_text_view_new();
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(pane), text());
    show(pane);
    GtkTextTag* tag =
        gtk_text_buffer_create_tag(text(), nullptr, "invisible", TRUE, nullptr); // borrowed
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_iter_at_offset(text(), &start, 4);
    gtk_text_buffer_get_iter_at_offset(text(), &end, 8);
    gtk_text_buffer_apply_tag(text(), tag, &start, &end);
    select(0, 13);
    g_signal_emit_by_name(view_, "copy-clipboard");
    EXPECT_EQ(clipboard_text(), "one three");
}

// SOAK-1 of 0.10.0: the label of every closed tab stayed until the program ended.
TEST_F(KeptByGtkTest, ALabelGoesWithItsTab) {
    GtkWidget* window = gtk_window_new();
    GtkWidget* notebook = gtk_notebook_new();
    gtk_window_set_child(GTK_WINDOW(window), notebook);
    const auto add = [notebook](gpointer* gone, bool held) {
        GtkWidget* label = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_box_append(GTK_BOX(label), gtk_label_new("tab"));
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook), gtk_label_new("page"), label);
        *gone = label;
        g_object_add_weak_pointer(G_OBJECT(label), gone);
        return held ? vermilion::gtkx::ObjectPtr<GtkWidget>::ref(label)
                    : vermilion::gtkx::ObjectPtr<GtkWidget>();
    };
    gpointer labels[4] = {};
    add(&labels[0], false);
    const vermilion::gtkx::ObjectPtr<GtkWidget> held = add(&labels[1], true);
    add(&labels[2], false);
    add(&labels[3], false);
    gtk_window_present(GTK_WINDOW(window));
    settle();
    vermilion::ui::remove_page(GTK_NOTEBOOK(notebook), 0);
    vermilion::ui::remove_page(GTK_NOTEBOOK(notebook), 0);
    settle();
    EXPECT_EQ(labels[0], nullptr);
    ASSERT_NE(labels[1], nullptr) << "somebody else holds it";
    EXPECT_EQ(G_OBJECT(labels[1])->ref_count, 1U);
    vermilion::ui::free_label_with(GTK_NOTEBOOK(notebook), 0);
    vermilion::ui::free_label_with(GTK_NOTEBOOK(notebook), 1);
    gtk_window_destroy(GTK_WINDOW(window));
    settle();
    EXPECT_EQ(labels[2], nullptr);
    EXPECT_EQ(labels[3], nullptr);
}

// LB-82: an edit that selects something else at its end lost that in every third round or so. The
// tests beside this one share the display and its one primary selection, and may take it, too.
TEST_F(KeptByGtkTest, WhatAnEditSelectsStaysSelected) {
    show(vermilion::ui::editor_text_view_new(text()));
    int lost = 0;
    constexpr int kRounds = 200;
    for (int i = 0; i < kRounds; ++i) {
        gtk_text_buffer_set_text(text(), "one two three", -1);
        select(4, 7);
        {
            const vermilion::ui::QuietSelection quiet(text());
            GtkTextIter start;
            GtkTextIter end;
            gtk_text_buffer_get_selection_bounds(text(), &start, &end);
            gtk_text_buffer_delete(text(), &start, &end);
            gtk_text_buffer_insert(text(), &start, "2", -1);
            gtk_text_buffer_place_cursor(text(), &start);
            select(6, 11);
        }
        for (int turn = 0; turn < 12; ++turn) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(200);
        }
        lost += gtk_text_buffer_get_has_selection(text()) == FALSE ? 1 : 0;
    }
    EXPECT_LT(lost, kRounds / 5);
}

// A key that is handled before the look for a lost selection: what the person did holds.
TEST_F(KeptByGtkTest, AMoveOfThePersonIsNotUndone) {
    show(vermilion::ui::editor_text_view_new(text()));
    for (int i = 0; i < 20; ++i) {
        gtk_text_buffer_set_text(text(), "one two three", -1);
        select(4, 7);
        {
            const vermilion::ui::QuietSelection quiet(text());
            GtkTextIter start;
            GtkTextIter end;
            gtk_text_buffer_get_selection_bounds(text(), &start, &end);
            gtk_text_buffer_delete(text(), &start, &end);
            gtk_text_buffer_place_cursor(text(), &start);
            select(5, 9);
        }
        g_signal_emit_by_name(view_, "move-cursor", GTK_MOVEMENT_VISUAL_POSITIONS, 1, FALSE);
        for (int turn = 0; turn < 12; ++turn) {
            g_main_context_iteration(nullptr, FALSE);
        }
        EXPECT_FALSE(gtk_text_buffer_get_has_selection(text())) << i;
    }
}

} // namespace
