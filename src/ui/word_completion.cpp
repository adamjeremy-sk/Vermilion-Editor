// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WordCompletion, and what each view's list has to follow.

#include "ui/word_completion.h"

#include <algorithm>
#include <utility>

#include "ui/code_view.h"
#include "ui/glib_timer.h"
#include "ui/gtkx/string.h"
#include "ui/word_list.h"

namespace vermilion::ui {

// The list of one view. It is about a word from the moment it was asked for, or its first letter
// was typed, until the word ends or the cursor leaves it: open, or without anything to show yet.
class WordCompletion::Follower {
public:
    Follower(WordCompletion& owner, GtkTextView* view)
        : owner_(owner), view_(view),
          list_(view, [this](const std::string& word) { take(word); }, [this] { leave(); }) {
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
        inserted_ = gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, gchar*, gint)>(
            buffer, "insert-text", [this](GtkTextBuffer*, GtkTextIter*, gchar* text, gint size) {
                typed(g_utf8_strlen(text, size) == 1);
            });
        deleted_ = gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
            buffer, "delete-range",
            [this](GtkTextBuffer*, GtkTextIter*, GtkTextIter*) { deleted(); });
        moved_ = gtkx::connect<void(GObject*, GParamSpec*)>(
            buffer, "notify::cursor-position", [this](GObject*, GParamSpec*) { cursor_moved(); });
        CodeView::of(GTK_WIDGET(view_)).set_completion([this] { ask(); });
    }

    ~Follower() {
        CodeView& code = CodeView::of(GTK_WIDGET(view_));
        code.set_completion(nullptr);
        code.set_going(nullptr);
    }

    Follower(const Follower&) = delete;
    Follower& operator=(const Follower&) = delete;

private:
    // Ctrl+Space.
    void ask() {
        leave();
        asked_for_ = true;
        begin();
    }

    void begin() {
        const std::string begun = word();
        if (begun.empty()) {
            leave();
            return;
        }
        about_a_word_ = true;
        start_ = gtk_text_iter_get_offset(&word_start_);
        waiting_ = true;
        // The word may have grown while the others were collected.
        // This object may be gone by then, with its view.
        owner_.find(begun, [this, number = ++number_, here = std::weak_ptr<const bool>(here_)](
                               const std::vector<std::string>& /*words*/) {
            if (!here.expired() && number == number_ && about_a_word_) {
                waiting_ = false;
                refresh();
            }
        });
    }

    void refresh() {
        const std::string begun = word();
        if (begun.empty() || gtk_text_iter_get_offset(&word_start_) != start_) {
            leave();
            return;
        }
        const auto letters = static_cast<int>(g_utf8_strlen(begun.c_str(), -1));
        if (!waiting_) {
            list_.show(asked_for_ || letters >= kLettersTyped ? owner_.narrowed(begun)
                                                              : std::vector<std::string>(),
                       letters, word_start_);
        }
    }

    // What of a word stands before the cursor, when it is to be finished there; sets word_start_.
    std::string word() {
        if (gtk_text_view_get_editable(view_) == FALSE) {
            return {};
        }
        GtkTextIter cursor;
        return begun_word(gtk_text_view_get_buffer(view_), &word_start_, &cursor);
    }

    void typed(bool one_character) {
        later_.stop();
        // Replace writes into the text too, with the focus in its window.
        const bool elsewhere =
            gtk_widget_has_focus(GTK_WIDGET(view_)) == FALSE ||
            gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(view_)) != FALSE;
        if (taking_ || !one_character || elsewhere || word().empty()) {
            leave();
        } else if (about_a_word_) {
            refresh();
        } else if (owner_.while_typing()) {
            begin();
        }
    }

    // A key that is held down deletes many letters: the list follows once there is a moment.
    void deleted() {
        constexpr unsigned kMomentMs = 34;
        if (!about_a_word_ || taking_) {
            return;
        }
        if (word().empty()) {
            leave();
        } else {
            later_.start(kMomentMs, [this] { refresh(); });
        }
    }

    // While a letter goes in, the cursor comes before the news of the letter.
    void cursor_moved() {
        if (about_a_word_ && (word().empty() || gtk_text_iter_get_offset(&word_start_) != start_)) {
            leave();
        }
    }

    void leave() {
        about_a_word_ = false;
        asked_for_ = false;
        waiting_ = false;
        later_.stop();
        list_.close();
    }

    // The word takes the place of what was typed of it: one Undo brings that back.
    void take(const std::string& word) {
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
        GtkTextIter start;
        GtkTextIter cursor;
        begun_word(buffer, &start, &cursor);
        taking_ = true;
        gtk_text_buffer_begin_user_action(buffer);
        gtk_text_buffer_delete(buffer, &start, &cursor);
        gtk_text_buffer_insert(buffer, &start, word.c_str(), -1);
        gtk_text_buffer_end_user_action(buffer);
        taking_ = false;
        leave();
    }

    WordCompletion& owner_;
    GtkTextView* view_; // borrowed: this object goes before it does
    WordList list_;
    GtkTextIter word_start_{}; // set by word()
    int start_ = 0;            // of the word that it is about
    bool about_a_word_ = false;
    bool asked_for_ = false; // with Ctrl+Space
    bool waiting_ = false;   // for the words of the documents
    bool taking_ = false;
    std::uint64_t number_ = 0; // of the last question
    std::shared_ptr<const bool> here_ = std::make_shared<const bool>(true);
    GlibTimer later_;
    gtkx::SignalConnection inserted_;
    gtkx::SignalConnection deleted_;
    gtkx::SignalConnection moved_;
};

