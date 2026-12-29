// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Document tabs: a notebook with one editor page per DocumentList record, kept in the same order.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/document_list.h"
#include "core/editor_look.h"
#include "core/file_place.h"
#include "core/text_scan.h"
#include "flow/document_events.h"
#include "flow/document_observer.h"
#include "flow/spell_adapter.h"
#include "flow/spell_checker.h"
#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"
#include "ui/editor_page.h"
#include "ui/status_bar.h"

namespace vermilion::ui {

class DocumentTabs {
public:
    struct Callbacks {
        // The documents, the active tab, a modified flag or the active cursor changed.
        std::function<void()> changed;
        // The user asked to close a tab (close button or middle click); runs from an idle
        // callback, never inside the click itself.
        std::function<void(DocumentId)> close_requested;
        // A line for the status bar's message panel (load progress and results).
        std::function<void(const std::string&)> message;
        // A file could not be loaded; its tab is already closed. Message and detail for a dialog.
        std::function<void(const std::string&, const std::string&)> load_failed;
        // A save of document id ended (the error text when Failed). Runs inside the save's own
        // callback: the receiver must not close the tab from there.
        std::function<void(DocumentId, DocumentSaver::Outcome, const std::string&)> saved;
        // A load or a save has ended, or the file of a save was read back late: the page may be
        // quiet now, and a look at its file may have been waiting for that. Runs from the main
        // loop.
        std::function<void(DocumentId)> settled;
        // The first load of a file that add_file() opened has ended well (after its "Opened" line
        // on the status bar), also read-only: not after a failed load, Reopen as or a reload from
        // disk. May be empty. Runs from the main loop.
        std::function<void(DocumentId)> opened;
        // The file of a save that had ended without an answer has been read back
        // (EditorPage::read_back()). May be empty. Runs from the main loop.
        std::function<void(DocumentId)> read_back_late = {};
        // An Undo came after a merge (EditorPage::end_merge): the document's file is to be looked
        // at. May be empty.
        std::function<void(DocumentId)> undone_after_merge = {};
        // As DocumentEvents::Callbacks::may_reopen. May be empty.
        std::function<void(DocumentId, const ScanResult&, std::function<void(bool)>)> may_reopen =
            {};
        // A text changes, by whomever. May be empty.
        std::function<void()> edited = {};
    };

    // list must outlive this object.
    DocumentTabs(DocumentList& list, Callbacks callbacks);
    ~DocumentTabs();

    DocumentTabs(const DocumentTabs&) = delete;
    DocumentTabs& operator=(const DocumentTabs&) = delete;

    GtkWidget* widget() const { return box_.get(); }

    // Sets the listener for the events of document_observer.h, or none (nullptr). Borrowed: it
    // must outlive this object, or be removed first.
    void set_observer(DocumentObserver* observer) { events_.set_observer(observer); }

    // Adds an untitled document in a new tab and makes it active.
    void add_untitled();

    // Opens the file at path (absolute) in a new tab, titled title, and loads the bytes that scan
    // read from it (a scan by FileProbe, with ScanResult::bytes) with the scanned format, without
    // opening the file again; their stamp is the document's baseline once the load ends (F1). The
    // tab cannot be edited until the load ends. A binary file opens read-only. Returns the new
    // document's id. If the path is already open, its tab is selected instead and nothing is
    // returned. With `behind`, the tab goes to that place among the tabs (past the end means last)
    // and the active tab and the keyboard stay where they are, unless no document is open. With
    // `quiet`, the load says nothing on the status bar.
    std::optional<DocumentId> add_file(const std::string& path, const std::string& title,
                                       const ScanResult& scan,
                                       std::optional<std::size_t> behind = std::nullopt,
                                       bool quiet = false);

    // A document rebuilt from a recovery copy (M2.2c STEP 5).
    struct Recovered {
        // The local path of the file the copy belongs to; nothing for an untitled copy.
        std::optional<std::string> path;
        TextFormat format;
        bool mixed_line_endings = false;
        // The file's time the copy's text was based on (the header's file-mtime), when recorded.
        std::optional<CopyVersion> file_version;
        // Where that file was and its mode, when recorded (the header's leads-to and mode).
        FilePlace place;
        // Another tab has the file, maybe under another name.
        bool open_already = false;
        // UTF-8 without NUL, at most kRecoveryMaxFileBytes; the caller has checked it.
        std::string text;
    };

    // Adds the document in a new tab, makes it active and returns its id. It is modified, has no
    // undo history and no recovery copy of its own yet (the controller adopts the old one); the
    // observer is told nothing. With a path that is not open it is that file's document, with the
    // copy's format; its first save to that file checks the file's time against file_version.
    // With no path, or a file that another tab has open, it is an untitled document (the next
    // free "Untitled N"). The insert of the text is timed in the log.
    DocumentId add_recovered(Recovered recovered);

    // Encoding > Reopen as, File > Reload from Disk and what a look at a file found: the rules are
    // those of flow/document_events.h.
    void reopen(DocumentId id, TextEncoding encoding) { events_.reopen(id, encoding); }

    bool reload(DocumentId id, const ScanResult& scan, const std::string& message) {
        return events_.reload(id, scan, message);
    }

    void mark_modified(DocumentId id) { events_.mark_modified(id); }

    void note_deleted_on_disk(DocumentId id) { events_.note_deleted_on_disk(id); }

    void note_lock() { events_.note_lock(); }

