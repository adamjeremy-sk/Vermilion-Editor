// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Open documents in tab order: titles, paths, formats, flags, the active one, untitled numbers.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/text_format.h"

namespace vermilion {

using DocumentId = std::uint64_t;

struct DocumentRecord {
    DocumentId id = 0;
    std::string title;
    int untitled_number = 0; // 1, 2, ... for an untitled document; 0 for a file
    bool modified = false;
    std::string path;  // empty for an untitled document; as the file system names it (not UTF-8)
    TextFormat format; // an untitled document is UTF-8 without a byte-order mark, LF
    bool mixed_line_endings = false; // the file had more than one kind of line ending
    bool read_only = false; // some bytes could not be read as text; the document is never saved
    // The file was found missing (deleted or moved) while its tab was open; the tab keeps the text.
    bool deleted_on_disk = false;
    // The user picked the encoding with Encoding > Reopen as; a reload from disk keeps it instead
    // of detecting the encoding again.
    bool encoding_chosen = false;

    // Where the path led when the file was read last (ScanResult::target); empty when that is not
    // known. Only may_be_same() asks for it.
    std::string target;

    std::uint64_t save_wishes = 0; // DocumentList::want_save(), counted

    // True when closing must ask: the text has unsaved changes, or its file is gone.
    bool needs_save() const { return modified || deleted_on_disk; }
};

// Bookkeeping for the editor's document tabs; the UI keeps one tab per record, in the same order.
// Ids are never reused.
class DocumentList {
public:
    // Appends "Untitled N" with the lowest N no open document uses, and makes it active.
    DocumentId add_untitled();

    // Appends a document for the file at path (absolute), titled title, and makes it active. If a
    // document with this path is open, nothing is added: that one becomes active and its id is
    // returned.
    DocumentId add_file(const std::string& path, const std::string& title, const TextFormat& format,
                        bool mixed_line_endings);

    // Removes the document. If it was active, the neighbour to its left becomes active, or the
    // one to its right when it was the first; when no document is left, none is active.
    bool close(DocumentId id);

    bool set_active(DocumentId id);

    bool set_modified(DocumentId id, bool modified);

    bool set_read_only(DocumentId id, bool read_only);

    // Marks the document's file as gone or back. False for an unknown id.
    bool set_deleted_on_disk(DocumentId id, bool deleted);

    // Marks the document's encoding as chosen by the user (or not). False for an unknown id.
    bool set_encoding_chosen(DocumentId id, bool chosen);

    // After Save As: the document now lives at path (absolute) under title, and is no longer
    // untitled (its number is free again). False for an unknown id, an empty path, or a path that
    // another open document has.
    bool set_path(DocumentId id, const std::string& path, const std::string& title);

    // The format the next save writes, and whether the text still has mixed line endings (false
    // once a line ending is chosen or a save has written one ending on every line).
    bool set_format(DocumentId id, const TextFormat& format, bool mixed_line_endings);

    // Moves the document to position index (past the end means last), as after a tab drag.
    bool move(DocumentId id, std::size_t index);

    std::optional<DocumentId> active() const { return active_; }

    const DocumentRecord* find(DocumentId id) const;

    // The open document with this path, or nullptr; an empty path finds nothing.
    const DocumentRecord* find_by_path(const std::string& path) const;

    bool set_target(DocumentId id, const std::string& target);

    // The paths of the open documents that may be the file at `target` (file_place()), by another
    // name: only the disk can tell for certain (same_file_among() in core/open_arguments.h).
    // `several_names`: the file has more than one, so it may be any of them.
    std::vector<std::string> may_be_same(const std::string& target, bool several_names) const;

    // A question about the document's text is open (Question), or what the person has asked for
    // that text is being done: a name for it is looked at, it is written (Work). Until the hold
    // goes (with its last copy), nothing may put another text in the place of this one, or the
    // answer is about a text that the person has not seen. Everything that replaces a text looks
    // at held() right before it does (DocumentEvents, a merge), and begins again after
    // set_released()'s function has run: that is told each time when the last hold of a document
    // has gone, at once, so it only makes a note. It may outlive this object.
    //
    // Another wish for the document, such as a close, is dropped while somebody is asked: the
    // question is in front of the person, and the wish can only be one from before it. While work
    // is under way the wish waits for its end.
    using Hold = std::shared_ptr<void>;
    enum class HoldFor { Question, Work };
    [[nodiscard]] Hold hold(DocumentId id, HoldFor what) const;
    bool held(DocumentId id) const { return asked(id) || worked_on(id); }
    bool asked(DocumentId id) const { return holds_->count(id, HoldFor::Question) != 0; }
    bool worked_on(DocumentId id) const { return holds_->count(id, HoldFor::Work) != 0; }
    // The person wants this text saved. The last word counts: a wish for another text in its place,
    // from before that, is over (save_wishes() is another number then).
    void want_save(DocumentId id);
    std::uint64_t save_wishes(DocumentId id) const;
    void set_released(std::function<void(DocumentId)> released) {
        holds_->released = std::move(released);
    }

    std::optional<std::size_t> index_of(DocumentId id) const;

    // How many documents have been closed so far: what is kept beside the list by id needs to be
    // looked through for closed ones only when this has grown.
    std::uint64_t closed() const { return closed_; }

    const std::vector<DocumentRecord>& records() const { return records_; }

    bool empty() const { return records_.empty(); }

    // How many documents closing must ask about: unsaved changes, or a file gone from disk (the
    // records for which needs_save() holds).
    std::size_t modified_count() const;

    // Those documents, in tab order.
    std::vector<DocumentId> modified_ids() const;

private:
    // Notes the places of the records from `from` on.
    void place_from(std::size_t from);

    struct Holds {
        std::multiset<std::pair<DocumentId, HoldFor>> all;
        std::size_t count(DocumentId id, HoldFor what) const { return all.count({id, what}); }
        std::function<void(DocumentId)> released;
    };
    std::shared_ptr<Holds> holds_ = std::make_shared<Holds>();
    std::vector<DocumentRecord> records_;
    // Where each record is: with thousands of tabs, a search for each question about one of them
    // took most of the time of opening them.
    std::unordered_map<DocumentId, std::size_t> places_;
    std::uint64_t closed_ = 0;
    std::optional<DocumentId> active_;
    DocumentId next_id_ = 1;
};

} // namespace vermilion
