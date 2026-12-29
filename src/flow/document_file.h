// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What an open text knows of its file: where it is, what it held last, the saves, and whether the
// text is in it.

#pragma once

#include <gio/gio.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "core/baseline.h"
#include "core/file_place.h"
#include "core/save_watch.h"
#include "core/saved_check.h"
#include "core/text_codec.h"
#include "core/text_format.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/background_task.h"
#include "flow/document_saver.h"
#include "flow/glib_timer.h"
#include "flow/save_host.h"
#include "gtkx/async_guard.h"
#include "gtkx/object_ptr.h"
#include "text/text_state.h"

namespace vermilion {

// How long a save waits for its file to be read back: after that it ends as one that does not
// count, and a look at the file after a save that failed takes no longer either.
inline constexpr unsigned kReadBackLimitMs = 5000;

// The text of an open document, wherever it is kept.
class DocumentText {
public:
    virtual ~DocumentText() = default;
    // As it is now: UTF-8, every line ending an LF. Costs nothing, however long it is.
    virtual TextState state() const = 0;
    // Another number once the text comes from another reading of its file, and the old one again
    // when an Undo goes back behind that (text/text_history.h). Later ones are higher.
    virtual std::uint64_t epoch() const = 0;
    // The flag that says "edited". Setting it may tell DocumentFile::typed_while_saving().
    virtual bool modified() const = 0;
    virtual void set_modified(bool modified) = 0;
    // Whether another reading of the file would take the place of this text in the history, so that
    // no Undo comes back to it (TextHistory::joins_reading()).
    virtual bool joins_reading() const { return false; }
    // It is about to be saved as it is: what is typed next is a step of its own, so that an Undo
    // stops at what the file holds.
    virtual void part_steps() {}
};

// Main loop only. The page tells it of every change, Undo, load and merge; it tells the page what
// became of a save. What a save promises stands at EditorPage::save().
class DocumentFile {
public:
    using ReadBack = vermilion::ReadBack;

    struct Callbacks {
        std::function<void()> save_begun; // the writing begins
        // The save ended; runs last and may destroy this object. The error text when Failed.
        std::function<void(DocumentSaver::Outcome, const std::string&)> saved;
        // The flag is another one than before the save, which held it back.
        std::function<void(bool)> modified;
        std::function<void()> edited; // the text is in no file: it needs a recovery copy
        std::function<void()> read_back_late;
        std::function<void()> undone_after_merge; // the file is to be looked at
        // DocumentSaver::Callbacks::before_in_place.
        std::function<void(std::function<void()> go_on)> at_risk;
        // The document's format now; and an Undo or a Redo brought back a text that had this one.
        std::function<DocumentFormat()> format = {};
        std::function<void(const DocumentFormat&)> format_back = {};
    };

    // text is borrowed and must outlive this object. What it holds now is in no need of a save: a
    // new document's.
    DocumentFile(DocumentText& text, Callbacks callbacks);

    DocumentFile(const DocumentFile&) = delete;
    DocumentFile& operator=(const DocumentFile&) = delete;

    void save(const std::string& path, const TextFormat& format, bool overwrite_changes,
              bool anywhere);

    // Until the save has written the file; and until that is read back.
    bool writing() const { return saver_ != nullptr || checking_; }
    bool saving() const { return writing() || reading_back_; }
    ReadBack read_back() const { return read_back_; }

    // How a saved file is read back, on a worker thread.
    using SavedChecker =
        std::function<SavedCheck(const std::string&, const std::string&, const TextFormat&)>;
    void set_saved_checker(SavedChecker checker, unsigned limit_ms) {
        saved_checker_ = std::move(checker);
        read_back_limit_ms_ = limit_ms;
    }

    // A load of checked bytes begins; the format that they turned out to have; and its end, `whole`
    // when every byte could be shown. The baseline waits for the end: a load that fails leaves the
    // document without one.
    // `again` when it is the document's own file, whose old text stays in the history: what is
    // known of the file with that text is kept, for moved_in_history().
    void begin_load(const std::string& path, const ScanResult& scan, TextEncoding encoding,
                    bool again = false);
    void take_format(const EditorText& read);
    void loaded(bool whole);
    // An Undo or a Redo has run. Before a reload the file is another one than the text was made
    // from: it counts as changed again, so that a save asks; and behind the reload it does not any
    // more. A save counts for the text that it wrote and for the readings after it, not for a text
    // from before a reload: that one never had what the reload brought. Where it is not known what
    // a text was made from, a save asks.
    void moved_in_history() { look_behind_reload(); }
    // The document is about to take the format of a reload: the one that it has now goes with the
    // text that it has now.
    void keep_format();
    const TextFormat& loaded_format() const { return loading_format_; }
    bool loaded_mixed() const { return loaded_mixed_; }

