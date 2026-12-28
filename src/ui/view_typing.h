// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Typing in a view of our own text: input methods, and the keys that change the text.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <utility>

#include "flow/code_edit.h"
#include "gtkx/object_ptr.h"
#include "text/own_text.h"

namespace vermilion::ui {

// What an input method has not finished (an accent that waits for its letter, Japanese before it is
// chosen) is shown at the cursor by the layout, and is in the text only when it is done. Whatever
// else moves the cursor or changes the text ends it. Main loop only.
class ViewTyping {
public:
    // Both are borrowed: this object goes with the view, before the text.
    ViewTyping(GtkWidget* view, OwnText& text);
    ~ViewTyping() { drop(); }

    ViewTyping(const ViewTyping&) = delete;
    ViewTyping& operator=(const ViewTyping&) = delete;

    // Off at first.
    void set_editable(bool on);
    bool editable() const { return editable_; }
    // What Tab types and an indentation is made of, and whether a new line begins as the one
    // before.
    void set_types_spaces(bool on) { spaces_ = on; }
    bool types_spaces() const { return spaces_; }
    void set_auto_indent(bool on) { auto_indent_ = on; }
    bool auto_indent() const { return auto_indent_; }

    // Letters take the place of those behind the cursor; `told` after each change.
    void set_overwrite(bool on);
    bool overwrite() const { return overwrite_; }
    void set_overwrite_told(std::function<void()> told) { overwrite_told_ = std::move(told); }

    // Ctrl+Space; and the place of the bracket that belongs to the one at the cursor, -1 for none,
    // for Ctrl+%, which also goes there in a text that is only read.
    void set_completion(std::function<void()> open) { completion_ = std::move(open); }
    void set_other_bracket(std::function<int(int cursor)> other) { bracket_ = std::move(other); }
    bool to_other_bracket();
    bool open_completion();

    // For the view's key controller, which asks it before any key is ours.
    GtkIMContext* input_method() const { return input_.get(); }
    // A key that changes the text; false for another one, and for all in a text that is only read.
    bool key(guint key, GdkModifierType held);
    // Puts in what was typed.
    void put_in(const char* text);

    // What is unfinished ends here, before the cursor is moved. Most input methods give it then.
    void end_unfinished();
    // The same, and the letters are put in whatever the input method does with them: before the
    // document is closed or read again.
    void settle();
    // Every key, before the input method has it.
    void pressed(guint key, GdkModifierType held);
    bool has_unfinished() const { return unfinished_; }
    // `told` when nothing is unfinished any more, whether it was put in or taken back.
    void set_finished_told(std::function<void()> told) { finished_told_ = std::move(told); }
    // The text or the cursor is another one, whoever did it.
    void text_moved();
    // The cursor within the unfinished letters, in characters.
    int unfinished_cursor() const { return unfinished_cursor_; }
    // Where the cursor is in the view: an input method opens its list there.
    void cursor_at(const GdkRectangle& area);

    void drop();

private:
    // While there is one, the edits are our own, which do not end what is unfinished.
    class Own {
    public:
        explicit Own(ViewTyping& of) : typing_(of) { ++typing_.own_; }
        ~Own() { --typing_.own_; }
        Own(const Own&) = delete;
        Own& operator=(const Own&) = delete;

    private:
        ViewTyping& typing_;
    };

    void finished(const char* typed);
    void set_unfinished(bool on);
    static void on_unfinished(GtkIMContext* input, gpointer typing);
    static gboolean on_around(GtkIMContext* input, gpointer typing);
    static gboolean on_delete_around(GtkIMContext* input, int offset, int count, gpointer typing);

    IndentUnit unit() const;
    int line_end(int line) const;
    void show_cursor();
    void break_line(bool plain);
    void tab(bool back);
    void rub_back();
    void rub_on();
    void rub_words(int count);
    void rub_line(bool on);
    bool rub_selected();
    bool rub_key(guint key, bool shift, bool control);
    bool alt_key(guint key);

    GtkWidget* view_;
    OwnText& text_;
    gtkx::ObjectPtr<GtkIMContext> input_;
    bool editable_ = false;
    bool spaces_ = false;
    bool auto_indent_ = false;
    bool overwrite_ = false;
    std::function<void()> overwrite_told_;
    std::function<void()> finished_told_;
    std::function<void()> completion_;
    std::function<int(int)> bracket_;
    bool unfinished_ = false;
    std::string letters_;   // the unfinished ones, as the input method gave them
    bool finished_ = false; // finished() has put something in; for settle()
    std::string given_;     // a finished word that the input method goes on showing
    guint forget_ = 0;      // the source that forgets it
    int unfinished_cursor_ = 0;
    int own_ = 0; // of Own
    GdkRectangle cursor_{};
};

} // namespace vermilion::ui
