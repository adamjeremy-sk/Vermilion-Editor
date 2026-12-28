// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The saves of a document: the check of the file before, the save, and the file read back.

#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>

#include "core/file_hash.h"
#include "core/file_place.h"
#include "core/save_messages.h"
#include "flow/document_file.h"
#include "flow/file_inspector.h"
#include "gtkx/string.h"

namespace vermilion {

// Where the name leads is looked up on a thread of its own, because a network share may never
// answer. It comes first: whatever another program writes until it has answered is seen by the
// check. The save is under way from here on: a window that goes while one of the looks waits for
// its disk must not take the recovery copies with it.
void DocumentFile::save(const std::string& path, const TextFormat& format, bool overwrite_changes,
                        bool anywhere) {
    under_way_ = std::make_shared<SaveUnderWay>();
    auto target = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(path.c_str()));
    // A recovered document has no location before its first save, but it knows whose text it is.
    saving_own_ = location_ ? g_file_equal(location_.get(), target.get()) != FALSE
                            : baseline_ && baseline_->path == path;
    text_.part_steps();
    saving_state_ = text_.state();
    modified_before_save_ = text_.modified();
    edited_while_writing_ = false;
    format_during_save_ = false;
    checking_ = true;
    undone_while_saving_ = false;
    struct Begun {
        Result<std::string> written;
        std::shared_ptr<const std::string> text;
    };
    checks_.run<Begun>(
        [path, state = saving_state_](const CancelCheck& /*cancelled*/) {
            return Begun{file_place(path), std::make_shared<const std::string>(state.all())};
        },
        [this, path, format, overwrite_changes, anywhere](const Begun& begun) {
            const Result<std::string>& written = begun.written;
            saving_text_ = begun.text;
            checking_ = false;
            if (!written) {
                end_save(DocumentSaver::Outcome::Failed, written.error().message);
                return;
            }
            if (saving_own_ && !anywhere && leads_elsewhere(place_, written.value())) {
                end_save(DocumentSaver::Outcome::LeadsElsewhere, written.value());
                return;
            }
            written_ = written.value();
            written_path_ = path;
            check_file(path, written.value(), format, overwrite_changes);
        },
        BackgroundPriority::Own);
}

// A page with a baseline checks the file: its time and size are read off the main loop and compared
// with the baseline, and the save ends with ChangedOnDisk and nothing written when they differ.
// A file that is gone is not a change (the save writes it again), and an unreadable file state
// is not a change either (the save then fails or succeeds on its own terms).
void DocumentFile::check_file(const std::string& path, const std::string& written,
                              const TextFormat& format, bool overwrite_changes) {
    // What is written over is what the question told of. When that version is not known, the file
    // has to be as the text knows it, or the question comes again.
    const bool unseen = std::exchange(refused_unseen_, false);
    std::optional<Baseline> known = overwrite_changes && !unseen ? std::move(refused_) : baseline();
    refused_.reset();
    if (!needs_baseline_check(known, path, false)) {
        begin_save(path, written, format, std::nullopt);
        return;
    }
    expected_ = std::move(known);
    look_at_file(path, written, format, false);
}

// Another program has changed the file, so nothing is written. The question that comes is about the
// file as it is now, whose bytes are looked at for that.
void DocumentFile::refuse(const std::string& path, const std::string& written) {
    checking_ = true;
    inspect_file(written, true,
                 [this, ticket = guard_.ticket(), path](const FileInspection& inspection) {
                     if (gtkx::AsyncGuard<DocumentFile>::take(ticket) == nullptr) {
                         return;
                     }
                     checking_ = false;
                     if (inspection.readable && inspection.disk.exists) {
                         refused_ = Baseline{path, stamp_of(version_of(inspection.disk),
                                                            inspection.hash, inspection.looked_us)};
                     }
                     refused_unseen_ = !refused_.has_value();
                     end_save(DocumentSaver::Outcome::ChangedOnDisk, std::string());
                 });
}