    // The text changed.
    void text_changed() { edited_while_writing_ = edited_while_writing_ || writing(); }
    // The flag changed. True when it was typed while a save is under way, which is told at once;
    // any other change of the flag during a save is told at its end.
    bool typed_while_saving(bool modified);
    // An Undo has run.
    void undone();
    // The end of an Undo or a Redo: the text decides what the flag is, which is set and returned.
    bool settle_after_history();
    // Another format was chosen, so the next save has something to write.
    void format_changed();
    // The text came from a recovery copy.
    void restored();

    const FilePlace& place() const { return place_; }
    void note_mode(unsigned mode);
    void expect_place(FilePlace place) { place_ = std::move(place); }

    // The version of the file that a save may write over unasked: the one that the text is made
    // from, or a later one that the person was told of (Accepted).
    std::optional<Baseline> baseline() const;
    // The version for a recovery copy, which outlives every bar: what the text holds or the person
    // has agreed to lose. `undecided`: places of a merge are open, so that the text does not hold
    // all that the file has.
    std::optional<Baseline> baseline_for_copy(bool undecided) const;
    // The file is this version now: the bytes that are known, with other times; or other bytes, and
    // the person keeps their text all the same.
    void set_baseline_stamp(const FileStamp& stamp);
    void expect_version(const std::string& path, const FileVersion& version);

    // The text that the baseline is about, for a merge; null when there is none.
    const FileText& merge_base() const { return merge_base_; }
    // The file has this stamp and holds this. When that is the version that the text is known to be
    // made from, by its times or since it is the `same`, a merge can start from it; `file` is empty
    // where it cannot be merged.
    void know_base(const FileStamp& stamp, FileText file, bool same);
    // The text took the changes of the file, which is `theirs` with this stamp. Needs a baseline.
    void merged(const FileStamp& stamp, FileText theirs);

private:
    // What is known of the file.
    struct Known {
        Baseline baseline;
        FileText base;
    };

    void on_saved(DocumentSaver::Outcome outcome, const std::string& error);
    void check_file(const std::string& path, const std::string& written, const TextFormat& format,
                    bool overwrite_changes);
    void look_at_file(const std::string& path, const std::string& written, const TextFormat& format,
                      bool with_hash);
    void refuse(const std::string& path, const std::string& written);
    void begin_save(const std::string& path, const std::string& written, const TextFormat& format,
                    std::optional<Baseline> known);
    void read_file_back(const FileStamp& wrote);
    void on_read_back(const std::string& path, const SavedCheck& check);
    void on_late_read_back(const std::string& path, const SavedCheck& check);
    void take_read_back(const std::string& path, const SavedCheck& check);
    void end_read_back();
    void look_after_failure(DocumentSaver::Outcome outcome, const std::string& error);
    void end_failed(bool as_it_was, DocumentSaver::Outcome outcome, const std::string& error);
    void forget_read_back();
    void bar_ends();
    void end_save(DocumentSaver::Outcome outcome, const std::string& error);
    void set_merge_base(FileText file);
    void made_from(std::optional<Baseline> baseline);
    void look_behind_merge();
    bool look_behind_reload(); // whether the text is of another reading now
    void keep_epoch();
    void forget_epochs();
    void saved_for_epochs(std::optional<Baseline> baseline, FileText base);
    void now_of_epoch(std::uint64_t epoch);
    void settle_modified();

