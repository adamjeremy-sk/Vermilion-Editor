// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text of a GtkTextBuffer as an EditedText, and what a search shows of it.

#pragma once

#include <gtk/gtk.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/text_matches.h"
#include "flow/search_session.h"
#include "gtkx/object_ptr.h"
#include "text/edited_text.h"

namespace vermilion::ui {

// Holds a reference to the buffer, which it keeps alive. For as long as GTK keeps the text: it
// goes when the text is our own.
class TextOfBuffer : public EditedText {
public:
    explicit TextOfBuffer(GtkTextBuffer* buffer);

    TextOfBuffer(const TextOfBuffer&) = delete;
    TextOfBuffer& operator=(const TextOfBuffer&) = delete;

    GtkTextBuffer* buffer() const { return buffer_.get(); }

    int characters() const override;
    std::string all() const override;
    std::string piece(int from, int to) const override;
    bool starts_line(int at) const override;
    int line_of(int at) const override;
    int line_start(int line) const override;
    TextSelection selection() const override;
    void select(TextSelection selection) override;
    void replace(int from, int to, std::string_view with) override;
    void begin_step() override;
    void end_step() override;
    std::unique_ptr<Hush> hush() override;
    std::unique_ptr<Listener> listen(Changing changing) override;

private:
    gtkx::ObjectPtr<GtkTextBuffer> buffer_;
};

// The same with the highlights that a search shows in the buffer's view.
class SearchedBuffer : public TextOfBuffer, public SearchView {
public:
    using TextOfBuffer::TextOfBuffer;

    void show_matches(const std::vector<TextMatch>* matches) override;
    std::vector<TextMatch> hidden() const override;
};

// The buffer as a search asks for it: the same one for as long as somebody keeps it, so that a
// search can tell whether it is given another text. Nothing for a null buffer.
SearchedText searched_text(GtkTextBuffer* buffer);

} // namespace vermilion::ui
