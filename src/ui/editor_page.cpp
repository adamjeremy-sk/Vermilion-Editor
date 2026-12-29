// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds a document's editor, loads its file, and reports its edits and cursor (the saves:
// flow/document_file.h).

#include "ui/editor_page.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "core/line_weight.h"
#include "core/text_codec.h"
#include "flow/code_edit.h"
#include "flow/spare_memory.h"
#include "ui/languages.h"
#include "ui/own_view.h"
#include "ui/reader_name.h"
#include "ui/text_gutter.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

namespace {

// The matches in a page, which may close while the search still goes on.
class MatchesOfPage : public SearchView {
public:
    explicit MatchesOfPage(std::weak_ptr<PageLooks> looks) : looks_(std::move(looks)) {}
    void show_matches(const std::vector<TextMatch>* matches) override {
        if (const auto looks = looks_.lock()) {
            looks->show_matches(matches);
        }
    }
    std::vector<TextMatch> hidden() const override { return {}; }

private:
    std::weak_ptr<PageLooks> looks_;
};

} // namespace

// The scrolled window is floating from _new; adopt_floating sinks it into scrolled_, and view_ in
// the same way. The box is floating from _new too, and adopt_floating sinks it into root_;
// gtk_box_append below makes the box take its own reference to scrolled_ and to the banner.
EditorPage::EditorPage(Callbacks callbacks)
    : callbacks_(std::move(callbacks)),
      root_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0))),
      scrolled_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_scrolled_window_new())),
      text_(std::make_shared<OwnText>()),
      view_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(own_view_new(text_))) {
    GtkWidget* view = view_.get();
    gtk_widget_add_css_class(view, "monospace");
    gtk_widget_add_css_class(scrolled_.get(), "vm-editor-well");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_.get()), view);
    own_view_cursor(view).set_on(true);
    own_view_set_editable(view, true);
    looks_ = std::make_shared<PageLooks>(view, *text_);
    numbers_ = std::make_unique<LineNumbers>(view, [this] { return text_->state().lines(); });
    own_view_set_columns(view, {numbers_.get()}, [this] { return looks_->number_band(); });
    own_view_set_told(view, [this] { measure_numbers(); });
    measure_numbers();
    typewriter_ = std::make_unique<TypewriterScroll>(view, *text_);
    view_place_ = std::make_unique<ViewPlace>(view, *text_);
    own_view_typing(view).set_other_bracket([this](int cursor) {
        const auto pair = looks_->pair_at(cursor);
        return pair ? pair->other : -1;
    });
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
    places_ = std::make_unique<MergePlaces>(*text_);
    places_epoch_ = text_->epoch();
    file_ = std::make_unique<DocumentFile>(
        for_file_, DocumentFile::Callbacks{
                       callbacks_.save_begun, callbacks_.saved, callbacks_.modified,
                       callbacks_.edited, callbacks_.read_back_late, callbacks_.undone_after_merge,
                       callbacks_.at_risk, callbacks_.format, callbacks_.format_back});
    label_ = std::make_unique<TabLabel>(TabLabel::Callbacks{
        [this] { callbacks_.close(); }, [this](int step) { callbacks_.scroll_tabs(step); }});
    changed_ = text_->listen_after([this] { on_text_changed(); });
    moved_ = text_->listen_selection([this] { on_cursor_moved(); });
    own_view_typing(view).set_overwrite_told([this] {
        if (!loading() && !held_.hold_cursor()) {
            callbacks_.cursor();
        }
    });
    own_view_typing(view).set_finished_told([this] {
        if (callbacks_.finished) {
            callbacks_.finished();
        }
    });
    // The default look (editor_page_look.cpp), until the tabs give this page the wanted one.
    apply_look(EditorLook{});
}

// The view can live on in the notebook for a moment: it keeps the text, and nothing of this object.
EditorPage::~EditorPage() {
    // Every step of the history holds a piece of the text, of about a thousand letters.
    text_goes(static_cast<std::uint64_t>(text_->characters()) + text_->history().states() * 1000);
    GtkWidget* view = view_.get();
    own_view_set_told(view, nullptr);
    own_view_set_columns(view, {}, nullptr);
    own_view_typing(view).set_other_bracket(nullptr);
    own_view_typing(view).set_overwrite_told(nullptr);
    own_view_typing(view).set_finished_told(nullptr);
}

bool EditorPage::has_unfinished() const {
    return own_view_typing(view_.get()).has_unfinished();
}

void EditorPage::settle_typing() {
    own_view_typing(view_.get()).settle();
}

void EditorPage::measure_numbers() {
    if (numbers_->measure()) {
        text_gutter_measure(own_view_gutter(view_.get()));
    }
}

