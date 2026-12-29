// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Looks at a document's file when it may have changed, and applies the policy of external_change.h.

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/baseline.h"
#include "core/document_list.h"
#include "core/external_change.h"
#include "core/file_stamp.h"
#include "core/settings_keys.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/background_task.h"
#include "flow/banner_offer.h"
#include "flow/debounce_timer.h"
#include "flow/file_inspector.h"
#include "flow/file_probe.h"
#include "flow/file_watcher.h"
#include "gtkx/async_guard.h"

namespace vermilion {

// What the controller needs from the document pages and the window, by document id. The window's
// implementation reaches the pages; the tests use a recording fake. Every call comes from the main
// loop. A page can disappear at any time: the controller checks page_state() after every wait.
class ExternalChangeHost {
public:
    virtual ~ExternalChangeHost() = default;

    struct PageState {
        // The page is not loading, saving, locked or recording its baseline: its text and its
        // baseline can be trusted. A look at the file waits until this is true.
        bool quiet = false;
        bool wrapped = false;    // Word Wrap is on
        std::uint64_t edits = 0; // the changes of the text so far, counted
        // The file's path and stamp as they were when the text and the file were last equal.
        std::optional<Baseline> baseline;
        // The file does not hold what the page last saved to it (EditorPage::read_back()).
        bool not_as_saved = false;
        // The page's last save stopped half way and left a part of each text in the file.
        bool half_saved = false;
        // The file that the name led to when the page read it; empty when that is not known.
        std::string target;
    };

    // Nothing for an id that has no page.
    virtual std::optional<PageState> page_state(DocumentId id) const = 0;

    // SaveHost::settle_typing().
    virtual void settle_typing(DocumentId /*id*/) {}
    // The page's baseline becomes this stamp (its path stays).
    virtual void set_baseline(DocumentId id, const FileStamp& stamp) = 0;

    // The mode of the document's file, seen by a look at it. The default does nothing.
    virtual void file_mode_seen(DocumentId /*id*/, unsigned /*mode*/) {}

    // Shows the banner on the document's page with the offer's text, labels and answers, replacing
    // a banner that is already shown. The answers may be called later, from the banner's buttons.
    virtual void show_banner(DocumentId id, BannerOffer offer) = 0;

    // Merging the document with its changed file (EditorPage::begin_merge() and what follows it):
    // the text that both versions started from, null when it cannot be merged; the two texts of the
    // document while its page is locked; and its end with the edits or without. An end is false
    // when the text is not the one of the start. The defaults cannot merge.
    virtual std::shared_ptr<const std::string> merge_base(DocumentId /*id*/) const {
        return nullptr;
    }
    virtual std::optional<MergeTexts> begin_merge(DocumentId /*id*/) { return std::nullopt; }
    virtual void give_up_merge(DocumentId /*id*/) {}
    virtual bool end_merge(DocumentId /*id*/, const GatheredEdits& /*edits*/,
                           const FileStamp& /*stamp*/, FileText /*theirs*/,
                           const std::vector<DiffPlace>& /*places*/) {
        return false;
    }

    // How many places of a merge still wait for a choice (EditorPage::undecided()), and all of
    // them decided as they are.
    virtual std::size_t undecided(DocumentId /*id*/) const { return 0; }
    virtual void decide_all(DocumentId /*id*/) {}

    // Hides the banner; does nothing when none is shown.
    virtual void hide_banner(DocumentId id) = 0;

    // Starts reloading the document from its file with this scan of the new content (the
    // document's own encoding rule is the host's business); `message` is the status line to show
    // when it has loaded. True when it started, false when the page cannot reload now.
    virtual bool reload(DocumentId id, const ScanResult& scan, const std::string& message) = 0;

    // The document's text now counts as edited (its modified flag turns on).
    virtual void mark_modified(DocumentId id) = 0;

    // The document was just marked deleted_on_disk in the list: refresh its tab label and tell
    // crash recovery.
    virtual void deleted_on_disk(DocumentId id) = 0;

    // The document's file came back and the user kept the text (Keep mine on the banner
    // Returned): deleted_on_disk was just cleared in the list. Refresh its tab label and the
    // window's commands. The default does nothing.
    virtual void back_on_disk(DocumentId /*id*/) {}

    // Asks the open-time question again before a reload (a very long line, a NUL byte); `go`
    // runs only when the user chooses to reload anyway.
    virtual void ask_reload_anyway(const std::string& message, const std::string& detail,
                                   std::function<void()> go) = 0;

