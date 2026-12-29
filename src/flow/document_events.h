// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What an edit, a load, a save or a change on disk of a page means for everything around it.

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "core/baseline.h"
#include "core/document_list.h"
#include "core/file_place.h"
#include "core/text_format.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/background_task.h"
#include "flow/document_observer.h"
#include "flow/document_saver.h"
#include "flow/file_probe.h"
#include "flow/save_host.h"

namespace vermilion {

// The pages by document id, for the window to fill in. Every call comes from the main loop; one
// that changes a page does nothing for an id that has none.
class DocumentPages {
public:
    virtual ~DocumentPages() = default;

    struct Page {
        bool busy = false; // it loads, saves or is locked
        std::uint64_t characters = 0;
        ReadBack read_back = ReadBack::None;
        std::uint64_t edits = 0; // another number whenever the text is another one
    };
    // The format that the bytes of the latest load had.
    struct Loaded {
        TextFormat format;
        bool mixed_line_endings = false;
    };

    // Nothing for an id that has no page.
    virtual std::optional<Page> page(DocumentId id) const = 0;
    // The version of the file that a recovery copy names (DocumentFile::baseline_for_copy()).
    virtual std::optional<Baseline> baseline(DocumentId id) const = 0;
    virtual FilePlace place(DocumentId id) const = 0;
    virtual Loaded loaded(DocumentId id) const = 0;

    // Loads the bytes of the scan (EditorPage::load()), or at once when they are not too many.
    virtual void load(DocumentId id, const std::string& path, TextEncoding encoding,
                      const ScanResult& scan, bool at_once) = 0;
    virtual void finish_load(DocumentId id, const std::string& path, bool read_only) = 0;
    virtual void set_locked(DocumentId id, bool locked) = 0;
    virtual void mark_modified(DocumentId id) = 0;
    virtual void note_file_mode(DocumentId id, unsigned mode) = 0;
    // The file as it is on the disk, which may be the version that a recovered text is made from.
    virtual void know_base(DocumentId /*id*/, const FileStamp& /*stamp*/, FileText /*file*/,
                           bool /*same*/) {}
    // Where the person is looking: kept before a reload, and put back after it.
    virtual void keep_view(DocumentId id) = 0;
    // The list is about to take the format of a reload; the old one stays with the old text.
    virtual void keep_format(DocumentId id) = 0;
    virtual void restore_view(DocumentId id) = 0;
    // Shows the record's title, path and mark on the tab.
    virtual void refresh_tab(DocumentId id) = 0;
};

// Keeps the list of documents, crash recovery (the observer) and the window in step with the pages,
// which tell of what happens to them through the on_... functions. Main loop only.
class DocumentEvents {
public:
    // The meaning of each is the one of DocumentTabs::Callbacks (ui/document_tabs.h).
    struct Callbacks {
        std::function<void()> changed;
        std::function<void(const std::string&)> message;
        std::function<void(const std::string&, const std::string&)> load_failed;
        std::function<void(DocumentId, DocumentSaver::Outcome, const std::string&)> saved;
        std::function<void(DocumentId)> settled;        // may be empty
        std::function<void(DocumentId)> opened;         // may be empty
        std::function<void(DocumentId)> read_back_late; // may be empty
        // The file has been read for reopen(), and its lines measured in the new encoding: the
        // function goes on (true) or leaves the document as it is (false). Empty: it goes on.
        std::function<void(DocumentId, const ScanResult&, std::function<void(bool)>)> may_reopen =
            {};
        std::function<void()> edited = {}; // a text changes, by whomever; may be empty
        // The file is known better than when it was looked at last: it is to be looked at again.
        // May be empty.
        std::function<void(DocumentId)> look_again = {};
    };

    // list and pages are borrowed and must outlive this object.
    DocumentEvents(DocumentList& list, DocumentPages& pages, Callbacks callbacks);

    DocumentEvents(const DocumentEvents&) = delete;
    DocumentEvents& operator=(const DocumentEvents&) = delete;

    // The listener, or none (nullptr). Borrowed: it must outlive this object, or be removed first.
    void set_observer(DocumentObserver* observer) { observer_ = observer; }

    // The page of a new tab begins its first load: only that one tells Callbacks::opened. A quiet
    // one says nothing on the status bar, which counts the files of its long row.
    void expect_first_load(DocumentId id, bool quiet = false) { first_loads_[id] = quiet; }
    // A recovered document knows where its file was.
    void placed(DocumentId id, const FilePlace& place);
    // And so that the text can be merged when the file changes, the file is read, while it is still
    // the version that the copy names: by its times, or else by its `content`, when only its
    // permissions or its name have changed. Then a save has nothing to ask either.
    void read_base(DocumentId id, std::optional<KeptHash> content);
    // The tab closes; its page still exists. A Reopen as that is under way ends.
    void closing(DocumentId id);

