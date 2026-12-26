// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// MainWindow and words: Tools > Statistics, the word count in the status bar (LB-47), and the list
// that finishes a word (LB-74).

#include "core/editor_settings.h"
#include "ui/editor_page.h"
#include "ui/main_window.h"

namespace vermilion::ui {

void MainWindow::start_words() {
    counts_ = std::make_unique<TextCounts>([this] { show_counts(); });
    completion_ = std::make_unique<WordCompletion>([this] {
        std::vector<WordCompletion::Source> sources;
        for (const DocumentRecord& record : list_.records()) {
            EditorPage* page = tabs_.editor(record.id); // borrowed
            if (page != nullptr && !page->loading()) {
                sources.push_back(WordCompletion::Source{record.id, page->edits(),
                                                         GTK_TEXT_BUFFER(page->buffer())});
            }
        }
        return sources;
    });
    apply_words(load_settings(settings_));
}

void MainWindow::apply_words(const EditorSettings& settings) {
    word_count_ = settings.show_word_count;
    completion_->set_while_typing(settings.suggest_words);
    show_counts();
}

// Called with every change of the state, also while the window goes.
void MainWindow::follow_words() {
    EditorPage* editor = tabs_.active_editor(); // borrowed
    if (counts_) {
        counts_->follow(editor != nullptr ? GTK_TEXT_BUFFER(editor->buffer()) : nullptr);
    }
    if (completion_ && editor != nullptr) {
        completion_->add_to(GTK_SOURCE_VIEW(editor->view()));
    }
}

void MainWindow::show_counts() {
    if (!counts_) {
        return;
    }
    const bool window = statistics_ != nullptr && statistics_->is_open();
    counts_->set_wanted(word_count_ || window);
    const DocumentRecord* record = list_.active() ? list_.find(*list_.active()) : nullptr;
    status_.show_counts(word_count_ && record != nullptr ? counts_->document() : std::nullopt,
                        counts_->selection());
    if (window) {
        statistics_->show(record != nullptr ? record->title : std::string(), counts_->document(),
                          counts_->selection());
    }
}

void MainWindow::show_statistics() {
    if (!statistics_) {
        statistics_ = std::make_unique<StatisticsWindow>(window_, [this] {
            show_counts();
            focus_active_view();
        });
        statistics_destroy_ =
            gtkx::connect<void(GtkWidget*)>(GTK_WIDGET(statistics_->window()), "destroy",
                                            [this](GtkWidget*) { statistics_.reset(); });
    }
    statistics_->open();
    show_counts();
}

} // namespace vermilion::ui
