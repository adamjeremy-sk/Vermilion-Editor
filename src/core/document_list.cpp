// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implements DocumentList: untitled numbering, files, paths, formats, neighbour rule, order.

#include "core/document_list.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "core/translate.h"

namespace vermilion {

DocumentId DocumentList::add_untitled() {
    int number = 1;
    while (std::any_of(records_.begin(), records_.end(),
                       [number](const DocumentRecord& r) { return r.untitled_number == number; })) {
        ++number;
    }
    DocumentRecord record;
    record.id = next_id_++;
    record.title = fill(tr("Untitled {number}"), {{"number", std::to_string(number)}});
    record.untitled_number = number;
    records_.push_back(record);
    place_from(records_.size() - 1);
    active_ = record.id;
    return record.id;
}

DocumentId DocumentList::add_file(const std::string& path, const std::string& title,
                                  const TextFormat& format, bool mixed_line_endings) {
    const DocumentRecord* existing = find_by_path(path);
    if (existing) {
        active_ = existing->id;
        return existing->id;
    }
    DocumentRecord record;
    record.id = next_id_++;
    record.title = title;
    record.path = path;
    record.format = format;
    record.mixed_line_endings = mixed_line_endings;
    records_.push_back(record);
    place_from(records_.size() - 1);
    active_ = record.id;
    return record.id;
}

bool DocumentList::close(DocumentId id) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_.erase(records_.begin() + static_cast<std::ptrdiff_t>(*index));
    places_.erase(id);
    place_from(*index);
    ++closed_;
    if (active_ == id) {
        if (records_.empty()) {
            active_.reset();
        } else {
            active_ = records_[*index > 0 ? *index - 1 : 0].id;
        }
    }
    return true;
}

bool DocumentList::set_active(DocumentId id) {
    if (!index_of(id)) {
        return false;
    }
    active_ = id;
    return true;
}

bool DocumentList::set_modified(DocumentId id, bool modified) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].modified = modified;
    return true;
}

bool DocumentList::set_read_only(DocumentId id, bool read_only) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].read_only = read_only;
    return true;
}

bool DocumentList::set_deleted_on_disk(DocumentId id, bool deleted) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].deleted_on_disk = deleted;
    return true;
}

bool DocumentList::set_encoding_chosen(DocumentId id, bool chosen) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].encoding_chosen = chosen;
    return true;
}

bool DocumentList::set_path(DocumentId id, const std::string& path, const std::string& title) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    if (path.empty()) {
        return false;
    }
    const DocumentRecord* same_path = find_by_path(path);
    if (same_path && same_path->id != id) {
        return false;
    }
    DocumentRecord& record = records_[*index];
    record.path = path;
    record.target.clear();
    record.title = title;
    record.untitled_number = 0;
    return true;
}

void DocumentList::want_save(DocumentId id) {
    if (const std::optional<std::size_t> index = index_of(id)) {
        ++records_[*index].save_wishes;
    }
}

std::uint64_t DocumentList::save_wishes(DocumentId id) const {
    const DocumentRecord* record = find(id);
    return record != nullptr ? record->save_wishes : 0;
}

DocumentList::Hold DocumentList::hold(DocumentId id, HoldFor what) const {
    holds_->all.insert({id, what});
    return Hold(holds_.get(), [id, what, kept = std::weak_ptr<Holds>(holds_)](void*) {
        const std::shared_ptr<Holds> holds = kept.lock();
        if (!holds) {
            return;
        }
        holds->all.erase(holds->all.find({id, what}));
        const bool held =
            holds->count(id, HoldFor::Question) + holds->count(id, HoldFor::Work) != 0;
        if (!held && holds->released) {
            holds->released(id);
        }
    });
}

bool DocumentList::set_target(DocumentId id, const std::string& target) {
    const std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].target = target;
    return true;
}

std::vector<std::string> DocumentList::may_be_same(const std::string& target,
                                                   bool several_names) const {
    std::vector<std::string> paths;
    for (const DocumentRecord& record : records_) {
        const bool known = !record.target.empty() && !target.empty();
        if (!record.path.empty() && (several_names || !known || record.target == target)) {
            paths.push_back(record.path);
        }
    }
    return paths;
}

bool DocumentList::set_format(DocumentId id, const TextFormat& format, bool mixed_line_endings) {
    std::optional<std::size_t> index = index_of(id);
    if (!index) {
        return false;
    }
    records_[*index].format = format;
    records_[*index].mixed_line_endings = mixed_line_endings;
    return true;
}

bool DocumentList::move(DocumentId id, std::size_t index) {
    std::optional<std::size_t> from = index_of(id);
    if (!from) {
        return false;
    }
    DocumentRecord record = std::move(records_[*from]);
    records_.erase(records_.begin() + static_cast<std::ptrdiff_t>(*from));
    std::size_t to = std::min(index, records_.size());
    records_.insert(records_.begin() + static_cast<std::ptrdiff_t>(to), std::move(record));
    place_from(std::min(*from, to));
    return true;
}

const DocumentRecord* DocumentList::find(DocumentId id) const {
    std::optional<std::size_t> index = index_of(id);
    return index ? &records_[*index] : nullptr;
}

const DocumentRecord* DocumentList::find_by_path(const std::string& path) const {
    if (path.empty()) {
        return nullptr;
    }
    for (const DocumentRecord& record : records_) {
        if (record.path == path) {
            return &record;
        }
    }
    return nullptr;
}

std::optional<std::size_t> DocumentList::index_of(DocumentId id) const {
    const auto place = places_.find(id);
    return place == places_.end() ? std::nullopt : std::optional<std::size_t>(place->second);
}

void DocumentList::place_from(std::size_t from) {
    for (std::size_t i = from; i < records_.size(); ++i) {
        places_[records_[i].id] = i;
    }
}

std::size_t DocumentList::modified_count() const {
    return static_cast<std::size_t>(std::count_if(
        records_.begin(), records_.end(), [](const DocumentRecord& r) { return r.needs_save(); }));
}

std::vector<DocumentId> DocumentList::modified_ids() const {
    std::vector<DocumentId> ids;
    for (const DocumentRecord& record : records_) {
        if (record.needs_save()) {
            ids.push_back(record.id);
        }
    }
    return ids;
}

} // namespace vermilion