// An edit, a step of many, an Undo or a Redo, each told once; or a load.
void EditorPage::on_text_changed() {
    file_->text_changed();
    ++edits_;
    if (numbers_->outgrown()) {
        measure_numbers();
    }
    if (loading() || clearing_) {
        return;
    }
    view_place_->let_go();
    if (text_->epoch() != places_epoch_) {
        change_epoch();
    } else {
        note_places();
    }
    const OwnText::Cause cause = text_->cause();
    if (cause == OwnText::Cause::Edit) {
        if (!held_.hold_edited()) {
            callbacks_.edited();
        }
        set_modified(true);
        return;
    }
    const bool before = modified_;
    in_history_ = true; // the flag is told below, once it is settled
    const bool modified = file_->settle_after_history();
    in_history_ = false;
    // Settled first: both may ask for a look at the file, and that goes by the flag.
    if (cause == OwnText::Cause::Undo) {
        file_->undone();
    }
    file_->moved_in_history();
    if (!held_.hold_edited()) {
        callbacks_.edited();
    }
    if (modified != before) {
        callbacks_.modified(modified);
    }
}

void EditorPage::on_cursor_moved() {
    if (loading() || clearing_) {
        return;
    }
    if (!view_place_->moving()) {
        view_place_->let_go();
    }
    if (!held_.hold_cursor()) {
        callbacks_.cursor();
    }
}

void EditorPage::set_modified(bool modified) {
    if (modified == modified_) {
        return;
    }
    modified_ = modified;
    if (in_history_) {
        return; // on_text_changed() tells of it
    }
    if (file_->typed_while_saving(modified)) {
        callbacks_.modified(true); // the tab and a quit know at once
        return;
    }
    if (!loading() && !saving()) { // or else the end of the save passes it on
        callbacks_.modified(modified);
    }
}

// A button of the banner that was pressed has the keyboard, which would go to the tab with it.
void EditorPage::leave_banner() {
    GtkRoot* root = gtk_widget_get_root(banner_->widget());                  // borrowed
    GtkWidget* focus = root != nullptr ? gtk_root_get_focus(root) : nullptr; // borrowed
    if (focus != nullptr && gtk_widget_is_ancestor(focus, banner_->widget()) != FALSE) {
        gtk_widget_grab_focus(view_.get());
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
    set_reader_name(view_.get(), title);
}

bool EditorPage::contains_close_button(GtkWidget* widget) const {
    return label_->contains_close_button(widget);
}

// The language from the file's name, as the diff panes guess it (amendment A16); null (no match)
// means plain text.
void EditorPage::guess_language(const std::string& path) {
    looks_->colours().set_language(language_of_file(path));
    look_at_indent();
}

void EditorPage::mark_modified() {
    file_->format_changed();
    if (!loading()) {
        callbacks_.edited();
    }
}

// The undo history stays empty, so Undo cannot take the text away. It is not an edit (clearing_),
// but the text is modified whatever it is.
void EditorPage::restore_text(const std::string& copied) {
    clearing_ = true;
    text_->load(lf_endings(copied));
    clearing_ = false;
    places_then_.clear();
    change_epoch();
    file_->restored();
}

void EditorPage::save(const std::string& path, const TextFormat& format, bool overwrite_changes,
                      bool anywhere) {
    ++saves_;
    file_->save(path, format, overwrite_changes, anywhere);
}

void EditorPage::note_file_mode(unsigned mode) {
    file_->note_mode(mode);
}

void EditorPage::expect_file_version(const std::string& path, const CopyVersion& version) {
    file_->expect_version(path, version);
}

void EditorPage::set_baseline_stamp(const FileStamp& stamp) {
    file_->set_baseline_stamp(stamp);
}

// The lock reuses the view's own editable flag, which stops what the person does in the view:
// typing, Undo, Cut, Paste and drag and drop. The job edits the text itself.
void EditorPage::set_locked(bool locked) {
    if (locked == held_.holding()) {
        return;
    }
    GtkWidget* view = view_.get();
    if (locked) {
        if (busy()) {
            return;
        }
        editable_before_lock_ = own_view_typing(view).editable();
        own_view_set_editable(view, false);
        held_.hold();
        return;
    }
    const HeldEvents::Pending pending = held_.release();
    own_view_set_editable(view, editable_before_lock_);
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
    own_view_set_wrap(view_.get(), wrap);
}

LineWeight EditorPage::line_weight() const {
    return heaviest_line(text_->all());
}

bool EditorPage::wraps() const {
    return own_view_layout(view_.get()).room().wrap;
}

CursorStatus EditorPage::status() const {
    const int cursor = text_->selection().cursor;
    const int tab_width = own_view_tab_width(view_.get());
    CursorStatus status;
    status.line = text_->line_of(cursor) + 1;
    status.column = visual_column(*text_, cursor, tab_width) + 1;
    status.overwrite = own_view_typing(view_.get()).overwrite();
    status.tab_width = static_cast<unsigned>(tab_width);
    status.tabs = !own_view_typing(view_.get()).types_spaces();
    if (const LanguageInfo* language = looks_->colours().language()) {
        status.language = language->name;
    }
    return status;
}

SearchedText EditorPage::searched() const {
    return {text_, std::make_shared<MatchesOfPage>(looks_)};
}

std::string EditorPage::text() const {
    return text_->all();
}

std::uint64_t EditorPage::char_count() const {
    return static_cast<std::uint64_t>(text_->characters());
}

} // namespace vermilion::ui
