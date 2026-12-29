// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The start-up question about recovery copies: the walk through them and what each answer does.

#include "flow/recovery_prompt.h"

#include <algorithm>
#include <cstdint>
#include <utility>

#include "core/diff_disk.h"
#include "core/diff_recovered.h"
#include "core/log.h"
#include "core/recovery_answers.h"
#include "core/recovery_offer.h"
#include "core/recovery_question.h"
#include "core/translate.h"
#include "flow/recovery_encrypted.h"
#include "flow/recovery_io.h"

namespace vermilion {

struct RecoveryPrompt::Core : std::enable_shared_from_this<Core> {
    Core(RecoveryStore store, Host host)
        : store(std::move(store)), host(std::move(host)), offer({}) {}

    void start() {
        if (started) {
            return;
        }
        started = true;
        offer = RecoveryOffer(scan_recovery(store));
        next();
    }

    bool finished() const { return finished_; }

    // The copy to ask about now, or the end of the walk. A valid copy that belongs to a local
    // file is shown with the file's time, read off the main loop; every other copy is shown at
    // once with no time.
    void next() {
        // Another editor may have asked about a copy too, and got its answer.
        while (!offer.finished() && !store.exists(offer.current()->id)) {
            offer.answered();
        }
        if (offer.finished()) {
            finish();
            return;
        }
        RecoveryItem item = *offer.current();
        if (!item.damaged) {
            std::optional<std::string> path = recovery_path(item.header);
            if (path.has_value()) {
                std::weak_ptr<Core> weak = weak_from_this();
                std::string file = std::move(*path);
                query_file_version(
                    std::move(file),
                    [weak, item = std::move(item)](std::optional<FileVersion> version) mutable {
                        std::shared_ptr<Core> self = weak.lock();
                        if (!self) {
                            return;
                        }
                        self->show(std::move(item), std::move(version));
                    });
                return;
            }
        }
        show(std::move(item), std::nullopt);
    }

    // Asks the question about one copy and carries out the answer when it comes.
    void show(RecoveryItem item, std::optional<FileVersion> version) {
        RecoveryQuestion question = recovery_question(item, offer.number(), offer.total(), version);
        std::vector<RecoveryAnswer> answers =
            recovery_answers(item, offer.can_recover_all(), recovery_can_compare(item, version));
        std::vector<std::string> labels;
        labels.reserve(answers.size());
        for (RecoveryAnswer answer : answers) {
            labels.emplace_back(recovery_answer_label(answer));
        }
        std::weak_ptr<Core> weak = weak_from_this();
        host.ask(question.message, question.detail, labels,
                 [weak, item = std::move(item), version = std::move(version),
                  answers = std::move(answers)](int index) mutable {
                     std::shared_ptr<Core> self = weak.lock();
                     if (!self) {
                         return;
                     }
                     self->answered(std::move(item), version, self->answer_at(answers, index));
                 });
    }

    // The answer to the question about one copy, carried out.
    void answered(RecoveryItem item, std::optional<FileVersion> version, RecoveryAnswer answer) {
        switch (answer) {
        case RecoveryAnswer::Recover:
            recover(std::move(item));
            break;
        case RecoveryAnswer::Compare:
            compare(std::move(item));
            break;
        case RecoveryAnswer::Discard:
            confirm_discard(std::move(item), std::move(version));
            break;
        case RecoveryAnswer::RecoverAll:
            recover_all();
            break;
        case RecoveryAnswer::DecideLater:
            keep(item.id);
            next();
            break;
        }
    }

    // The second question, asked after Discard and before a file is deleted.
    void confirm_discard(RecoveryItem item, std::optional<FileVersion> version) {
        RecoveryQuestion question = recovery_discard_question(item);
        std::weak_ptr<Core> weak = weak_from_this();
        host.ask(question.message, question.detail, {tr("Delete"), tr("Cancel")},
                 [weak, item = std::move(item), version = std::move(version)](int index) mutable {
                     std::shared_ptr<Core> self = weak.lock();
                     if (!self) {
                         return;
                     }
                     self->discard_answered(std::move(item), version, index);
                 });
    }

    // The answer to the delete question: Delete removes the copy, Cancel asks the first question
    // again.
    void discard_answered(RecoveryItem item, std::optional<FileVersion> version, int index) {
        if (index != 0) {
            show(std::move(item), version);
            return;
        }
        Status removed = store.remove(item.id);
        if (removed.is_ok()) {
            offer.answered();
        } else {
            logging::warning("recovery: cannot delete the copy " + item.id + ": " +
                             removed.error().message);
            keep(item.id);
        }
        next();
    }

