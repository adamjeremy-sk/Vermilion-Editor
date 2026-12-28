// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// MainWindow's quick compares (LB-41): Rearview Diff with the marked last tab, and Compare with
// Clipboard.

#include <gdk/gdk.h>
#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/diff_disk.h"
#include "core/quick_compare.h"
#include "core/translate.h"
#include "gtkx/signal.h"
#include "gtkx/string.h"
#include "ui/clipboard_reader.h"
#include "ui/compare_target.h"
#include "ui/editor_page.h"
#include "ui/main_window.h"

namespace vermilion::ui {

namespace {

constexpr const char* kSilentClipboard =
    tr_later("The program that holds the clipboard does not answer.");

} // namespace

void MainWindow::start_quick_compare() {
    clipboard_ = gtk_widget_get_clipboard(GTK_WIDGET(window_)); // borrowed; the display owns it
    clipboard_changed_ = gtkx::connect<void(GdkClipboard*)>(
        clipboard_, "changed", [this](GdkClipboard*) { update_quick_compare(); });
    listen_for_missed_pastes([this](ClipboardMiss why) {
        status_.show_message(
            why == ClipboardMiss::Silent ? tr(kSilentClipboard)
            : why == ClipboardMiss::Locked
                ? tr("Nothing was pasted: the document could not be edited when the text came.")
            : why == ClipboardMiss::Changed
                ? tr("Nothing was pasted: the clipboard changed before its text came.")
                : tr("Nothing was pasted: the text on the clipboard did not come "
                     "whole."));
    });
}

// The active document goes to the front of the order; the one behind it carries the mark. A
// comparison needs both texts whole, so a document that loads waits.
void MainWindow::update_quick_compare() {
    tab_history_.follow(list_);
    const std::optional<DocumentId> last = tab_history_.last();
    tabs_.set_last_tab(last);
    const EditorPage* page = tabs_.active_editor(); // borrowed
    const EditorPage* other = last ? tabs_.editor(*last) : nullptr;
    const bool ready = page != nullptr && !page->busy();
    set_enabled("rearview-diff", ready && other != nullptr && !other->busy());
    set_enabled("compare-with-clipboard",
                ready && clipboard_ != nullptr && clipboard_has_text(clipboard_));
}

// The request keeps both documents' ids: Refresh compares the same two again, whichever tab is in
// front by then, or says that one was closed.
void MainWindow::rearview_diff() {
    const std::optional<DocumentId> active = list_.active();
    const std::optional<DocumentId> last = tab_history_.last();
    if (!active || !last || tabs_.editor(*active) == nullptr || tabs_.editor(*last) == nullptr) {
        return;
    }
    DiffLauncher::Request request;
    request.parent = window_;
    request.left_label = last_tab_label(list_.find(*last)->title);
    request.right_label = editor_label(list_.find(*active)->title);
    request.left_label_now = [this, id = *last] { return last_tab_label(title_of(id)); };
    request.right_label_now = [this, id = *active] { return editor_label(title_of(id)); };
    auto target = std::make_shared<CompareTarget>(tabs_, *active, nullptr,
                                                  [this](DocumentId at) { places_changed(at); });
    target->join(request, std::string(), *last);
    request.take = [this, id = *active, other = *last, target]() -> std::optional<DiffRequest> {
        const DocumentRecord* right = list_.find(id);
        const DocumentRecord* left = list_.find(other);
        EditorPage* page = tabs_.editor(id);
        EditorPage* last_page = tabs_.editor(other);
        if (left == nullptr || right == nullptr || page == nullptr || last_page == nullptr) {
            return std::nullopt;
        }
        DiffRequest sides =
            last_tab_request(*left, last_page->text(), *right, page->text(), long_line_limit_);
        target->taken(sides, false);
        return sides;
    };
    diff_.compare(std::move(request));
}

// The clipboard is read before every comparison of the request, off the main loop's back: the
// program that owns it may answer late or never, which is said after a while. The passage follows
// the edits made in it, so Refresh compares the same lines although the selection has gone.
void MainWindow::compare_with_clipboard() {
    const std::optional<DocumentId> active = list_.active();
    EditorPage* editor = tabs_.active_editor(); // borrowed
    if (!active || editor == nullptr || clipboard_ == nullptr) {
        return;
    }
    auto passage = std::make_shared<TextPassage>(editor->document());
    auto held = std::make_shared<ClipboardText>();
    const std::string& title = list_.find(*active)->title;
    DiffLauncher::Request request;
    request.parent = window_;
    request.left_label = std::string(tr(kClipboardLabel));
    request.right_label = passage->selection() ? selection_label(title) : editor_label(title);
    request.right_label_now = [this, id = *active, passage] {
        return passage->selection() ? selection_label(title_of(id)) : editor_label(title_of(id));
    };
    request.prepare = [clipboard = clipboard_, held](std::function<void()> ready) {
        read_clipboard(clipboard, [held, ready = std::move(ready)](const ClipboardText& got) {
            *held = got;
            ready();
        });
    };
    auto target = std::make_shared<CompareTarget>(tabs_, *active, passage,
                                                  [this](DocumentId at) { places_changed(at); });
    target->join(request, std::string(), std::nullopt);
    // A load puts a new text in the place of the old one, and so does an Undo behind it: the marks
    // of the passage lose what was between them.
    const auto lost = std::make_shared<bool>(false);
    request.take = [this, id = *active, passage, held, target, lost,
                    exchanged = editor->document()->exchanged()]() -> std::optional<DiffRequest> {
        const DocumentRecord* record = list_.find(id);
        const EditorPage* page = tabs_.editor(id);
        *lost =
            page != nullptr && passage->selection() && page->document()->exchanged() != exchanged;
        if (record == nullptr || !held->text || *lost) {
            return std::nullopt;
        }
        DiffRequest sides = clipboard_request(*held->text, *record, passage->text(),
                                              passage->part(), long_line_limit_);
        target->taken(sides, false);
        return sides;
    };
    request.gone = [held, lost] {
        if (*lost) {
            return std::string(tr(kSelectionGoneMessage));
        }
        return std::string(tr(held->miss == ClipboardMiss::Silent ? kSilentClipboard
                              : held->text                        ? kDiffGoneMessage
                                                                  : kNoClipboardTextMessage));
    };
    diff_.compare(std::move(request));
}

} // namespace vermilion::ui