    void on_modified(DocumentId id, bool modified);
    void on_edited(DocumentId id);
    void on_load_progress(DocumentId id, int percent);
    // `all_shown`: every byte could be shown; otherwise the document is read-only.
    void on_loaded(DocumentId id, bool all_shown);
    void on_save_begun(DocumentId id);
    void on_saved(DocumentId id, DocumentSaver::Outcome outcome, const std::string& error);
    void on_read_back_late(DocumentId id);
    // A look at the file found its bytes as they were, with other times: the copies are to know.
    void baseline_moved(DocumentId id);
    // An Undo or a Redo went to a text that is made from another version of the file.
    void on_other_version(DocumentId id);
    DocumentFormat format(DocumentId id) const;
    void on_format_back(DocumentId id, const DocumentFormat& format);
    // The file is about to be written in place (DocumentObserver::document_at_risk()).
    void at_risk(DocumentId id, std::function<void()> go_on);

    // Encoding > Reopen as: reads the document's file again through a FileProbe (a FIFO, a device
    // or a folder in its place is refused, F2) and loads exactly the bytes it read with this
    // encoding, which becomes the document's; their stamp is the baseline (F1). The page is locked
    // while the file is read, and its text and format change only once the probe has read it. A
    // probe that fails leaves the text and the format as they were, unlocks the page and gives
    // Callbacks::load_failed "Could not reopen \u201cT\u201d" (T the title) with the reason; a
    // failed load closes the tab like a failed open. Nothing happens for an unknown document, an
    // untitled one or a busy page; closing the tab stops the reopen.
    void reopen(DocumentId id, TextEncoding encoding);

    // While a question about the document is open (DocumentList::held()) its text stays, here as in
    // reload(). A reopen that has read its file by then lets go of the page and begins anew when
    // the question is answered, if the text is still the one that it was asked for and no save of
    // it has been asked for since.
    void released(DocumentId id) { reopen_waiting(id); }

    // A save of the text is wanted while a Reopen as still reads the file, or waits: that one is
    // over, and the page is free with its text.
    void give_up_reopen(DocumentId id);

    // Reloads the document from its file because the file changed on disk. scan is the scan of the
    // new content (by FileProbe, with its bytes): the text becomes exactly those bytes and their
    // stamp the baseline, as in DocumentTabs::add_file(). The text is replaced (the undo history is
    // cleared by the load), the cursor and the scroll position are kept, and message replaces the
    // usual "loaded" line on the status bar when the load has ended. The encoding stays as it is
    // when the user chose it with Reopen as (core/reload_format.h). The document stops counting as
    // deleted on disk. False, and nothing changes, for an unknown document, an untitled one or a
    // page that loads, saves, is locked or is held.
    bool reload(DocumentId id, const ScanResult& scan, const std::string& message);

    // The document's text now counts as edited: its modified flag turns on (the tab shows the
    // unsaved mark, and crash recovery is told of an edit). Nothing for an unknown id.
    void mark_modified(DocumentId id);

    // The document was just marked deleted_on_disk in the list: shows the mark on its tab, tells
    // the observer (a recovery copy of the text) and the window. Nothing for an unknown id.
    void note_deleted_on_disk(DocumentId id);

    // A page was locked or unlocked from outside: tells the window, whose commands follow.
    void note_lock();

    // The document's deleted_on_disk mark was just cleared in the list while it kept its text (its
    // file came back): refreshes its tab and tells the window (its commands follow). The observer
    // is not told: the text keeps its recovery copy while it has unsaved changes. Nothing for an
    // unknown id.
    void note_back_on_disk(DocumentId id);

    // A look at the document's file saw this mode (st_mode).
    void note_file_mode(DocumentId id, unsigned mode);

private:
    void report_baseline(DocumentId id);
    // What the person has asked for, and the text that it was about.
    struct Reopen {
        TextEncoding encoding = TextEncoding::Utf8;
        std::uint64_t edits = 0;
        std::uint64_t saves = 0; // DocumentList::save_wishes() then
        bool only_here = false;  // the text was in no file, which has been asked about
    };
    void reopen_with(DocumentId id, const Reopen& wish, const ScanResult& scan);
    bool still_wanted(DocumentId id, const Reopen& wish);
    void on_base_probed(DocumentId id, std::optional<KeptHash> content,
                        const FileProbe::Result& result);
    void reopen_waiting(DocumentId id);
    void on_reopen_probed(DocumentId id, const Reopen& asked, const FileProbe::Result& result);

    DocumentList& list_;
    DocumentPages& pages_;
    Callbacks callbacks_;
    DocumentObserver* observer_ = nullptr;
    std::map<DocumentId, bool> first_loads_;
    // The status line of a reload from disk, until its load has ended.
    std::map<DocumentId, std::string> reloads_;
    // The probes of Reopen as, while they read the file.
    std::map<DocumentId, std::unique_ptr<FileProbe>> reopens_; // and those of read_base()
    std::map<DocumentId, Reopen> waiting_;
    std::set<DocumentId> reading_; // reopens_ has a Reopen as for them, whose page is locked
    BackgroundScope bases_;        // last member: it goes first
};

} // namespace vermilion