    // Reads the copy with this id on a worker thread, and where its file lies (look): a copy of a
    // file inside an encrypted project is then left for Madder IDE (leave_for_ide()).
    void read(const std::string& id, std::function<void(CopyRead)> done) {
        read_recovery_copy(store, id, std::move(done), look);
    }

    // Reads the copy and, when it is whole, makes it a document.
    void recover(RecoveryItem item) {
        std::string id = item.id;
        std::weak_ptr<Core> weak = weak_from_this();
        read(id, [weak, item = std::move(item)](CopyRead read) mutable {
            std::shared_ptr<Core> self = weak.lock();
            if (!self) {
                return;
            }
            self->read_done(std::move(item), std::move(read));
        });
    }

    // The result of reading a copy for Recover: a whole copy becomes a document, a bad one is
    // shown again as damaged.
    void read_done(RecoveryItem item, CopyRead read) {
        if (gone(item.id)) {
            return;
        }
        if (!read.copy.has_value()) {
            show_unreadable(std::move(item), std::move(read.problem));
            return;
        }
        if (leave_for_ide(read, host.message)) {
            recovered(item.id, false);
            return;
        }
        look_for_tab(std::move(read), [this, item](RecoveryCopy copy, bool open_already) {
            recovered(item.id, open(item, std::move(copy), open_already));
        });
    }

    // Tells whether a tab has the file of a whole copy already, under whatever name. `go_on` does
    // not run once this object is gone, which has what asks.
    void look_for_tab(CopyRead read,
                      const std::function<void(RecoveryCopy copy, bool open_already)>& go_on) {
        const auto copy = std::make_shared<RecoveryCopy>(std::move(*read.copy));
        const std::string path = recovery_path(copy->header).value_or(std::string());
        const auto done = [weak = weak_from_this(), go_on,
                           copy](const std::optional<std::string>& same) {
            const std::shared_ptr<Core> self = weak.lock(); // it stays until this has ended
            if (!self) {
                return;
            }
            go_on(std::move(*copy), same.has_value());
        };
        if (!same_file.ask(path, read.file, host.may_be_same, SameFile::kLimitMs, done)) {
            done(std::nullopt);
        }
    }

    // What Recover made of the copy with this id: a document that has it now, or it is kept.
    void recovered(const std::string& id, bool adopted) {
        if (adopted) {
            offer.answered();
        } else if (gone(id)) {
            return;
        } else {
            keep(id);
        }
        next();
    }

    // Another editor has taken the copy over, or deleted it, since the question came up: says so
    // and goes on. False while it is there.
    bool gone(const std::string& id) {
        if (store.exists(id)) {
            return false;
        }
        host.message(tr("That recovery copy is gone: another window has recovered or deleted it."));
        offer.answered();
        next();
        return true;
    }

    // The copy stays on the disk for the next start.
    void keep(const std::string& id) {
        kept.push_back(id);
        offer.decide_later();
    }

    // A copy that could not be read for Recover or Compare is asked about again as damaged.
    void show_unreadable(RecoveryItem item, std::string problem) {
        logging::warning("recovery: cannot read the copy " + item.id + ": " + problem);
        item.damaged = true;
        item.problem = std::move(problem);
        show(std::move(item), std::nullopt);
    }

    // Reads the copy and, when it is whole, shows it against its file in the diff window.
    void compare(RecoveryItem item) {
        std::string id = item.id;
        std::weak_ptr<Core> weak = weak_from_this();
        read(id, [weak, item = std::move(item)](CopyRead read) mutable {
            std::shared_ptr<Core> self = weak.lock();
            if (!self) {
                return;
            }
            self->compare_read(std::move(item), std::move(read));
        });
    }

    // The result of reading a copy for Compare: a bad copy is shown again as damaged; a whole one
    // goes to the diff window, and the question returns when the window closes. The offer stays
    // on this copy meanwhile.
    void compare_read(RecoveryItem item, CopyRead read) {
        if (gone(item.id)) {
            return;
        }
        if (!read.copy.has_value()) {
            show_unreadable(std::move(item), std::move(read.problem));
            return;
        }
        if (leave_for_ide(read, host.message)) {
            keep(item.id);
            next();
            return;
        }
        RecoveryHeader header = read.copy->header;
        std::string path = recovery_path(header).value_or(std::string());
        std::string name = recovery_name(header);
        auto text = std::make_shared<const std::string>(std::move(read.copy->text));
        Comparison comparison;
        comparison.left_label = disk_label(name);
        comparison.right_label = recovered_label(name);
        comparison.sides = [path = std::move(path), header = std::move(header),
                            text](std::uint64_t long_line_limit) {
            return recovered_request(path, header, *text, long_line_limit);
        };
        std::weak_ptr<Core> weak = weak_from_this();
        comparison.closed = [weak]() {
            std::shared_ptr<Core> self = weak.lock();
            if (!self) {
                return;
            }
            self->next();
        };
        host.compare(std::move(comparison));
    }

