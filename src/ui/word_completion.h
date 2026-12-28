// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Word completion (LB-74): the words of the open documents that begin as the one being typed does.

#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/text_words.h"
#include "flow/background_task.h"
#include "flow/glib_timer.h"
#include "text/own_text.h"

namespace vermilion::ui {

// Which words there are is the core's to say (core/text_words.h), and ui/word_list.h shows them
// under the cursor. Ctrl+Space opens the list; by itself it opens only with set_while_typing(). It
// follows what is typed or deleted of the word, and closes when the cursor leaves it. Main loop
// only; the words are collected on a worker thread.
class WordCompletion {
public:
    // A document that gives its words, with its text as it is now.
    struct Source {
        std::uint64_t id = 0;
        TextState text;
    };

    // A document of more characters gives none.
    static constexpr int kLargest = 10 * 1024 * 1024;
    // The list opens by itself after so many letters, and offers at most so many words.
    static constexpr int kLettersTyped = 2;
    static constexpr std::size_t kMostOffered = 200;

    explicit WordCompletion(std::function<std::vector<Source>()> sources);
    ~WordCompletion();

    WordCompletion(const WordCompletion&) = delete;
    WordCompletion& operator=(const WordCompletion&) = delete;

    // Gives `view`, a view of our own `text`, the list, until the view goes. A second call for it
    // does nothing.
    void add_to(GtkWidget* view, OwnText& text);

    // Whether the list opens by itself while a word is typed, in every view.
    void set_while_typing(bool on) { while_typing_ = on; }
    bool while_typing() const { return while_typing_; }

    // What of a word stands before the cursor, and where that begins; and the words that begin with
    // it, once those of every open document are known.
    static std::string begun_word(const EditedText& text, int* start);
    void find(const std::string& begun, std::function<void(std::vector<std::string>)> done);
    // The same at once, of the words known since the last find().
    std::vector<std::string> narrowed(const std::string& begun) const;

private:
    struct Known {
        TextState text;
        std::shared_ptr<const WordsOfText> words;
    };

    // Answers the find() that waits, if any.
    void answer(std::vector<std::string> words);

    std::function<std::vector<Source>()> sources_;
    bool while_typing_ = false;
    std::map<std::uint64_t, Known> known_; // by the document
    void forget_closed();
    GlibTimer closed_; // since the last view went
    std::function<void(std::vector<std::string>)> waiting_;
    class Follower; // one view, and its list
    std::map<GtkWidget*, std::unique_ptr<Follower>> followers_;
    std::unique_ptr<BackgroundScope> scope_; // the words being collected; it goes first
};

} // namespace vermilion::ui
