// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The list of words under the cursor of a text view, from which one can be chosen.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <vector>

#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// The view keeps the keyboard. While the list is open Down, Up, Page Down and Page Up choose a
// word, Enter or Tab takes the chosen one, Alt+1 to Alt+9 one of the first nine, and Escape closes
// the list; every other key goes to the view. None is chosen when it opens, so Enter goes on making
// a new line. Main loop only.
class WordList {
public:
    // `view` is borrowed and outlives this object. `take` is called with the word that was taken,
    // after the list has closed; `gone` when the person closes it without one.
    WordList(GtkWidget* view, std::function<void(const std::string&)> take,
             std::function<void()> gone);
    ~WordList();

    WordList(const WordList&) = delete;
    WordList& operator=(const WordList&) = delete;

    // Opens the list with these words, or changes those of the open one; the first `begun` letters
    // of each stand out. `start` is where the word begins that is being typed, in the view. None
    // closes it.
    void show(const std::vector<std::string>& words, int begun, const GdkRectangle& start);
    void close();
    bool open() const;

    // For the tests: what is in the list, and which is chosen (-1: none).
    std::size_t size() const;
    int chosen() const;
    bool key(guint keyval, GdkModifierType state);

    // So many words are in view at once.
    static constexpr int kRows = 5;

private:
    void build();
    void point_at(const GdkRectangle& start);
    void move(int by);
    bool take_number(int index);

    GtkWidget* view_;
    std::function<void(const std::string&)> take_;
    std::function<void()> gone_;
    GtkWidget* popover_ = nullptr; // a child of the view
    GtkWidget* scrolled_ = nullptr;
    GtkWidget* list_ = nullptr;
    gtkx::ObjectPtr<GtkStringList> words_;
    GtkSingleSelection* selection_ = nullptr; // the list's
    int begun_ = 0;
    GtkEventController* keys_ = nullptr;   // the view's
    GtkEventController* scroll_ = nullptr; // the view's
    gtkx::SignalConnection pressed_;
    gtkx::SignalConnection scrolled_away_;
    gtkx::SignalConnection activated_;
};

} // namespace vermilion::ui