// First its times and size alone; its bytes when these cannot tell whether it is as it was.
void DocumentFile::look_at_file(const std::string& path, const std::string& written,
                                const TextFormat& format, bool with_hash) {
    checking_ = true;
    inspect_file(
        written, with_hash,
        [this, ticket = guard_.ticket(), path, written, format,
         with_hash](const FileInspection& inspection) {
            if (gtkx::AsyncGuard<DocumentFile>::take(ticket) == nullptr) {
                return;
            }
            checking_ = false;
            std::optional<Baseline> known = expected_;
            if (known && inspection.readable) {
                const FileMatch found = match(*known, inspection.disk);
                const bool can_tell = known->stamp.hash.has_value();
                const bool may_be_same =
                    found == FileMatch::Unsure || inspection.disk.size == known->stamp.size;
                if (found != FileMatch::Same && may_be_same && can_tell && !with_hash) {
                    look_at_file(path, written, format, true);
                    return;
                }
                if (found != FileMatch::Same &&
                    (!may_be_same || !can_tell || inspection.hash != known->stamp.hash)) {
                    refuse(path, written);
                    return;
                }
                if (inspection.disk.exists) { // what the last look before the writing expects
                    known->stamp.mtime_us = inspection.disk.mtime_us;
                    known->stamp.changed_us = inspection.disk.changed_us;
                    known->stamp.fresh = false;
                }
            }
            begin_save(path, written, format, std::move(known));
        });
}

// `written` is the file that `path` leads to. An untitled page gets its location once the save has
// ended well.
void DocumentFile::begin_save(const std::string& path, const std::string& written,
                              const TextFormat& format, std::optional<Baseline> known) {
    saved_format_ = format;
    DocumentSaver::Request request;
    request.text = saving_text_;
    request.written = written;
    request.format = format;
    request.baseline = std::move(known);
    request.mode = saving_own_ ? place_.mode : std::nullopt;
    request.under_way = under_way_;
    saver_ = std::make_unique<DocumentSaver>(
        std::move(request),
        DocumentSaver::Callbacks{callbacks_.at_risk, [this, path](DocumentSaver::Outcome outcome,
                                                                  const std::string& error) {
                                     if (outcome == DocumentSaver::Outcome::Saved) {
                                         location_ = gtkx::ObjectPtr<GFile>::adopt(
                                             g_file_new_for_path(path.c_str()));
                                     }
                                     on_saved(outcome, error);
                                 }});
    callbacks_.save_begun();
}

// Runs from the saver's own callback, which allows destroying the saver here.
void DocumentFile::on_saved(DocumentSaver::Outcome outcome, const std::string& error) {
    if (outcome == DocumentSaver::Outcome::Saved && !edited_while_writing_ &&
        !format_during_save_) {
        text_.set_modified(false); // while saving() is true
    }
    const FileStamp stamp = saver_->written();
    saver_.reset();
    if (outcome == DocumentSaver::Outcome::Failed || outcome == DocumentSaver::Outcome::Harmed) {
        look_after_failure(outcome, error);
        return;
    }
    if (outcome == DocumentSaver::Outcome::ChangedOnDisk) {
        refuse(written_path_, written_);
        return;
    }
    if (outcome != DocumentSaver::Outcome::Saved) {
        end_save(outcome, error);
        return;
    }
    made_from(std::nullopt);
    place_.target = written_;
    file_text_.reset();
    set_merge_base(FileText{});
    undone_since_written_ = undone_while_saving_; // what was written is the text before that Undo
    forget_read_back();
    read_file_back(stamp);
}

