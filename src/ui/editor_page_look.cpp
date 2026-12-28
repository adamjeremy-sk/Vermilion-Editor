// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// EditorPage::apply_look: the scheme, the current line, the tab, the font class, auto-indent, the
// bracket shading, typewriter mode and the colour of the misspelt words' dots of the view; and
// what the Tab key types.

#include "ui/editor_page.h"

#include "ui/editor_scheme.h"
#include "ui/font_css.h"
#include "ui/own_view.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

void EditorPage::apply_look(const EditorLook& look) {
    GtkWidget* view = view_.get();
    const std::shared_ptr<const StyleScheme> scheme = editor_scheme(look.dark);
    looks_->set_scheme(scheme);
    numbers_->set_look(*scheme);
    looks_->set_current_line(look.highlight_current_line);
    own_view_set_tab_width(view, look.tab_width);
    indent_with_ = look.indent_with;
    set_tab_key();
    own_view_typing(view).set_auto_indent(look.auto_indent);
    looks_->set_brackets(look.highlight_matching_brackets);
    looks_->set_lens(look.scope_lens, look.tab_width, look.scope_lens_band);
    typewriter_->set(look.typewriter_mode, look.typewriter_click);
    gtk_widget_add_css_class(view, kEditorFontClass);
    GdkRGBA misspelt{};
    gdk_rgba_parse(&misspelt, look.dark ? kMisspeltDark : kMisspeltLight);
    looks_->set_misspelt_colour(misspelt);
}

// The first part of the text, as many characters as core/indent_style.h looks at in bytes.
void EditorPage::look_at_indent() {
    indented_with_ = indent_style_of(text_->piece(0, static_cast<int>(kIndentLookBytes)));
    set_tab_key();
}

void EditorPage::set_tab_key() {
    const LanguageInfo* language = looks_->colours().language();
    const std::string id = language != nullptr ? language->id : "";
    const IndentStyle style = indent_style_for(id, indented_with_, indent_with_);
    own_view_typing(view_.get()).set_types_spaces(style == IndentStyle::Spaces);
}

} // namespace vermilion::ui
