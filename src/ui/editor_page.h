// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One document's editor page: text, view, tab label, and for a file its source file, load, save.

#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/baseline.h"
#include "core/editor_look.h"
#include "core/file_place.h"
#include "core/held_events.h"
#include "core/indent_style.h"
#include "core/open_timing.h"
#include "core/text_format.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/banner_offer.h"
#include "flow/document_file.h"
#include "flow/document_loader.h"
#include "flow/document_saver.h"
#include "flow/merge_places.h"
#include "flow/search_session.h"
#include "gtkx/object_ptr.h"
#include "text/own_text.h"
#include "ui/change_banner.h"
#include "ui/line_numbers.h"
#include "ui/page_looks.h"
#include "ui/status_bar.h"
#include "ui/tab_label.h"
#include "ui/typewriter_scroll.h"
#include "ui/view_place.h"

namespace vermilion::ui {

enum class LoadOutcome { Loaded, LoadedWithInvalidBytes };

class EditorPage {
public:
    // While a file loads nothing is passed on: its text is not an edit. While it saves, what is
    // typed or undone is an edit after the save.
    struct Callbacks {
        std::function<void()> close;            // the tab's close button or a middle click
        std::function<void(int)> scroll_tabs;   // mouse wheel over the tab: +1 or -1
        std::function<void(bool)> modified;     // the text is edited, or saved, now
        std::function<void()> cursor;           // the cursor moved or the mode was toggled
        std::function<void(int)> load_progress; // percent loaded, only when it changes
        // The load ended, and whether every byte could be shown: a document of which some are
        // escapes must not be saved. Runs last and may destroy this page.
        std::function<void(LoadOutcome)> loaded;
        std::function<void()> save_begun; // the writing begins
        // The save ended; runs last and may destroy this page. The error text when Failed.
        std::function<void(DocumentSaver::Outcome, const std::string&)> saved;
        // The text changed, or its format was marked as changed (mark_modified); not while a file
        // loads.
        std::function<void()> edited;
        // The file of a save was read back only after kReadBackLimitMs: read_back() has the answer,
        // and when it is right and the text has not changed since, the document is saved now.
        std::function<void()> read_back_late = {};
        // An Undo came after a merge: the page knows its file as it did before the merge, so the
        // file is to be looked at.
        std::function<void()> undone_after_merge = {};
        // The save is about to write the file in place (DocumentSaver::Callbacks::before_in_place).
        std::function<void(std::function<void()> go_on)> at_risk = {};
        // DocumentFile::Callbacks::format and format_back.
        std::function<DocumentFormat()> format = {};
        std::function<void(const DocumentFormat&)> format_back = {};
        // Nothing is unfinished any more: what waited for that may go on.
        std::function<void()> finished = {};
    };

    // An empty, editable page with the classic scheme, line numbers and no word wrap. The text is
    // kept exactly as in the file: no newline is removed at the end on load or added on save.
    explicit EditorPage(Callbacks callbacks);

    ~EditorPage();
    EditorPage(const EditorPage&) = delete;
    EditorPage& operator=(const EditorPage&) = delete;

    // The notebook page: a vertical box with the change banner (hidden) above the scrolled view.
    GtkWidget* widget() const { return root_.get(); }
    GtkWidget* tab() const { return label_->widget(); }
    // A view of our own text (ui/own_view.h; borrowed).
    GtkWidget* view() const { return view_.get(); }
    // The text; whoever works on it while the tab may be closed keeps it.
    const std::shared_ptr<OwnText>& document() const { return text_; }
    PageLooks& looks() const { return *looks_; }
    // The same text for a search, which shows its matches here.
    SearchedText searched() const;

    // The strip above the text (ui/change_banner.h). show_banner() shows the offer's text with its
    // buttons (the third only when its label is not empty) and replaces a banner that is already
    // shown, together with its functions. A click runs on_primary, on_secondary or on_third (a
    // copy, so the function may call hide_banner()); the banner stays until hide_banner(). load()
    // hides it. The functions must not destroy the page.
    void show_banner(BannerOffer offer);
    void hide_banner();
    bool banner_visible() const;
    // The text of the banner that is shown; empty when none.
    const std::string& banner_text() const;