// A page without a baseline knows nothing of its file: one that has a file is taken for harmed. A
// save under another name that failed has left the page's own file as it was, and the look says so.
// What an earlier save left there still holds then, and so does the bar that tells of it.
void DocumentFile::look_after_failure(DocumentSaver::Outcome outcome, const std::string& error) {
    ++read_number_; // the answers still to come are of a save before this one
    if (!baseline_) {
        end_failed(!location_, outcome, error);
        return;
    }
    checking_ = true;
    read_back_timer_.start(read_back_limit_ms_, [this, outcome, error] {
        ++read_number_;
        end_failed(false, outcome, error);
    });
    checks_.run<SavedCheck>(
        [path = saving_own_ ? written_ : baseline_->path, saved = saving_text_,
         format = saved_format_, checker = saved_checker_](const CancelCheck& /*cancelled*/) {
            return checker(path, *saved, format);
        },
        [this, outcome, error, number = read_number_](const SavedCheck& check) {
            if (number != read_number_) {
                return;
            }
            read_back_timer_.stop();
            FileStamp& stamp = accepted_ ? accepted_->stamp : baseline_->stamp;
            const bool as_it_was =
                check.readable &&
                (stamp.hash.has_value()
                     ? stamp.hash == check.stamp.hash
                     : match(version_of(stamp), version_of(check.stamp)) == FileMatch::Same);
            // Only a save that has begun to write this file leaves a part of the text in it. A
            // shorter file than the text is another program's else.
            const bool half = saving_own_ && outcome == DocumentSaver::Outcome::Harmed;
            if (as_it_was) {
                stamp = check.stamp;
            } else if (check.readable && (check.same || half)) {
                made_from(Baseline{baseline_->path, check.stamp});
            }
            // A file that is whole after all is none that was harmed; of another file nothing is
            // known here.
            end_failed(as_it_was,
                       as_it_was && saving_own_ ? DocumentSaver::Outcome::Failed : outcome, error);
        },
        BackgroundPriority::Own);
}

// What the save left in the file is no version of its own: the next save writes over it unasked.
// Anything else there is another program's, or cannot be read: the page keeps what it knew of its
// file, and the next save asks.
void DocumentFile::end_failed(bool as_it_was, DocumentSaver::Outcome outcome,
                              const std::string& error) {
    if (!as_it_was) {
        bar_ends();
        if (saving_own_ && outcome == DocumentSaver::Outcome::Harmed) {
            read_back_ = ReadBack::Half;
        }
        file_text_.reset();
        set_merge_base(FileText{});
        in_no_file_ = true;
        checking_ = true; // still saving when the flag comes, so nobody hears of it twice
        text_.set_modified(true);
    }
    checking_ = false;
    end_save(outcome, error);
}

// The answers still to come are of a file or a text that is no longer the page's.
void DocumentFile::forget_read_back() {
    ++read_number_;
    bar_ends();
}

// What the person was only told of is known no more when nothing tells them any longer.
void DocumentFile::bar_ends() {
    read_back_ = ReadBack::None;
    if (accepted_ && !accepted_->by_person) {
        accepted_.reset();
    }
}

// The worker has a thread of its own because a network share may never
// answer; the scope drops the answer when the page goes. The text can have been edited since the
// save began: what is compared is what was written.
void DocumentFile::read_file_back(const FileStamp& wrote) {
    char* raw = location_ ? g_file_get_path(location_.get()) : nullptr;
    if (raw == nullptr) {
        in_no_file_ = false;
        file_text_ = saving_state_;
        before_merge_.reset();
        saved_for_epochs(std::nullopt, FileText{});
        end_save(DocumentSaver::Outcome::Saved, std::string());
        return;
    }
    const std::string path = gtkx::take_string(raw);
    if (before_merge_ && before_merge_->baseline.path != path) {
        before_merge_.reset(); // the file that was merged is as it was
    }
    const auto elsewhere = [&path](const Epoch& one) {
        return one.baseline && one.baseline->path != path; // and so is one that was read again
    };
    for (auto epoch = epochs_.begin(); epoch != epochs_.end();) {
        epoch = elsewhere(epoch->second) ? epochs_.erase(epoch) : std::next(epoch);
    }
    if (saved_ && elsewhere(*saved_)) {
        saved_.reset();
    }
    // Until it is read back, and when it cannot be: what was written. Without it the next save
    // wrote over whatever another program had put there meanwhile, unasked.
    made_from(Baseline{path, wrote});
    reading_back_ = true;
    other_format_ = format_during_save_;
    read_back_timer_.start(read_back_limit_ms_, [this] {
        read_back_ = ReadBack::Unreadable;
        end_read_back();
    });
    const std::shared_ptr<const std::string> saved = saving_text_;
    checks_.run<SavedCheck>(
        [written = written_, saved, format = saved_format_, checker = saved_checker_](
            const CancelCheck& /*cancelled*/) { return checker(written, *saved, format); },
        [this, path, saved, state = saving_state_, number = read_number_](SavedCheck check) {
            if (number != read_number_) {
                return;
            }
            if (check.readable && check.same) {
                file_text_ = other_format_ ? std::nullopt : std::optional<TextState>(state);
                set_merge_base(FileText{saved, saved_format_});
                before_merge_.reset();
                saved_for_epochs(Baseline{path, check.stamp}, merge_base_);
            }
            if (reading_back_) {
                on_read_back(path, check);
            } else {
                on_late_read_back(path, check);
            }
        },
        BackgroundPriority::Own);
}

