// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The main window's part of the start-up question about recovery copies: the prompt's Host, and
// its Compare shown in the diff window; the walk and its rules are in recovery_prompt.cpp.

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/diff_job.h"
#include "core/editor_program.h"
#include "core/recovery_store.h"
#include "core/save_watch.h"
#include "ui/close_dialog.h"
#include "ui/main_window.h"

namespace vermilion::ui {

void MainWindow::offer_recovery() {
    if (prompt_) {
        return;
    }
    RecoveryPrompt::Host host;
    host.ask = [this](const std::string& message, const std::string& detail,
                      const std::vector<std::string>& buttons, std::function<void(int)> on_answer) {
        ask(window_, message, detail, buttons, std::move(on_answer));
    };
    host.close_blank = [this] { session_.close_blank(); };
    host.may_be_same = [this](const PathLook& look) {
        return list_.may_be_same(look.target, look.several_names);
    };
    host.add_document = [this](RecoveryPrompt::Document document) {
        return add_recovered_document(std::move(document));
    };
    host.claim = [this](const std::string& recovery_id) { return recovery_.claim(recovery_id); };
    host.adopt = [this](DocumentId id, const std::string& recovery_id,
                        std::optional<FileVersion> file_version) {
        return recovery_.adopt(id, recovery_id, file_version);
    };
    // Lasting: the tabs of the last quit open right after it, and say so.
    host.message = [this](const std::string& message) { status_.show_message(message, true); };
    host.compare = [this](RecoveryPrompt::Comparison comparison) {
        compare_recovered(std::move(comparison));
    };
    host.ended = [this] { session_.recovery_ended(); };
    prompt_ = std::make_unique<RecoveryPrompt>(
        RecoveryStore(default_recovery_root(), program().group), std::move(host));
    prompt_->start();
}

RecoveryPrompt::Added MainWindow::add_recovered_document(RecoveryPrompt::Document document) {
    DocumentTabs::Recovered recovered;
    recovered.path = std::move(document.path);
    recovered.format = document.format;
    recovered.mixed_line_endings = document.mixed_line_endings;
    recovered.file_version = document.file_version;
    recovered.place = std::move(document.place);
    recovered.open_already = document.open_already;
    recovered.text = std::move(document.text);
    DocumentId id = tabs_.add_recovered(std::move(recovered));
    const DocumentRecord* record = list_.find(id); // borrowed
    return RecoveryPrompt::Added{id, record != nullptr && !record->path.empty()};
}

// Every comparison (the first and each Refresh) asks for both sides with the long-line limit that
// Settings has then. The diff window is transient for this window and destroyed with it, so the
// launcher lets go of the request, and drops the return, before this object is gone.
void MainWindow::compare_recovered(RecoveryPrompt::Comparison comparison) {
    DiffLauncher::Request request;
    request.parent = window_;
    request.left_label = std::move(comparison.left_label);
    request.right_label = std::move(comparison.right_label);
    request.take = [this, sides = std::move(comparison.sides)]() -> std::optional<DiffRequest> {
        if (!sides) {
            return std::nullopt;
        }
        return sides(long_line_limit_);
    };
    request.closed = std::move(comparison.closed);
    diff_.compare(std::move(request));
}

void MainWindow::write_last_copies() {
    constexpr std::chrono::milliseconds kLongest(2000);
    recovery_.write_now(kLongest);
    end_saves(kLongest);
}

} // namespace vermilion::ui