    DocumentText& text_;
    Callbacks callbacks_;
    gtkx::ObjectPtr<GFile> location_;      // of its file; null for a document without one
    std::unique_ptr<DocumentSaver> saver_; // set while the text is saved
    // The version of the file that the text is made from, and nothing else: as loaded, as merged,
    // or as this program wrote it. Dropped by begin_load(). A version with bytes that the text does
    // not hold never goes in here, whoever has seen it: that is what accepted_ is for. (They were
    // one until 0.10.0, and each way on that lost sight of the bar wrote over another program's
    // text unasked.)
    std::optional<Baseline> baseline_;
    // A later version, which a save writes over all the same: what the file held when a save was
    // read back, while the bar tells of it, or what the person chose to write over (Keep mine). It
    // is about the text of this moment: a load, a merge and an Undo behind either end it.
    struct Accepted {
        FileStamp stamp;
        bool by_person = false; // or else only told of, and as long as read_back_ says Differs
    };
    std::optional<Accepted> accepted_;
    // The text that `baseline_` is about, for a merge; null when there is none.
    FileText merge_base_;
    // What was known before the first merge since the last load or good save; and whether an
    // Undo has come since the last save wrote the file.
    std::optional<Known> before_merge_;
    // What is known with the text of another epoch than epoch_, which baseline_ is of. The text's
    // own is another one still while an Undo waits for the end of a save.
    struct Epoch {
        std::optional<Baseline> baseline; // none: nobody knows
        FileText base;
        std::optional<Known> before_merge;
        std::optional<FilePlace> place;       // none: as it is now
        std::optional<DocumentFormat> format; // the same
    };
    std::map<std::uint64_t, Epoch> epochs_;
    // What the last good save wrote, for the epochs from its own to the newest one then.
    std::optional<Epoch> saved_;
    std::uint64_t saved_oldest_ = 0;
    std::uint64_t saved_newest_ = 0;
    std::optional<DocumentFormat> leaving_format_; // keep_format()
    // The version that the last save was refused for: a Save Anyway is about that one.
    std::optional<Baseline> refused_;
    bool refused_unseen_ = false; // it could not be looked at, or the text was read again since
    std::uint64_t epoch_;
    std::uint64_t newest_;
    bool undone_since_written_ = false;
    bool undone_while_saving_ = false; // an Undo since the save under way took the text
    // While checked bytes load: the baseline they bring, set as baseline_ when the load ends well.
    std::optional<Baseline> loading_baseline_;
    TextFormat loading_format_; // and the format of the file then
    bool loaded_mixed_ = false;
    FilePlace place_; // place()
    // The save under way: the mark that keeps the recovery copies until it has ended well, the file
    // that it writes, and whether that is the document's own.
    std::shared_ptr<SaveUnderWay> under_way_;
    std::string written_;
    std::string written_path_;         // the name that it was given
    std::optional<Baseline> expected_; // what it may write over
    bool saving_own_ = false;
    // save() is reading the file's time, before it starts the saver or after a save that failed.
    bool checking_ = false;
    // The read back of a save: under way, its number (an answer with an older one is dropped), what
    // it found and its time limit.
    bool reading_back_ = false;
    unsigned read_number_ = 0;
    ReadBack read_back_ = ReadBack::None;
    SavedChecker saved_checker_ = check_saved_file;
    unsigned read_back_limit_ms_ = kReadBackLimitMs;
    GlibTimer read_back_timer_;
    // The text is in no file, as far as is known: a save went wrong and none has gone well since.
    bool in_no_file_ = false;
    // The text's modified flag at the start of the save, whose changes end_save() passes on; and
    // whether the text changed while the file was written.
    bool modified_before_save_ = false;
    bool edited_while_writing_ = false;
    // Another format was chosen since the save that wrote the file last (format_changed()).
    bool other_format_ = false;
    bool format_during_save_ = false; // chosen since the save under way took its text
    // The format of the latest save, which the file is compared in.
    TextFormat saved_format_;
    // The text of the save that is under way; and written out, which a worker thread does.
    TextState saving_state_;
    std::shared_ptr<const std::string> saving_text_;
    // The text that the file holds, or that a new document starts with: an Undo or a Redo
    // that comes to it makes the document unmodified. None while the file holds something else: a
    // recovered text, a save that went wrong, Keep mine, a merge, another format to save in.
    std::optional<TextState> file_text_;
    // The looks at a link and the reads of the file back; their answers never outlive this object.
    BackgroundScope checks_;
    gtkx::AsyncGuard<DocumentFile> guard_{this}; // last member: it goes first
};

} // namespace vermilion