// Of a file that holds something else the person is told, and a save writes over that and nothing
// later: when it changes again, another program did it, and the next save asks first. The text is
// still made from what was written (baseline_).
void DocumentFile::take_read_back(const std::string& path, const SavedCheck& check) {
    if (!check.readable) {
        read_back_ = ReadBack::Unreadable;
        return;
    }
    read_back_ = check.same ? ReadBack::Same : ReadBack::Differs;
    if (check.same) {
        made_from(Baseline{path, check.stamp});
    } else {
        accepted_ = Accepted{check.stamp, false};
    }
    note_mode(check.mode);
}

void DocumentFile::on_read_back(const std::string& path, const SavedCheck& check) {
    read_back_timer_.stop();
    take_read_back(path, check);
    end_read_back();
}

// Still saving when the flag that the saver took away comes back, or one that an edit set goes
// after its Undo, so nobody hears of it here.
void DocumentFile::end_read_back() {
    in_no_file_ = read_back_ != ReadBack::Same;
    if (in_no_file_) {
        text_.set_modified(true);
    } else {
        settle_modified();
    }
    reading_back_ = false;
    if (in_no_file_ && undone_since_written_) {
        look_behind_merge();
    }
    end_save(read_back_ == ReadBack::Same      ? DocumentSaver::Outcome::Saved
             : read_back_ == ReadBack::Differs ? DocumentSaver::Outcome::NotKept
                                               : DocumentSaver::Outcome::NotReadBack,
             std::string());
}

// The document has been edited since the save ended without an answer; when the file is right and
// the text is still what was saved, it is saved now. While another save is under way the answer
// waits for nothing: that save has its own, and if it fails the document stays edited.
void DocumentFile::on_late_read_back(const std::string& path, const SavedCheck& check) {
    if (saving()) {
        return;
    }
    take_read_back(path, check);
    if (read_back_ == ReadBack::Same) {
        in_no_file_ = false;
        settle_modified();
    } else if (undone_since_written_) {
        look_behind_merge();
    }
    if (callbacks_.read_back_late) {
        callbacks_.read_back_late();
    }
}

// The page's callback runs last, because it may destroy the page.
void DocumentFile::end_save(DocumentSaver::Outcome outcome, const std::string& error) {
    under_way_.reset();
    saving_text_.reset();
    saving_state_ = {};
    const bool written = outcome == DocumentSaver::Outcome::Saved ||
                         outcome == DocumentSaver::Outcome::NotKept ||
                         outcome == DocumentSaver::Outcome::NotReadBack;
    if (undone_while_saving_ && !written) {
        look_behind_merge(); // an Undo during the save, which could not look then
    }
    if (look_behind_reload() && undone_while_saving_) {
        look_behind_merge(); // several Undos may have gone behind both
    }
    if (!in_no_file_) {
        settle_modified(); // edited during the save, and taken back
    }
    const bool modified = text_.modified();
    if (modified != modified_before_save_) {
        callbacks_.modified(modified);
    }
    if (in_no_file_) {
        callbacks_.edited(); // the text needs a recovery copy
    }
    std::function<void(DocumentSaver::Outcome, const std::string&)> saved = callbacks_.saved;
    saved(outcome, error);
}

} // namespace vermilion