WordCompletion::WordCompletion(std::function<std::vector<Source>()> sources)
    : sources_(std::move(sources)) {}

// The views may live on.
WordCompletion::~WordCompletion() {
    scope_.reset();
    waiting_ = nullptr;
}

void WordCompletion::answer(std::vector<std::string> words) {
    const auto done = std::exchange(waiting_, nullptr);
    if (done) {
        done(std::move(words));
    }
}

void WordCompletion::add_to(GtkWidget* view) {
    if (followers_.count(view) != 0) {
        return;
    }
    followers_.emplace(view, std::make_unique<Follower>(*this, GTK_TEXT_VIEW(view)));
    CodeView::of(view).set_going([this, view] { followers_.erase(view); });
}

std::string WordCompletion::begun_word(GtkTextBuffer* buffer, GtkTextIter* start,
                                       GtkTextIter* cursor) {
    gtk_text_buffer_get_iter_at_mark(buffer, cursor, gtk_text_buffer_get_insert(buffer));
    *start = *cursor;
    GtkTextIter before = *cursor;
    for (int length = 0; length < kLongestWordOffered && gtk_text_iter_backward_char(&before) &&
                         is_word_part(gtk_text_iter_get_char(&before));
         ++length) {
        *start = before;
    }
    return gtkx::take_string(gtk_text_buffer_get_text(buffer, start, cursor, TRUE));
}

std::vector<std::string> WordCompletion::narrowed(const std::string& begun) const {
    std::vector<const WordsOfText*> lists;
    for (const auto& [id, known] : known_) {
        lists.push_back(known.words.get());
    }
    return words_beginning(lists, begun, kMostOffered);
}

// Only the documents that have changed since are looked through again.
void WordCompletion::find(const std::string& begun,
                          std::function<void(std::vector<std::string>)> done) {
    struct Work {
        std::vector<std::pair<Source, std::string>> texts;
        std::vector<std::shared_ptr<const WordsOfText>> lists;
    };
    auto work = std::make_shared<Work>();
    std::map<std::uint64_t, Known> still;
    for (const Source& source : sources_()) {
        if (gtk_text_buffer_get_char_count(source.buffer) > kLargest) {
            continue;
        }
        const auto known = known_.find(source.id);
        if (known != known_.end() && known->second.edits == source.edits) {
            still.insert(*known);
            continue;
        }
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(source.buffer, &start, &end);
        work->texts.emplace_back(
            source, gtkx::take_string(gtk_text_buffer_get_text(source.buffer, &start, &end, TRUE)));
    }
    known_ = std::move(still);
    scope_.reset();
    answer({}); // an earlier call that waits: its word has changed since
    waiting_ = std::move(done);
    scope_ = std::make_unique<BackgroundScope>();
    scope_->run<bool>(
        [work](const CancelCheck& cancelled) {
            for (const auto& [source, text] : work->texts) {
                work->lists.push_back(
                    std::make_shared<const WordsOfText>(words_of(text, cancelled)));
            }
            return true;
        },
        [this, work, begun](bool) {
            for (std::size_t i = 0; i < work->lists.size(); ++i) {
                const Source& source = work->texts[i].first;
                known_[source.id] = Known{source.edits, work->lists[i]};
            }
            answer(narrowed(begun));
        },
        BackgroundPriority::Normal);
}

} // namespace vermilion::ui
