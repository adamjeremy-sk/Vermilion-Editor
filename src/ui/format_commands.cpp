// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Encoding > Reopen as and Save as, and the Line Ending menu, applied to one document.

#include "ui/format_commands.h"

#include <glib/gstdio.h>

#include <optional>
#include <utility>

#include "core/open_messages.h"
#include "core/save_messages.h"
#include "core/text_scan.h"
#include "core/translate.h"
#include "ui/close_dialog.h"
#include "ui/editor_page.h"

namespace vermilion::ui {

FormatCommands::FormatCommands(GtkWindow* parent, DocumentList& list, DocumentTabs& tabs,
                               Callbacks callbacks)
    : parent_(parent), list_(list), tabs_(tabs), callbacks_(std::move(callbacks)) {}

void FormatCommands::reopen_as(DocumentId id, const std::string& encoding_id) {
    const DocumentRecord* record = list_.find(id);
    EditorPage* editor = tabs_.editor(id);
    if (record == nullptr || editor == nullptr || record->path.empty()) {
        return;
    }
    if (editor->busy()) {
        callbacks_.message(busy_message(record->title));
        return;
    }
    std::optional<TextFormat> format = format_with_encoding(record->format, encoding_id);
    if (!format) {
        return;
    }
    // The size from one look at the file, as File > Open takes it: a file that cannot be measured
    // now goes on, and the probe of the reopen reports it.
    GStatBuf info;
    const bool measured = g_stat(record->path.c_str(), &info) == 0;
    const std::uint64_t size = measured ? static_cast<std::uint64_t>(info.st_size) : 0;
    if (!measured || !over_large_file_limit(size, large_file_limit_)) {
        reopen_checked(id, *format);
        return;
    }
    const OpenQuestion question = large_file_question(record->title, size);
    put_question(id, question.message, question.detail, {tr("Reopen Anyway"), tr("Cancel")},
                 [this, id, chosen = *format](int button) {
                     if (button == 0) {
                         reopen_checked(id, chosen);
                     }
                 });
}

// The size is settled: a document with unsaved changes asks about them. The document takes the
// encoding only once its file has been read again (DocumentTabs::reopen).
void FormatCommands::reopen_checked(DocumentId id, const TextFormat& chosen) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr) {
        return;
    }
    auto reload = [this, id, encoding = chosen.encoding] {
        if (list_.find(id) != nullptr) {
            tabs_.reopen(id, encoding);
        }
    };
    if (!record->needs_save()) {
        reload();
        return;
    }
    OpenQuestion question = reopen_question(record->title, encoding_label(chosen));
    put_question(id, question.message, question.detail,
                 {tr("Save and Reopen"), tr("Discard Changes and Reopen"), tr("Cancel")},
                 [this, id, reload](int button) {
                     if (button == 0) {
                         callbacks_.save(id, [reload](bool saved) {
                             if (saved) {
                                 reload();
                             }
                         });
                     } else if (button == 1) {
                         reload();
                     }
                 });
}

void FormatCommands::may_reopen(DocumentId id, const ScanResult& scan,
                                std::function<void(bool)> go_on) {
    const DocumentRecord* record = list_.find(id);
    const EditorPage* editor = tabs_.editor(id); // borrowed
    if (record == nullptr || editor == nullptr) {
        return;
    }
    // The size was asked about before the file was read.
    const OpenWarning warning = reload_warning(scan, long_line_limit_, true, editor->wraps());
    if (warning == OpenWarning::None) {
        go_on(true);
        return;
    }
    const OpenQuestion question = open_question(record->title, warning, scan.longest_line);
    put_question(id, question.message, question.detail, {tr("Reopen Anyway"), tr("Cancel")},
                 [go_on = std::move(go_on)](int button) { go_on(button == 0); });
}

void FormatCommands::set_wrap(DocumentId id, bool wrap) {
    const DocumentRecord* record = list_.find(id);
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (record == nullptr || editor == nullptr) {
        return;
    }
    if (!wrap || editor->wraps() || editor->line_weight().wrapped <= long_line_limit_) {
        editor->set_wrap(wrap);
        callbacks_.changed();
        return;
    }
    const OpenQuestion question = wrap_question(record->title);
    put_question(id, question.message, question.detail, {tr("Wrap Anyway"), tr("Cancel")},
                 [this, id](int button) {
                     EditorPage* page = tabs_.editor(id); // borrowed
                     if (button == 0 && page != nullptr) {
                         page->set_wrap(true);
                     }
                     callbacks_.changed();
                 });
}

// The format is not in the text: marking the text as changed makes the next save write it, and Undo
// cannot take that away.
void FormatCommands::save_with_encoding(DocumentId id, const std::string& encoding_id) {
    const DocumentRecord* record = list_.find(id);
    EditorPage* editor = tabs_.editor(id);
    if (record == nullptr || editor == nullptr || record->read_only || editor->busy()) {
        return;
    }
    std::optional<TextFormat> format = format_with_encoding(record->format, encoding_id);
    if (!format) {
        return;
    }
    list_.set_format(id, *format, record->mixed_line_endings);
    editor->mark_modified();
    callbacks_.message(next_save_message(*format));
    callbacks_.changed();
}

void FormatCommands::set_line_ending(DocumentId id, const std::string& line_ending_id) {
    const DocumentRecord* record = list_.find(id);
    EditorPage* editor = tabs_.editor(id);
    std::optional<LineEnding> ending = line_ending_from_id(line_ending_id);
    if (record == nullptr || editor == nullptr || record->read_only || editor->busy() || !ending) {
        return;
    }
    TextFormat format = record->format;
    format.line_ending = *ending;
    list_.set_format(id, format, false);
    editor->mark_modified();
    callbacks_.message(next_save_message(format));
    callbacks_.changed();
}

// The text is held while the question about it is open.
void FormatCommands::put_question(DocumentId id, const std::string& message,
                                  const std::string& detail,
                                  const std::vector<std::string>& buttons,
                                  std::function<void(int)> on_answer) {
    const auto hold =
        std::make_shared<DocumentList::Hold>(list_.hold(id, DocumentList::HoldFor::Question));
    const auto answered = [hold, on_answer = std::move(on_answer)](int button) {
        hold->reset();
        on_answer(button);
    };
    if (asker_) {
        asker_(message, detail, buttons, answered);
        return;
    }
    ask(parent_, message, detail, buttons, answered);
}

} // namespace vermilion::ui
