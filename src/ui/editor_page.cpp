// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds a document's editor, loads its file, and reports its edits and cursor (the saves:
// flow/document_file.h).

#include "ui/editor_page.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "core/diff_source.h"
#include "core/line_weight.h"
#include "core/text_codec.h"
#include "gtkx/string.h"
#include "ui/code_view.h"
#include "ui/editor_text_view.h"
#include "ui/languages.h"
#include "ui/reader_name.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

// The keys that run Undo or Redo in the text view: Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z.
bool is_undo_or_redo_key(guint keyval, GdkModifierType state) {
    if ((state & GDK_CONTROL_MASK) == 0 || (state & GDK_ALT_MASK) != 0) {
        return false;
    }
    return keyval == GDK_KEY_z || keyval == GDK_KEY_Z || keyval == GDK_KEY_y || keyval == GDK_KEY_Y;
}

} // namespace

// The scrolled window is floating from _new; adopt_floating sinks it into scrolled_, and it sinks
// the (floating) view. The buffer's full reference from _new drops at the end of the constructor,
// after the view has taken its own. The box is floating from _new too, and adopt_floating sinks it
// into root_; gtk_box_append below makes the box take its own reference to scrolled_ and to the
// banner.
EditorPage::EditorPage(Callbacks callbacks)
    : callbacks_(std::move(callbacks)),
      root_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0))),
      scrolled_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_scrolled_window_new())) {
    auto buffer = gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    GtkWidget* view = editor_text_view_new(buffer.get()); // underlines misspelt words (LB-34)
    CodeView::of(view).set_line_numbers(true);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
    gtk_widget_add_css_class(scrolled_.get(), "vm-editor-well");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_.get()), view);
    view_ = GTK_TEXT_VIEW(view);
    typewriter_ = std::make_unique<TypewriterScroll>(GTK_TEXT_VIEW(view));
    view_place_ =
        std::make_unique<ViewPlace>(GTK_TEXT_VIEW(view), GTK_SCROLLED_WINDOW(scrolled_.get()));
    auto run_primary = [this] {
        std::function<void()> run = banner_primary_;
        if (run) {
            run();
        }
    };
    auto run_secondary = [this] {
        std::function<void()> run = banner_secondary_;
        if (run) {
            run();
        }
    };
    auto run_third = [this] {
        std::function<void()> run = banner_third_;
        if (run) {
            run();
        }
    };
    auto run_merge = [this] {
        std::function<void()> run = banner_merge_;
        if (run) {
            run();
        }
    };
    banner_ = std::make_unique<ChangeBanner>(
        ChangeBanner::Callbacks{run_primary, run_secondary, run_third, run_merge});
    gtk_widget_set_vexpand(scrolled_.get(), TRUE);
    gtk_box_append(GTK_BOX(root_.get()), banner_->widget());
    gtk_box_append(GTK_BOX(root_.get()), scrolled_.get());
    buffer_ = buffer.get();
    edited_ = std::make_unique<TextOfBuffer>(buffer_);
    brackets_ = std::make_unique<BracketShade>(buffer_);
    places_ = std::make_unique<MergePlaces>(*edited_);
    file_ = std::make_unique<DocumentFile>(
        buffer_text_,
        DocumentFile::Callbacks{callbacks_.save_begun, callbacks_.saved, callbacks_.modified,
                                callbacks_.edited, callbacks_.read_back_late,
                                callbacks_.undone_after_merge, callbacks_.at_risk});
    label_ = std::make_unique<TabLabel>(TabLabel::Callbacks{
        [this] { callbacks_.close(); }, [this](int step) { callbacks_.scroll_tabs(step); }});
    modified_changed_ = gtkx::connect<void(GtkTextBuffer*)>(
        buffer_, "modified-changed", [this](GtkTextBuffer* text) {
            if (in_history_.holding()) {
                return; // end_history() settles the flag and tells of it
            }
            const bool modified = gtk_text_buffer_get_modified(text) != FALSE;
            if (file_->typed_while_saving(modified)) {
                callbacks_.modified(true); // the tab and a quit know at once
                return;
            }
            if (loading() || saving()) {
                return; // end_save() passes the flag on
            }
            callbacks_.modified(modified);
        });
    text_changed_ = gtkx::connect<void(GtkTextBuffer*)>(buffer_, "changed", [this](GtkTextBuffer*) {
        file_->text_changed();
        ++edits_;
        if (!loading() && !clearing_) {
            view_place_->let_go();
        }
        if (!loading() && !clearing_ && !held_.hold_edited() && !in_history_.hold_edited()) {
            callbacks_.edited();
        }
    });
    // The text has LF alone (core/text_codec.h), so what is pasted or dropped from another program
    // gets it too. The insert goes on with the same place, which GTK moves behind the text.
    inserting_ = gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, const char*, int)>(
        buffer_, "insert-text",
        [](GtkTextBuffer* buffer, GtkTextIter* place, const char* text, int length) {
            const std::string_view given(text, length < 0 ? std::strlen(text)
                                                          : static_cast<std::size_t>(length));
            if (given.find('\r') == std::string_view::npos) {
                return;
            }
            const std::string clean = lf_endings(given);
            g_signal_stop_emission_by_name(buffer, "insert-text");
            gtk_text_buffer_insert(buffer, place, clean.data(), static_cast<int>(clean.size()));
        });
    cursor_moved_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        buffer_, "notify::cursor-position", [this](GObject*, GParamSpec*) {
            if (!loading() && !view_place_->moving() && !clearing_) {
                view_place_->let_go();
            }
            if (!loading() && !held_.hold_cursor() && !in_history_.hold_cursor()) {
                callbacks_.cursor();
            }
        });
    overwrite_toggled_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        view_, "notify::overwrite", [this](GObject*, GParamSpec*) {
            if (!loading() && !held_.hold_cursor()) {
                callbacks_.cursor();
            }
        });
    undoing_ = gtkx::connect<void(GtkTextBuffer*)>(buffer_, "undo",
                                                   [this](GtkTextBuffer*) { begin_history(); });
    undone_ = gtkx::connect_after<void(GtkTextBuffer*)>(buffer_, "undo", [this](GtkTextBuffer*) {
        file_->undone();
        end_history();
    });
    redoing_ = gtkx::connect<void(GtkTextBuffer*)>(buffer_, "redo",
                                                   [this](GtkTextBuffer*) { begin_history(); });
    redone_ = gtkx::connect_after<void(GtkTextBuffer*)>(buffer_, "redo",
                                                        [this](GtkTextBuffer*) { end_history(); });
    // While a Replace All job runs (the page is locked), the view's own Ctrl+Z, Ctrl+Y and
    // Ctrl+Shift+Z must do nothing: the window's Undo and Redo are greyed out then, so the keys
    // reach the view's bindings, which undid the job's edits (Adam's hands-on test, 2026-11-17).
    // During a save they work, as an edit after it.
    GtkEventController* lock_keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(lock_keys, GTK_PHASE_CAPTURE);
    lock_keys_ = gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        lock_keys, "key-pressed",
        [this](GtkEventControllerKey*, guint keyval, guint, GdkModifierType state) -> gboolean {
            return (held_.holding() && is_undo_or_redo_key(keyval, state)) ? TRUE : FALSE;
        });
    gtk_widget_add_controller(view, lock_keys);
    // The default look (editor_page_look.cpp), until the tabs give this page the wanted one.
    apply_look(EditorLook{});
}