    // Recover All: every remaining valid copy is recovered in order, with no further question.
    void recover_all() {
        for (const std::string& id : offer.damaged_ids()) {
            kept.push_back(id);
        }
        queue = offer.take_valid();
        queue_next = 0;
        recover_next();
    }

    // The next copy of Recover All, or the end of the walk when the queue is used up.
    void recover_next() {
        if (queue_next >= queue.size()) {
            finish();
            return;
        }
        RecoveryItem item = queue[queue_next];
        std::string id = item.id;
        std::weak_ptr<Core> weak = weak_from_this();
        read(id, [weak, item = std::move(item)](CopyRead read) mutable {
            std::shared_ptr<Core> self = weak.lock();
            if (!self) {
                return;
            }
            if (!read.copy.has_value()) {
                logging::warning("recovery: cannot read the copy " + item.id + ": " + read.problem);
                self->kept.push_back(item.id);
            } else if (leave_for_ide(read, self->host.message)) {
                self->kept.push_back(item.id);
            } else {
                Core* core = self.get(); // borrowed: look_for_tab() is its own
                core->look_for_tab(std::move(read),
                                   [core, item](RecoveryCopy copy, bool open_already) {
                                       if (!core->open(item, std::move(copy), open_already)) {
                                           core->kept.push_back(item.id);
                                       }
                                       ++core->queue_next;
                                       core->recover_next();
                                   });
                return;
            }
            ++self->queue_next;
            self->recover_next();
        });
    }

    // Makes a document from a whole copy and gives it the copy's id. True when the copy was taken
    // over, so it is dealt with; false when it was not, so it stays on disk and counts as kept.
    bool open(const RecoveryItem& item, RecoveryCopy copy, bool open_already) {
        const std::string id = host.claim ? host.claim(item.id) : item.id;
        if (id.empty()) {
            return false; // another editor has it since
        }
        if (!blank_closed) {
            blank_closed = true;
            host.close_blank();
        }
        std::optional<std::string> path = recovery_path(copy.header);
        bool had_path = path.has_value();
        Document document;
        document.path = std::move(path);
        document.format = copy.header.format;
        document.mixed_line_endings = copy.header.mixed_line_endings;
        document.file_version = copy.header.file_version;
        document.place = recovery_place(copy.header);
        document.open_already = open_already;
        document.text = std::move(copy.text);
        Added added = host.add_document(std::move(document));
        bool adopted = host.adopt(added.id, id, copy.header.file_version);
        if (had_path && !added.has_path) {
            host.message(recovered_untitled_message(copy.header));
        }
        return adopted;
    }

    // The end of the walk: the closing message, when any copy was kept, then Host::ended.
    void finish() {
        finished_ = true;
        // Of the copies kept, those that another editor has not taken since.
        const auto left = std::count_if(kept.begin(), kept.end(),
                                        [this](const std::string& id) { return store.exists(id); });
        std::string message = recovery_kept_message(static_cast<std::size_t>(left));
        if (!message.empty()) {
            host.message(message);
        }
        if (host.ended) {
            host.ended();
        }
    }

    // The answer of the button at this index; an index outside the list is Decide Later.
    static RecoveryAnswer answer_at(const std::vector<RecoveryAnswer>& answers, int index) {
        if (index < 0 || static_cast<std::size_t>(index) >= answers.size()) {
            return RecoveryAnswer::DecideLater;
        }
        return answers[static_cast<std::size_t>(index)];
    }

    RecoveryStore store;
    Host host;
    RecoveryOffer offer;
    bool started = false;
    bool finished_ = false;
    bool blank_closed = false;
    std::vector<std::string> kept; // the ids of the copies that nobody dealt with
    std::vector<RecoveryItem> queue;
    std::size_t queue_next = 0;
    PlaceLook look = place_of_file;
    SameFile same_file; // last member: no answer after this object
};

RecoveryPrompt::RecoveryPrompt(RecoveryStore store, Host host)
    : core_(std::make_shared<Core>(std::move(store), std::move(host))) {}

RecoveryPrompt::~RecoveryPrompt() = default;

void RecoveryPrompt::start() {
    core_->start();
}

bool RecoveryPrompt::finished() const {
    return core_->finished();
}

void RecoveryPrompt::set_place_look(PlaceLook look) {
    core_->look = std::move(look);
}

} // namespace vermilion