    void set_label(const std::string& title, const std::string& tooltip, bool modified);
    bool contains_close_button(GtkWidget* widget) const;

    // Starts loading the bytes that a scan of the file at path (absolute) read (scan.bytes; see
    // core/text_scan.h) with exactly this encoding, replacing the text (flow/document_loader.h).
    // The file is not opened again: the text is exactly the bytes that were checked, and once the
    // load ends well (Loaded or LoadedWithInvalidBytes) their stamp (file_stamp(scan)) is the
    // page's baseline, with no new read of the file (F1). The page cannot be edited, and the text
    // is outside the undo history, until the load ends.
    void load(const std::string& path, TextEncoding encoding, const ScanResult& scan);
    // The same for the page's own file, which another program has written. One of at most
    // kLargeFileBytes is done when this returns (the page's `loaded`
    // has run), unless some of its bytes cannot be shown. The person may be typing when a file is
    // loaded again by itself: while a load goes on the keys are dropped, and the first letters were
    // lost without a sign. In one go the keys wait for it and come into the new text.
    // The text stays until the new one is there, and one Undo brings it back, with every step
    // before it (Adam, 27 December 2026); the file counts as changed again then.
    void load_again(const std::string& path, TextEncoding encoding, const ScanResult& scan);
    bool loading() const { return loader_ != nullptr || at_once_; }

    // After a successful load: editable unless read_only, the language guessed from path, the
    // cursor at the start and the text unmodified.
    void finish_load(const std::string& path, bool read_only);

    // The times of the latest load (core/open_timing.h): load() sets started_us and clears the
    // rest, the end of the read sets read_us, and finish_load() sets language_us, the time of
    // its guess_language(). All zero before the first load.
    const LoadTimes& load_times() const { return load_times_; }

    // Starts saving the text to path (absolute) with format; Save As when path is not where the
    // page's file is. The text as it is now is written; what is typed meanwhile is an edit after
    // the save. The save ends when the
    // file has been read back on a worker thread and compared with the text (core/saved_check.h):
    // Saved, with the stamp of the bytes read back as the new baseline; or NotKept or NotReadBack,
    // after which the document is edited, whatever Undo does, until a save goes well (LB-49).
    // Without an answer in kReadBackLimitMs it is NotReadBack, and the answer is taken when it
    // comes (Callbacks::read_back_late). Unless overwrite_changes is true, a save to the page's own
    // file first compares the file's time and size with the page's baseline (core/baseline.h); if
    // they differ the save ends with ChangedOnDisk and writes nothing (the caller asks Save
    // Anyway); the file is looked at once more just before the new one takes its place.
    // A symbolic link stays one: the file it leads to is written. A save that Failed may have
    // harmed the page's file where it is written in place (core/file_save.h), so the file is looked
    // at before the save ends: unless it is as it was, the document is edited, whatever Undo does,
    // as after NotKept. The next save writes over a file that was cut short, and asks before it
    // writes over what another program put there meanwhile. Harmed is such a failure that may have
    // left a part of each text in the file (read_back() is Half then).
    // A save to the page's own file goes only where its name led when the text was read (place()):
    // else it ends with LeadsElsewhere and writes nothing, unless `anywhere` is true (the person
    // has just chosen the name).
    void save(const std::string& path, const TextFormat& format, bool overwrite_changes,
              bool anywhere = false);

    // True from the call of save() until its end, also while the file's time is being read and
    // while the file is read back.
    bool saving() const { return file_->saving(); }

    // What reading the file back after the latest save found (flow/save_host.h). None before the
    // first save, while a file is read back or after a save that failed, and once a load or a
    // baseline of other bytes has made it old. While a file is written it still tells of the save
    // before. Half after a save that ended as Harmed.
    using ReadBack = vermilion::ReadBack;
    ReadBack read_back() const { return file_->read_back(); }

    // How a saved file is read back, on a worker thread: check_saved_file with kReadBackLimitMs
    // unless a test sets another.
    using SavedChecker = DocumentFile::SavedChecker;
    void set_saved_checker(SavedChecker checker, unsigned limit_ms = kReadBackLimitMs) {
        file_->set_saved_checker(std::move(checker), limit_ms);
    }