// A button of the banner that was pressed has the keyboard, which would go to the tab with it.
void EditorPage::leave_banner() {
    GtkRoot* root = gtk_widget_get_root(banner_->widget());                  // borrowed
    GtkWidget* focus = root != nullptr ? gtk_root_get_focus(root) : nullptr; // borrowed
    if (focus != nullptr && gtk_widget_is_ancestor(focus, banner_->widget()) != FALSE) {
        gtk_widget_grab_focus(GTK_WIDGET(view_));
    }
}

void EditorPage::show_banner(BannerOffer offer) {
    if (offer.text != banner_->text()) {
        leave_banner(); // another banner in its place, with other buttons
    }
    banner_primary_ = std::move(offer.on_primary);
    banner_secondary_ = std::move(offer.on_secondary);
    banner_third_ = std::move(offer.on_third);
    banner_merge_ = std::move(offer.on_merge);
    banner_->show(offer.text, offer.primary, offer.secondary, offer.third, offer.merge);
}

void EditorPage::drop_banner_answers() {
    banner_primary_ = nullptr;
    banner_secondary_ = nullptr;
    banner_third_ = nullptr;
    banner_merge_ = nullptr;
}

void EditorPage::hide_banner() {
    leave_banner();
    if (!loading() && !banner_->leaving()) { // or else on_loaded() hides it
        banner_->hide();
    }
    drop_banner_answers();
}

bool EditorPage::banner_visible() const {
    return banner_->visible();
}

const std::string& EditorPage::banner_text() const {
    return banner_->text();
}

void EditorPage::set_label(const std::string& title, const std::string& tooltip, bool modified) {
    label_->set(title, tooltip, modified);
    set_reader_name(GTK_WIDGET(view_), title);
}

bool EditorPage::contains_close_button(GtkWidget* widget) const {
    return label_->contains_close_button(widget);
}

// The language from the file's name, as the diff panes guess it (amendment A16); null (no match)
// means plain text.
void EditorPage::guess_language(const std::string& path) {
    TextColours::of(buffer_).set_language(language_of_file(path));
    look_at_indent();
}

void EditorPage::mark_modified() {
    file_->format_changed();
    if (!loading()) {
        callbacks_.edited();
    }
}

// One insert: the undo history stays empty, so Undo cannot take the text away. The
// insert is not an edit (clearing_), but the buffer's modified flag is set whatever the text.
void EditorPage::restore_text(const std::string& copied) {
    GtkTextBuffer* buffer = buffer_;
    const std::string text = lf_endings(copied);
    CodeView::of(GTK_WIDGET(view_)).arrival().forget();
    clearing_ = true;
    gtk_text_buffer_begin_irreversible_action(buffer);
    gtk_text_buffer_set_text(buffer, text.c_str(), static_cast<int>(text.size()));
    gtk_text_buffer_end_irreversible_action(buffer);
    clearing_ = false;
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_buffer_place_cursor(buffer, &start);
    file_->restored();
}

