// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// EditorPage::apply_look: the scheme, the current line, the tab, the font class, auto-indent, the
// bracket shading, typewriter mode and the colour of the misspelt words' dots of the view; and
// what the Tab key types.

#include "ui/editor_page.h"

#include "ui/code_view.h"
#include "ui/editor_scheme.h"
#include "ui/editor_text_view.h"
#include "ui/font_css.h"
#include "ui/gtkx/string.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

void EditorPage::apply_look(const EditorLook& look) {
    CodeView& code = CodeView::of(GTK_WIDGET(view_));
    code.set_scheme(editor_scheme(look.dark));
    TextColours::of(buffer_).set_scheme(editor_scheme(look.dark));
    brackets_->restyle();
    code.set_current_line(look.highlight_current_line);
    code.set_tab_width(look.tab_width);
    indent_with_ = look.indent_with;
    set_tab_key();
    code.set_auto_indent(look.auto_indent);
    brackets_->set_on(look.highlight_matching_brackets);
    typewriter_->set(look.typewriter_mode, look.typewriter_click);
    gtk_widget_add_css_class(GTK_WIDGET(view_), kEditorFontClass);
    GdkRGBA misspelt{};
    gdk_rgba_parse(&misspelt, look.dark ? kMisspeltDark : kMisspeltLight);
    editor_text_view_set_underline_colour(GTK_WIDGET(view_), misspelt);
}

// The first part of the text, as many characters as core/indent_style.h looks at in bytes.
void EditorPage::look_at_indent() {
    GtkTextBuffer* text = buffer_;
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_start_iter(text, &start);
    gtk_text_buffer_get_iter_at_offset(text, &end, static_cast<int>(kIndentLookBytes));
    indented_with_ =
        indent_style_of(gtkx::take_string(gtk_text_buffer_get_text(text, &start, &end, TRUE)));
    set_tab_key();
}

void EditorPage::set_tab_key() {
    const LanguageInfo* language = TextColours::of(buffer_).language();
    const std::string id = language != nullptr ? language->id : "";
    const IndentStyle style = indent_style_for(id, indented_with_, indent_with_);
    CodeView::of(GTK_WIDGET(view_)).set_types_spaces(style == IndentStyle::Spaces);
}

} // namespace vermilion::ui