    // Locks the page for a job that edits the text in slices (Replace All, Adam 2026-11-16): the
    // view cannot be edited (a read-only page stays read-only after the unlock), busy() is true,
    // and the text's edit and cursor notifications are held back and passed on once at the
    // unlock. Locking a page that loads or saves, locking a locked page and unlocking a page that
    // is not locked do nothing.
    void set_locked(bool locked);
    bool locked() const { return held_.holding(); }

    // Until the save has written the file; then it is read back (saving() until the end).
    bool writing() const { return file_->writing(); }

    // How many times a file was loaded into the page: a place in the text means nothing any more
    // once this has changed.
    unsigned loads() const { return loads_; }

    // True while the page loads, saves or is locked: the commands that write it are off.
    // Locked from begin_merge() until its end.
    bool merging() const { return merging_; }
    bool busy() const { return loading() || saving() || locked(); }

    // Sets the language (syntax colouring) of guess_source_language(path) (ui/source_language.h);
    // plain text when nothing matches.
    void guess_language(const std::string& path);

    // After a load: the format that the loaded bytes had in their encoding, and whether their line
    // endings were mixed.
    const TextFormat& loaded_format() const { return file_->loaded_format(); }
    bool loaded_mixed() const { return file_->loaded_mixed(); }

    // Marks the text as changed, so a new format reaches the file with the next save.
    void mark_modified();

    // Replaces the text with the text of a recovery copy (UTF-8 without NUL; at most INT_MAX
    // bytes): one insert, outside the undo history, with the cursor at the start and the text
    // modified. It is not passed on as an edit, because the copy it came from still exists.
    void restore_text(const std::string& copied);

    // The text is based on the file at path (absolute) as a recovery copy knows it (its times
    // and size, but no hash): a time-only baseline, which a recovered document has until its first
    // save. See save(). Replaced after a successful save, and dropped by load().
    void expect_file_version(const std::string& path, const CopyVersion& version);

    // Where the page's file was and its mode when it was last seen: from a load, a save, a look
    // (note_file_mode) or a recovery copy (expect_file_place).
    const FilePlace& place() const { return file_->place(); }
    void note_file_mode(unsigned mode);
    void expect_file_place(FilePlace place) { file_->expect_place(std::move(place)); }

    // Where the user is looking (ui/view_place.h). A reload from disk keeps it; until the person
    // moves it stays the same over one reload after another.
    ViewPosition view_position() const;

    // Puts the cursor and the view back, clamped to the text as it is now. Does nothing while the
    // page loads. Call it after finish_load().
    void restore_view_position(const ViewPosition& position);

    // True when the page's text and baseline can be trusted: it does not load or save, and is not
    // locked. A look at the file waits until this is true.
    bool quiet() const { return !busy(); }
    // Letters that an input method has not finished (ViewTyping).
    bool has_unfinished() const;
    void settle_typing();

    // The page's baseline (core/baseline.h), when it has one.
    std::optional<Baseline> baseline() const { return file_->baseline(); }
    std::optional<Baseline> baseline_for_copy() const {
        return file_->baseline_for_copy(places_hold());
    }
    void know_base(const FileStamp& stamp, FileText file, bool same) {
        file_->know_base(stamp, std::move(file), same);
    }
    void keep_format() { file_->keep_format(); }

    // Makes this stamp the baseline; its path stays. Does nothing for a page without a baseline.
    void set_baseline_stamp(const FileStamp& stamp);

    // The merge with the page's file after another program changed it (core/text_merge.h). It needs
    // the text both versions started from: the page keeps the text of its last good load or save,
    // up to kDiffMaxBytes, so there is none for a recovered document, after Keep mine (the changes
    // refused then would come back) or after a save that went wrong. Null then: the page cannot
    // merge. A load, a save and Keep mine replace it, so a file that was read for a merge belongs
    // to the document only while this is the same text.
    std::shared_ptr<const std::string> merge_base() const {
        return file_->baseline() ? file_->merge_base().text : nullptr;
    }

    // Locks the page (set_locked) and gives both texts; nothing for a page that is busy or cannot
    // merge. end_merge() or give_up_merge() must follow.
    std::optional<MergeTexts> begin_merge();
    void give_up_merge();

