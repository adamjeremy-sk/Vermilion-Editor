// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WordCompletion, and what each view's list has to follow.

#include "ui/word_completion.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <utility>

#include "ui/own_view.h"
#include "ui/view_typing.h"
#include "ui/word_list.h"

namespace vermilion::ui {

// The list of one view. It is about a word from the moment it was asked for, or its first letter
// was typed, until the word ends or the cursor leaves it: open, or without anything to show yet.
class WordCompletion::Follower {
public:
    Follower(WordCompletion& owner, GtkWidget* view, OwnText& text)
        : owner_(owner), view_(view), text_(text),
          list_(view, [this](const std::string& word) { take(word); }, [this] { leave(); }) {
        changing_ = text_.listen([this](int, int removed, int added) {
            removed_ += removed;
            added_ += added;
        });
        changed_ = text_.listen_after([this] {
            const int added = std::exchange(added_, 0);
            const int removed = std::exchange(removed_, 0);
            if (added > 0) {
                typed(added == 1 && removed <= 1);
            } else if (removed > 0) {
                deleted();
            }
        });
        moved_ = text_.listen_selection([this] { cursor_moved(); });
        own_view_typing(view_).set_completion([this] { ask(); });
    }

    // The view goes after this, but it may be the completion that goes.
    ~Follower() {
        own_view_typing(view_).set_completion(nullptr);
        own_view_set_going(view_, nullptr);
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
        start_ = word_start_;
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
        if (begun.empty() || word_start_ != start_) {
            leave();
            return;
        }
        const auto letters = static_cast<int>(g_utf8_strlen(begun.c_str(), -1));
        if (!waiting_) {
            list_.show(asked_for_ || letters >= kLettersTyped ? owner_.narrowed(begun)
                                                              : std::vector<std::string>(),
                       letters, own_view_rectangle_of(view_, word_start_));
        }
    }

    // What of a word stands before the cursor, when it is to be finished there; sets word_start_.
    std::string word() {
        return own_view_typing(view_).editable() ? begun_word(text_, &word_start_) : std::string();
    }

    void typed(bool one_character) {
        later_.stop();
        // Replace writes into the text too, with the focus in its window.
        const bool elsewhere = gtk_widget_has_focus(view_) == FALSE || !text_.selection().empty();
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

    void cursor_moved() {
        if (about_a_word_ && (word().empty() || word_start_ != start_)) {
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
    // What is unfinished belongs to it.
    void take(const std::string word) { // NOLINT: the list, whose word it is, may close
        taking_ = true;
        own_view_typing(view_).end_unfinished();
        int start = 0;
        begun_word(text_, &start);
        text_.replace(start, text_.selection().cursor, word);
        taking_ = false;
        own_view_show_cursor(view_);
        leave();
    }

    WordCompletion& owner_;
    GtkWidget* view_; // both are borrowed: this object goes before them
    OwnText& text_;
    WordList list_;
    int word_start_ = 0; // set by word()
    int start_ = 0;      // of the word that it is about
    bool about_a_word_ = false;
    bool asked_for_ = false; // with Ctrl+Space
    bool waiting_ = false;   // for the words of the documents
    bool taking_ = false;
    std::uint64_t number_ = 0; // of the last question
    std::shared_ptr<const bool> here_ = std::make_shared<const bool>(true);
    GlibTimer later_;
    int removed_ = 0; // by the changes since the last news
    int added_ = 0;
    std::unique_ptr<EditedText::Listener> changing_;
    std::unique_ptr<EditedText::Listener> changed_;
    std::unique_ptr<EditedText::Listener> moved_;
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

void WordCompletion::add_to(GtkWidget* view, OwnText& text) {
    if (followers_.count(view) != 0) {
        return;
    }
    followers_.emplace(view, std::make_unique<Follower>(*this, view, text));
    own_view_set_going(view, [this, view] {
        followers_.erase(view);
        constexpr unsigned kMomentMs = 500; // many may close, and the list has this one still
        closed_.start(kMomentMs, [this] { forget_closed(); });
    });
}

// Each holds its text and all its words.
void WordCompletion::forget_closed() {
    std::set<std::uint64_t> open;
    for (const Source& source : sources_()) {
        open.insert(source.id);
    }
    for (auto one = known_.begin(); one != known_.end();) {
        one = open.count(one->first) != 0 ? std::next(one) : known_.erase(one);
    }
}

std::string WordCompletion::begun_word(const EditedText& text, int* start) {
    const int cursor = text.selection().cursor;
    const int from = std::max(text.line_start(text.line_of(cursor)), cursor - kLongestWordOffered);
    const std::string before = text.piece(from, cursor);
    const char* const begin = before.data();
    const char* word = begin + before.size();
    *start = cursor;
    while (word > begin) {
        const char* letter = g_utf8_prev_char(word);
        if (!is_word_part(g_utf8_get_char(letter))) {
            break;
        }
        word = letter;
        --*start;
    }
    return word;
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
        std::vector<Source> texts;
        std::vector<std::shared_ptr<const WordsOfText>> lists;
    };
    auto work = std::make_shared<Work>();
    std::map<std::uint64_t, Known> still;
    for (const Source& source : sources_()) {
        if (source.text.characters() > kLargest) {
            continue;
        }
        const auto known = known_.find(source.id);
        if (known != known_.end() && known->second.text.same_as(source.text)) {
            still.insert(*known);
            continue;
        }
        work->texts.push_back(source);
    }
    known_ = std::move(still);
    scope_.reset();
    answer({}); // an earlier call that waits: its word has changed since
    waiting_ = std::move(done);
    scope_ = std::make_unique<BackgroundScope>();
    scope_->run<bool>(
        [work](const CancelCheck& cancelled) {
            for (const Source& source : work->texts) {
                work->lists.push_back(
                    std::make_shared<const WordsOfText>(words_of(source.text.all(), cancelled)));
            }
            return true;
        },
        [this, work, begun](bool) {
            for (std::size_t i = 0; i < work->lists.size(); ++i) {
                const Source& source = work->texts[i];
                known_[source.id] = Known{source.text, work->lists[i]};
            }
            answer(narrowed(begun));
        },
        BackgroundPriority::Normal);
}

} // namespace vermilion::ui