void EditorPage::save(const std::string& path, const TextFormat& format, bool overwrite_changes,
                      bool anywhere) {
    file_->save(path, format, overwrite_changes, anywhere);
}

void EditorPage::note_file_mode(unsigned mode) {
    file_->note_mode(mode);
}

void EditorPage::expect_file_version(const std::string& path, const FileVersion& version) {
    file_->expect_version(path, version);
}

void EditorPage::set_baseline_stamp(const FileStamp& stamp) {
    file_->set_baseline_stamp(stamp);
}

int EditorPage::BufferText::characters() const {
    return gtk_text_buffer_get_char_count(page_.buffer_);
}

bool EditorPage::BufferText::modified() const {
    return gtk_text_buffer_get_modified(page_.buffer_) != FALSE;
}

void EditorPage::BufferText::set_modified(bool modified) {
    gtk_text_buffer_set_modified(page_.buffer_, modified ? TRUE : FALSE);
}

// The lock reuses the view's own editable flag, as save() does. The job edits the buffer through
// the API, which the flag does not stop, so the flag only stops what the user does in the view:
// typing, Cut, Paste and drag and drop. The Undo and Redo keys are stopped by `lock_keys_`.
void EditorPage::set_locked(bool locked) {
    if (locked == held_.holding()) {
        return;
    }
    GtkTextView* text_view = view_;
    if (locked) {
        if (busy()) {
            return;
        }
        editable_before_lock_ = gtk_text_view_get_editable(text_view) != FALSE;
        gtk_text_view_set_editable(text_view, FALSE);
        held_.hold();
        return;
    }
    const HeldEvents::Pending pending = held_.release();
    gtk_text_view_set_editable(text_view, editable_before_lock_ ? TRUE : FALSE);
    allow_history();
    if (pending.edited && !loading()) {
        callbacks_.edited();
    }
    if (pending.cursor && !loading()) {
        callbacks_.cursor();
    }
}

ViewPosition EditorPage::view_position() const {
    ViewPosition position = view_place_->position();
    position.centred = typewriter_->holds();
    return position;
}

void EditorPage::restore_view_position(const ViewPosition& position) {
    if (loading()) {
        return;
    }
    // Centred, the line stands in the middle again, even when the lines above have changed.
    const bool centred = position.centred && typewriter_->holds();
    view_place_->put_back(position, !centred);
    if (!centred) {
        typewriter_->let_go(); // the person had scrolled away from the cursor
    }
}

void EditorPage::set_wrap(bool wrap) {
    gtk_text_view_set_wrap_mode(view_, wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
}

LineWeight EditorPage::line_weight() const {
    LineWeight heaviest;
    GtkTextIter line;
    gtk_text_buffer_get_start_iter(buffer_, &line);
    do {
        if (static_cast<std::uint64_t>(gtk_text_iter_get_chars_in_line(&line)) < kLightLine) {
            continue;
        }
        GtkTextIter end = line;
        gtk_text_iter_forward_to_line_end(&end);
        const LineWeight weight =
            heaviest_line(gtkx::take_string(gtk_text_buffer_get_text(buffer_, &line, &end, TRUE)));
        heaviest.shown = std::max(heaviest.shown, weight.shown);
        heaviest.wrapped = std::max(heaviest.wrapped, weight.wrapped);
    } while (gtk_text_iter_forward_line(&line) != FALSE);
    return heaviest;
}

bool EditorPage::wraps() const {
    return gtk_text_view_get_wrap_mode(view_) != GTK_WRAP_NONE;
}

CursorStatus EditorPage::status() const {
    GtkTextBuffer* text = buffer_;
    GtkTextIter iter;
    gtk_text_buffer_get_iter_at_mark(text, &iter, gtk_text_buffer_get_insert(text));
    CursorStatus status;
    status.line = gtk_text_iter_get_line(&iter) + 1;
    const CodeView& code = CodeView::of(GTK_WIDGET(view_));
    status.column = code.column_of(iter) + 1;
    status.overwrite = gtk_text_view_get_overwrite(view_) != FALSE;
    status.tab_width = static_cast<unsigned>(code.tab_width());
    status.tabs = !code.types_spaces();
    const LanguageInfo* language = TextColours::of(buffer_).language();
    if (language != nullptr) {
        status.language = language->name;
    }
    return status;
}

std::string EditorPage::text() const {
    GtkTextBuffer* buffer = buffer_;
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    return gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE));
}

// GtkTextBuffer counts characters in an int, so the count is never negative.
std::uint64_t EditorPage::char_count() const {
    int count = gtk_text_buffer_get_char_count(buffer_);
    return count > 0 ? static_cast<std::uint64_t>(count) : 0;
}

} // namespace vermilion::ui