    // File > Reload from Disk asks before it replaces the text: shows a question with two buttons,
    // `go_label` and Cancel (Cancel is the default). With `offer_dont_ask` the question also has
    // a check box labelled dont_ask_again_label(). `go` runs only when the user chooses
    // `go_label`, with the state of the check box (false when none is offered); it may run long
    // after this call, and never when the user cancels. The default shows nothing and never calls
    // `go`: a host that cannot ask never starts a reload.
    virtual void ask_reload(const std::string& /*message*/, const std::string& /*detail*/,
                            const std::string& /*go_label*/, bool /*offer_dont_ask*/,
                            std::function<void(bool)> /*go*/) {}

    // The setting "ask before reloading a large file" ([files] confirm_large_reload). The default
    // is true.
    virtual bool confirm_large_reload() const { return true; }

    // Turns that setting on or off and saves the settings file; a save that fails shows a line on
    // the status bar (the change then holds until the program ends). The default does nothing.
    virtual void set_confirm_large_reload(bool /*confirm*/) {}

    // The banner's Save Again: saves the document over its file. The default does nothing.
    virtual void save_again(DocumentId /*id*/) {}

    // The banner's Save As. The default does nothing.
    virtual void save_as(DocumentId /*id*/) {}

    // A line for the status bar.
    virtual void message(const std::string& text) = 0;

    // The banner's Show diff: shows the document's text against its file in the diff window. The
    // default does nothing.
    virtual void show_diff(DocumentId /*id*/) {}
};

// Watches the active document's file, and checks a document's file on demand, then applies the
// decision of core/external_change.h: nothing, a recorded touch, a silent reload, a banner or a
// deleted mark. It owns no widget: everything it does to a page goes through the host. A check
// reads only what it needs (time and size first, the bytes only when those differ), off the main
// loop, and drops its answer when the document or its baseline changed meanwhile. The banner's
// buttons are banner_buttons() of its kind: Reload, Keep mine or Ignore, and on the banners Changed
// and Returned a third, Show diff, which only asks the host's show_diff() for the document and
// leaves the banner as it is. Before them the banner Changed has Merge, when the document is edited
// and the host can merge it (external_change_merge.cpp): the changes of the file go into the text,
// and where both changed the same lines the text stays, the diff window is shown, and a banner of
// its own stays until every such place is decided there or by its Keep mine. A merge is given up
// when the document was saved or loaded, or its text changed, while it was worked out. The banner
// NotAsSaved has Save Again (the host's save_again()), Reload, which asks as reload_from_disk()
// does because the text may be the only good one, and Show diff, which is left out when the file is
// over kLargeFileBytes: the diff window does not compare it.
class ExternalChangeController {
public:
    // list and host are borrowed and must outlive this object. `timer` is the watcher's debounce
    // timer (a GlibTimer in the program).
    ExternalChangeController(DocumentList& list, ExternalChangeHost& host,
                             std::unique_ptr<DebounceTimer> timer,
                             unsigned delay_ms = FileWatcher::kDefaultDelayMs);

    // Stops watching, cancels the probes under way and drops every answer still to come.
    ~ExternalChangeController();

    ExternalChangeController(const ExternalChangeController&) = delete;
    ExternalChangeController& operator=(const ExternalChangeController&) = delete;

    // Call after every change of the documents or the active tab. Watches the active document's
    // file (nothing for an untitled document or no document); when the active document is another
    // one than at the last call, it is checked at once (the tab switch).
    void follow_active();

    // Looks at the file of document id now. Does nothing for an unknown document or an untitled
    // one. While the page is not quiet or has no baseline yet, or a check of this document is under
    // way, the check is remembered and runs when settled() or follow_active() is next called for
    // it, or when the running check ends.
    void check(DocumentId id);

    // The answer of look(): what the document's file is, compared with the document's baseline.
    using LookDone = std::function<void(FileLook)>;

    // A read-only look at the document's file, for the question before its tab closes and at
    // quit: it changes nothing except that a missing file is marked deleted_on_disk (as check()
    // does: the list flag, the host's hide_banner() and deleted_on_disk(), and the status line). No
    // banner, no reload, no new baseline. Independent of check() and of any check under way for
    // the same document. `done` is called exactly once with the answer, from the main loop, unless
    // the controller is destroyed first (then never); it may run before look() returns when
    // nothing can be looked at. The answer is Unknown for an unknown or untitled document, a page
    // that is not quiet or has no baseline for the document's path, a file that cannot be read, or
    // a document, path or baseline that changed while the look was under way.
    void look(DocumentId id, LookDone done);