    // DocumentList::held(), and what waited for the end of it here.
    bool held(DocumentId id) const { return list_.held(id); }
    void released(DocumentId id) { events_.released(id); }
    void give_up_reopen(DocumentId id) { events_.give_up_reopen(id); }

    void note_back_on_disk(DocumentId id) { events_.note_back_on_disk(id); }

    void note_file_mode(DocumentId id, unsigned mode) { events_.note_file_mode(id, mode); }
    // The page has another baseline than its load or its save gave it (set_baseline_stamp()).
    void baseline_moved(DocumentId id) { events_.baseline_moved(id); }

    // Closes the tab without asking; an unknown id is ignored.
    void close(DocumentId id);

    // Shows the record's current title, path and modified flag on its tab (after Save As).
    void refresh_tab(DocumentId id);

    // Keyboard order: wraps around at either end.
    void select_next();
    void select_previous();

    // Selects the tab of id, if it exists.
    void select(DocumentId id);

    // Marks the tab of `id` as the last one the person was in, the one that Rearview Diff compares
    // with (LB-41): a small corner at its top left and a line in its tooltip. The tab that had the
    // mark loses it; nothing, or an unknown id, marks none.
    void set_last_tab(std::optional<DocumentId> id);

    std::optional<CursorStatus> active_status() const;

    // The active document's editor page, or nullptr in the blank window (borrowed).
    EditorPage* active_editor() const;

    // The editor page of id, or nullptr (borrowed).
    EditorPage* editor(DocumentId id) const;

    // The look of the editor pages (core/editor_look.h): kept, given to every page that is open
    // now and to every page made later, and the window is told (the status bar shows the tab
    // width). Until the first call the pages have the default look. The code is in
    // document_tabs_look.cpp.
    void set_look(const EditorLook& look);
    const EditorLook& look() const { return look_; }

    // Spell checking (LB-34): every page, open now or made later, gets an adapter and the spelling
    // entries of its right-click menu on `checker` (borrowed: it must outlive this object), or
    // none with nullptr. The code is in document_tabs_spelling.cpp.
    void set_spell_checker(SpellChecker* checker);

    // The spelling adapter of id, or of the active document; nullptr without one (borrowed).
    SpellAdapter* spelling(DocumentId id) const;
    SpellAdapter* active_spelling() const;

private:
    struct Page;

    // A press on a background tab's close button: the notebook selects that tab on the press,
    // before the button sees the click, so the document active before the press is kept here.
    struct ClosePress {
        DocumentId closing = 0;
        DocumentId active_before = 0;
    };

    GtkNotebook* notebook() const;
    Page* find_page(DocumentId id) const;
    Page* find_page_by_widget(GtkWidget* widget) const;
    // Makes the page of a document that the list holds; its tab goes to `behind` and is not
    // selected, or goes last and is.
    Page& create_page(DocumentId id, std::optional<std::size_t> behind = std::nullopt);
    void on_press(double x, double y);
    void refresh_label(Page& page);
    void attach_spelling(Page& page);
    void notify_if_active(DocumentId id);
    void on_page_changed();
    void select_active();
    void select_relative(int step, bool wrap);
    void request_close(DocumentId id);
    static void run_pending_closes(gpointer data);

    DocumentList& list_;
    Callbacks callbacks_;
    // The pages as DocumentEvents reaches them (document_tabs_pages.cpp).
    class Pages : public DocumentPages {
    public:
        explicit Pages(DocumentTabs& tabs) : tabs_(tabs) {}
        std::optional<DocumentPages::Page> page(DocumentId id) const override;
        std::optional<Baseline> baseline(DocumentId id) const override;
        FilePlace place(DocumentId id) const override;
        Loaded loaded(DocumentId id) const override;
        void load(DocumentId id, const std::string& path, TextEncoding encoding,
                  const ScanResult& scan, bool at_once) override;
        void finish_load(DocumentId id, const std::string& path, bool read_only) override;
        void set_locked(DocumentId id, bool locked) override;
        void mark_modified(DocumentId id) override;
        void note_file_mode(DocumentId id, unsigned mode) override;
        void keep_view(DocumentId id) override;
        void know_base(DocumentId id, const FileStamp& stamp, FileText file, bool same) override;
        void keep_format(DocumentId id) override;
        void restore_view(DocumentId id) override;
        void refresh_tab(DocumentId id) override;
        void forget_view(DocumentId id) { views_.erase(id); }

    private:
        DocumentTabs& tabs_;
        std::map<DocumentId, ViewPosition> views_; // kept for restore_view()
    };
    // Before pages_, which tell of their changes while they are destroyed.
    Pages access_{*this};
    DocumentEvents events_;
    // The look that every new page gets (set_look).
    EditorLook look_;
    SpellChecker* spell_ = nullptr;  // borrowed; set_spell_checker()
    gtkx::ObjectPtr<GtkWidget> box_; // holds the notebook; sees presses before the notebook
    gtkx::ObjectPtr<GtkWidget> notebook_;
    std::vector<std::unique_ptr<Page>> pages_;
    std::vector<DocumentId> pending_closes_;
    guint idle_id_ = 0;
    bool changing_ = false; // true while this object removes or inserts a page itself
    std::optional<ClosePress> close_press_;
    std::optional<DocumentId> last_tab_; // set_last_tab()
    gtkx::SignalConnection page_changed_;
    gtkx::SignalConnection reordered_;
    gtkx::SignalConnection pressed_;
};

} // namespace vermilion::ui