    // Makes the edits (gather_edits()) as one action, which one Undo takes back, and unlocks the
    // page. The file as it was read, its stamp and its text, is what the page knows of it from now
    // on, so the next save does not ask about those changes. GTK does not tell what an Undo takes
    // back, so any Undo from then on, until a save has gone well, brings the old knowledge back:
    // the file counts as changed again, the next save asks, and the document can be merged again.
    // False, and nothing but the unlocking, when the text is not the one that begin_merge() gave:
    // the edits are for that one.
    //
    // `places` are where both versions changed the same lines (MergePlan::places): they stay open
    // until somebody chooses (choose()), and until then the next save is to ask (undecided()). They
    // are about the file as it was read, so a load, a save, Keep mine and an Undo end them.
    bool end_merge(const GatheredEdits& edits, const FileStamp& stamp, FileText theirs,
                   const std::vector<DiffPlace>& places = {});

    // The open places as lines of merge_base() and of the text now, and how many of them still
    // have other lines than the file.
    std::vector<DiffPlace> open_places() const;
    std::size_t undecided() const;
    // Every open place counts as decided as it is.
    void decide_all();

    // Whether there is something to save.
    bool modified() const { return modified_; }

    // The number of changes of the text so far: the same number, the same text.
    std::uint64_t edits() const { return edits_; }

    // Whether the text can be edited just now; a read-only page's never can.
    bool editable() const;

    // A choice of the diff window (core/diff_choice.h) as it is made in the text.
    struct Choice {
        std::uint64_t edits = 0;          // edits() of the text that was compared
        std::optional<TextEdit> edit;     // what it changes, if anything
        std::optional<std::size_t> place; // the open place that it decides, if any
        // The line of merge_base() after the change, when that is what the text was compared with.
        std::optional<std::size_t> their_end;
    };
    // Makes it, its edit as a step of its own that one Undo takes back. False, and nothing done,
    // when the text is another one by now, or cannot be edited (it is read-only, or the page is
    // busy).
    bool choose(const Choice& choice);
    // Whether the text is still as the latest choice left it; and that choice taken back, up to
    // kMostTakenBack of them one after another: its text and its place are as before. This is an
    // edit too, not an Undo, so that what the page knows of its file stays.
    bool can_take_back() const;
    bool take_back();

    void set_wrap(bool wrap);
    // How heavy the heaviest line of the text is now (core/line_weight.h).
    LineWeight line_weight() const;
    bool wraps() const;

    // Brings the page to this look (core/editor_look.h): the editor scheme (light or dark), the
    // highlight of the cursor's line, the tab width, auto-indent (Enter starts the new line with
    // the indentation of the line above), the shading of the bracket beside the cursor and its
    // partner, typewriter mode (ui/typewriter_scroll.h), the class vm-editor on the view, so that
    // the font rule of ui/font_style.h reaches it, and the colour of the misspelt words' dots of
    // the scheme. The Tab key types a tab or as many spaces as the tab width (which also is how
    // wide a tab character is drawn): core/indent_style.h says which, from the language, the text
    // as it was when the language was guessed (a load, Save As, a recovery) and the look's
    // indent_with. A page made new has the default look until its tabs give it the wanted one.
    // Nothing else of the page changes: the text, the cursor and the undo history stay. The code is
    // in editor_page_look.cpp.
    void apply_look(const EditorLook& look);

    // Puts `text` in at the cursor, or in the place of the selection as typing does, and the cursor
    // after it.
    void insert(const std::string& text);
    // The cursor's line, or the lines that the selection touches, change places with the line below
    // or above. The cursor and the selection go with them; at the edge of the text nothing happens.
    // Each of the two is one step of Undo, and does nothing in a text that cannot be edited. The
    // code is in editor_page_edit.cpp.
    void move_lines(bool down);

    // Line, column, mode, tab width and language; the format fields are left to the caller.
    CursorStatus status() const;

    // The whole text: UTF-8, every line ending an LF. The byte-order mark
    // and the line ending of the file are the document's format, not its text (core/text_codec.h).
    std::string text() const;