    // File > Reload from Disk: reloads the document from its file because the user asked, even
    // when the file did not change. Does nothing for an unknown document, an untitled one or one
    // without a page. While the page is not quiet or a check or reload of this document is under
    // way it only says so on the status line (reload_busy_message). Otherwise it reads the size of
    // the file: unreadable gives reload_failed_message, missing gives reload_missing_message (the
    // document is not marked deleted here). A file over the large-file limit
    // (set_large_file_limit) asks the open-time size question first (large_file_question, through
    // the host's ask_reload_anyway()), and reload_ask() then leaves out its own question about a
    // large file. Then reload_ask() decides whether to ask first (the host's ask_reload()); an
    // answer that comes after the controller is gone is ignored. The reload itself is the banner's
    // Reload: the file is scanned off the main loop, a NUL byte or a very long line asks the
    // open-time question again, and with unsaved text and a file after whose reload no Undo leads
    // back to it (ScanResult::not_all_text) a question says so, unless one has just told of the
    // loss; and the status line says reloaded_by_hand_message. A tick in the
    // "do not ask again" box of the large-file question turns the setting off
    // (set_confirm_large_reload(false)) when the user goes on.
    void reload_from_disk(DocumentId id);

    // The page of id may have become quiet (a load or a baseline read ended, a lock ended, the last
    // question was answered): goes on with the check, the reload or the merge that was waiting for
    // it, if any.
    void settled(DocumentId id);

    // A choice was made in the diff window, or taken back: the banner of the open places follows.
    void places_changed(DocumentId id) { check(id); }

    // How long the answer of a question waits for a look that is under way; the tests set another.
    static constexpr unsigned kAnswerLimitMs = 5000;
    void set_answer_limit(unsigned limit_ms) { answer_limit_ms_ = limit_ms; }

    // The path being watched; empty when none.
    const std::string& watched_path() const { return watcher_.path(); }

    // True while any check or reload scan is under way.
    bool busy() const { return !running_.empty(); }

    // The longest line, in characters, that a file may have to be reloaded without a question or a
    // banner (open_warning in core/text_scan.h). Scans that finish after the call use it; until the
    // first call it is kDefaultLongLineLimit. The settings give it (ui/appearance_host.h).
    void set_long_line_limit(std::uint64_t limit) { long_line_limit_ = limit; }

    // The large-file limit of the settings, in megabytes (over_large_file_limit in
    // core/text_scan.h): File > Reload from Disk and the banner's Reload ask the open-time size
    // question (large_file_question in core/open_messages.h, through the host's
    // ask_reload_anyway()) before they read a file over it (F12). Until the first call it is the
    // settings' default. The settings give it (ui/appearance_host.h).
    void set_large_file_limit(std::uint64_t limit_mb) { large_file_limit_mb_ = limit_mb; }

private:
    void on_look();
    void on_stat(DocumentId id, const std::string& path, const FileInspection& seen);
    void on_hashed(DocumentId id, const std::string& path, const FileStamp& used,
                   const FileInspection& seen);
    void conclude(DocumentId id, const FileStamp& stamp, const FileInspection& seen);
    void finish(DocumentId id);
    // The check, scan or answer of the document that was under way has ended.
    void look_ended(DocumentId id);
    // Does `work`, a reload that the person has asked for or agreed to, now, or as soon as what is
    // under way for the document has ended: with a file that another program keeps writing to, a
    // look at it is under way again and again, and the answer went into nothing (LB-81). Checks
    // stand back until it is done. An answer that has waited for kAnswerLimitMs, for a share that
    // hangs, is given up with the line of a busy document: the person has gone on, and may have
    // typed. Only for the answer of a question, which is gone with it: the bar stays, its Reload
    // can be pressed again, and Keep mine is about the version that the bar told of, no newer one.
    void when_looked(DocumentId id, std::function<void()> work);
    static void run_answers(gpointer ticket);
    void show_banner(DocumentId id, BannerKind kind, const FileStamp& file);
    void settle_banner(DocumentId id);
    void start_scan(DocumentId id, bool silent);
    void on_scanned(DocumentId id, bool silent, const FileProbe::Result& result);
    void do_reload(DocumentId id, const ScanResult& scan, bool by_hand);
    void on_banner_reload(DocumentId id);
    void on_banner_secondary(DocumentId id, BannerKind kind);
    void on_banner_diff(DocumentId id);
    void on_banner_save(DocumentId id);
    // The banner's Merge (external_change_merge.cpp).
    struct Merged;
    void on_banner_merge(DocumentId id);
    void on_merge_read(DocumentId id, const std::shared_ptr<const std::string>& base,
                       const FileProbe::Result& read);
    void refuse_merge(DocumentId id, const std::string& reason);
    static Merged work_merge(const MergeTexts& texts, const std::string& bytes,
                             std::uint64_t long_line_limit, const CancelCheck& cancelled);
    void on_merged(DocumentId id, const FileStamp& stamp, const Merged& merged);
    void on_looked(DocumentId id, const std::string& path, const FileStamp& used, bool hashed,
                   const FileInspection& seen, LookDone done);
    void on_reload_inspected(DocumentId id, const std::string& path, const FileInspection& seen);
    void ask_anyway(DocumentId id, const std::string& message, const std::string& detail,
                    std::function<void()> go);
    void ask_reload(DocumentId id, const std::string& message, const std::string& detail,
                    const std::string& go_label, bool offer_dont_ask, std::function<void(bool)> go);
    void ask_before_reload(DocumentId id, std::uint64_t size, bool large_asked);
    void large_reload_confirmed(DocumentId id, std::uint64_t size);
    void reload_confirmed(DocumentId id, bool stop_asking);
    void on_banner_inspected(DocumentId id, const std::string& path, const FileInspection& seen);
    void banner_large_confirmed(DocumentId id);

    DocumentList& list_;
    ExternalChangeHost& host_;
    FileWatcher watcher_;
    DocumentId watched_ = 0; // the document the watcher follows, 0 for none
    std::uint64_t long_line_limit_ = kDefaultLongLineLimit;
    std::uint64_t large_file_limit_mb_ =
        static_cast<std::uint64_t>(settings::kLargeFileLimitDefault);
    std::set<DocumentId> wanted_;  // checks that wait for a quiet page
    std::set<DocumentId> running_; // documents with a check, scan or answer under way
    struct Answer {
        std::function<void()> work;
        std::int64_t since_us = 0;
    };
    std::map<DocumentId, Answer> answers_; // when_looked()
    // What the person agreed to when they asked for a reload or answered for one. What is typed
    // after that is not theirs to lose: a reload that comes later than the next change begins anew,
    // with its questions.
    struct Agreed {
        std::uint64_t edits = 0; // PageState::edits then
        std::uint64_t saves =
            0; // DocumentList::save_wishes() then: a save asked for since ends the wish
        bool changes_lost = false; // a question has said that the unsaved text will be lost
        std::optional<std::uint64_t> version; // the file's bytes that a question told of, by hash
    };
    void agree(DocumentId id, bool changes_lost);
    bool agreed(DocumentId id) const;
    bool saved_since(DocumentId id) const;
    std::map<DocumentId, Agreed> agreed_;
    // Whether the text may not be replaced now, nor asked about: the page is not quiet, or a
    // question about it is open (DocumentList::held()). A look goes on, and may show a bar.
    bool must_wait(DocumentId id) const;
    // A reload or a merge has read the file, and a question about the text is open, or a save is
    // under way: `work` begins it anew once the page is quiet. Any other wish for the document ends
    // it.
    void postpone(DocumentId id, std::function<void()> work);
    void postpone_reload(DocumentId id, bool by_hand);
    void scan_again(DocumentId id, bool by_hand);
    bool may_go_on(DocumentId id) const; // postpone() was called, and nobody is asked any longer
    std::map<DocumentId, std::function<void()>> postponed_;
    unsigned answer_limit_ms_ = kAnswerLimitMs;
    std::map<DocumentId, std::size_t> merged_places_; // open places right after a merge
    std::map<DocumentId, FileStamp> shown_;           // the version of the file that a bar told of
    std::set<DocumentId> by_hand_; // documents whose scan under way is a File > Reload from Disk
    std::map<DocumentId, std::unique_ptr<FileProbe>> probes_;
    BackgroundScope merges_;                                 // the merges being worked out
    gtkx::AsyncGuard<ExternalChangeController> guard_{this}; // last member: it goes first
};

} // namespace vermilion