    // The length of the text in characters; cheap.
    std::uint64_t char_count() const;

private:
    void look_at_indent(); // how the text is indented, for the Tab key
    void set_tab_key();
    void begin_load(const std::string& path, const ScanResult& scan, TextEncoding encoding,
                    bool again);
    void load_apart(TextEncoding encoding, const ScanResult& scan);
    void take_loaded(const LoadedText& loaded);
    void on_loaded(LoadOutcome outcome);
    void on_text_changed();
    void on_cursor_moved();
    void set_modified(bool modified);
    void measure_numbers();
    void make_edits(const GatheredEdits& gathered);
    bool places_hold() const;
    TextEdit change_text(const TextEdit& edit);
    void leave_banner();
    void drop_banner_answers();

    Callbacks callbacks_;
    gtkx::ObjectPtr<GtkWidget> root_;     // the notebook page; the notebook holds a reference too
    gtkx::ObjectPtr<GtkWidget> scrolled_; // the text view's scrolled window, a child of root_
    std::shared_ptr<OwnText> text_;
    gtkx::ObjectPtr<GtkWidget> view_; // of text_, in scrolled_
    std::unique_ptr<LineNumbers> numbers_;
    std::shared_ptr<PageLooks> looks_; // who shows something with it asks whether it is there still
    std::unique_ptr<TypewriterScroll> typewriter_;
    std::unique_ptr<ViewPlace> view_place_;
    std::unique_ptr<TabLabel> label_;
    std::unique_ptr<ChangeBanner> banner_;
    std::function<void()> banner_primary_; // what the banner's buttons do, set by show_banner()
    std::function<void()> banner_secondary_;
    std::function<void()> banner_third_;
    std::function<void()> banner_merge_;
    std::unique_ptr<DocumentLoader> loader_; // set while the file loads
    LoadTimes load_times_;                   // load_times()
    std::unique_ptr<EditedText::Listener> changed_;
    std::unique_ptr<EditedText::Listener> moved_;
    // Whether the text is edited: any change of it says so, a save says no, and after an Undo the
    // text itself decides (DocumentFile::settle_after_history()).
    bool modified_ = false;
    // A load or restore_text() puts the text in: that is not an edit.
    bool clearing_ = false;
    bool at_once_ = false; // load_again() is at work, in one go
    bool again_ = false;   // the load is one of load_again()
    // How the text is indented, if it is, and what Settings say for a text that is not.
    std::optional<IndentStyle> indented_with_;
    IndentStyle indent_with_ = IndentStyle::Spaces;
    std::uint64_t edits_ = 0;          // changes of the text, counted
    bool merging_ = false;             // merging()
    std::uint64_t edits_at_merge_ = 0; // as many when begin_merge() gave it
    // The places that a merge left open. They count only while merge_base() is the text they name.
    std::unique_ptr<MergePlaces> places_;
    // What they are while the text is of this epoch, and what they were in the ones that an Undo or
    // a Redo can still come back to: a change of the whole text says nothing of where they went.
    void note_places();
    void change_epoch();
    std::uint64_t places_epoch_ = 0;
    MergePlaces::State places_now_;
    std::map<std::uint64_t, MergePlaces::State> places_then_;
    // A choice that can be taken back while the text is as it left it (`edits`): what was there,
    // and the places.
    struct Chosen {
        std::uint64_t edits = 0;
        std::optional<TextEdit> back;
        MergePlaces::State places;
    };
    static constexpr std::size_t kMostTakenBack = 100; // each holds all the places there were
    std::vector<Chosen> chosen_;
    unsigned loads_ = 0;
    // set_locked(): the notifications held back while a job edits the text, and whether the
    // view was editable before the lock.
    HeldEvents held_;
    bool in_history_ = false; // an Undo or a Redo is settled
    bool editable_before_lock_ = true;
    // What the text is to the file's class.
    class TextForFile : public DocumentText {
    public:
        explicit TextForFile(EditorPage& page) : page_(page) {}
        TextState state() const override { return page_.text_->state(); }
        std::uint64_t epoch() const override { return page_.text_->epoch(); }
        void part_steps() override { page_.text_->part_steps(); }
        bool joins_reading() const override { return page_.text_->history().joins_reading(); }
        bool modified() const override { return page_.modified_; }
        void set_modified(bool modified) override { page_.set_modified(modified); }

    private:
        EditorPage& page_;
    };
    TextForFile for_file_{*this};
    std::unique_ptr<DocumentFile> file_; // last member: it goes first
};

} // namespace vermilion::ui
