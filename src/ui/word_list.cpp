// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WordList: a popover without an arrow, with a list whose keys come from the text view.

#include "ui/word_list.h"

#include <algorithm>
#include <utility>

#include "ui/font_css.h"

namespace vermilion::ui {

namespace {

// The words in the font of the text, with their first letters bold and underlined.
void bind_row(GtkSignalListItemFactory* /*factory*/, GObject* object, gpointer begun) {
    auto* item = GTK_LIST_ITEM(object);
    auto* label = GTK_LABEL(gtk_list_item_get_child(item));
    const char* word =
        gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
    PangoAttrList* attributes = pango_attr_list_new();
    const glong letters = std::min<glong>(*static_cast<const int*>(begun), g_utf8_strlen(word, -1));
    const auto end = static_cast<guint>(g_utf8_offset_to_pointer(word, letters) - word);
    for (PangoAttribute* one : {pango_attr_weight_new(PANGO_WEIGHT_BOLD),
                                pango_attr_underline_new(PANGO_UNDERLINE_SINGLE)}) {
        one->end_index = end;
        pango_attr_list_insert(attributes, one);
    }
    gtk_label_set_attributes(label, attributes);
    pango_attr_list_unref(attributes);
    gtk_label_set_text(label, word);
}

void set_up_row(GtkSignalListItemFactory* /*factory*/, GObject* object, gpointer /*data*/) {
    GtkWidget* label = gtk_label_new(nullptr); // the item takes it over
    gtk_label_set_xalign(GTK_LABEL(label), 0.0F);
    gtk_widget_add_css_class(label, "monospace"); // as the text has it without a font of its own
    gtk_widget_add_css_class(label, kEditorFontClass);
    gtk_list_item_set_child(GTK_LIST_ITEM(object), label);
}

} // namespace

WordList::WordList(GtkTextView* view, std::function<void(const std::string&)> take,
                   std::function<void()> gone)
    : view_(view), take_(std::move(take)), gone_(std::move(gone)),
      words_(gtkx::ObjectPtr<GtkStringList>::adopt(gtk_string_list_new(nullptr))) {
    build();
    keys_ = gtk_event_controller_key_new(); // the view takes the controllers over
    gtk_event_controller_set_propagation_phase(keys_, GTK_PHASE_CAPTURE);
    pressed_ = gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        keys_, "key-pressed",
        [this](GtkEventControllerKey*, guint keyval, guint, GdkModifierType state) -> gboolean {
            return key(keyval, state) ? TRUE : FALSE;
        });
    gtk_widget_add_controller(GTK_WIDGET(view_), keys_);
    scroll_ = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    gtk_event_controller_set_propagation_phase(scroll_, GTK_PHASE_CAPTURE);
    scrolled_away_ = gtkx::connect<gboolean(GtkEventControllerScroll*, double, double)>(
        scroll_, "scroll", [this](GtkEventControllerScroll*, double, double) -> gboolean {
            if (open()) {
                close();
                gone_();
            }
            return FALSE;
        });
    gtk_widget_add_controller(GTK_WIDGET(view_), scroll_);
}

WordList::~WordList() {
    gtk_widget_remove_controller(GTK_WIDGET(view_), keys_);
    gtk_widget_remove_controller(GTK_WIDGET(view_), scroll_);
    gtk_widget_unparent(popover_);
}

void WordList::build() {
    selection_ = gtk_single_selection_new(
        G_LIST_MODEL(g_object_ref(words_.get()))); // it takes the reference; the list takes it
    gtk_single_selection_set_autoselect(selection_, FALSE);
    gtk_single_selection_set_can_unselect(selection_, TRUE);
    GtkListItemFactory* factory = gtk_signal_list_item_factory_new();
    g_signal_connect(factory, "setup", G_CALLBACK(set_up_row), nullptr);
    g_signal_connect(factory, "bind", G_CALLBACK(bind_row), &begun_);
    list_ = gtk_list_view_new(GTK_SELECTION_MODEL(selection_), factory);
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(list_), TRUE);
    gtk_widget_set_can_focus(list_, FALSE);
    activated_ = gtkx::connect<void(GtkListView*, guint)>(
        list_, "activate",
        [this](GtkListView*, guint index) { take_number(static_cast<int>(index)); });
    scrolled_ = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scrolled_), TRUE);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled_), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_), list_);
    popover_ = gtk_popover_new();
    gtk_widget_add_css_class(popover_, "vm-words");
    gtk_popover_set_child(GTK_POPOVER(popover_), scrolled_);
    gtk_popover_set_autohide(GTK_POPOVER(popover_), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(popover_), FALSE);
    gtk_popover_set_position(GTK_POPOVER(popover_), GTK_POS_BOTTOM);
    gtk_popover_set_offset(GTK_POPOVER(popover_), 0, 1);
    gtk_widget_set_halign(popover_, GTK_ALIGN_START);
    gtk_widget_set_can_focus(popover_, FALSE);
    gtk_widget_set_parent(popover_, GTK_WIDGET(view_));
}

bool WordList::open() const {
    return gtk_widget_get_visible(popover_) != FALSE;
}

std::size_t WordList::size() const {
    return g_list_model_get_n_items(G_LIST_MODEL(words_.get()));
}

int WordList::chosen() const {
    const guint at = gtk_single_selection_get_selected(selection_);
    return at == GTK_INVALID_LIST_POSITION ? -1 : static_cast<int>(at);
}

void WordList::show(const std::vector<std::string>& words, int begun, const GtkTextIter& start) {
    if (words.empty()) {
        close();
        return;
    }
    begun_ = begun;
    std::vector<const char*> texts;
    for (const std::string& word : words) {
        texts.push_back(word.c_str());
    }
    texts.push_back(nullptr);
    gtk_string_list_splice(words_.get(), 0, static_cast<guint>(size()), texts.data());
    gtk_single_selection_set_selected(selection_, GTK_INVALID_LIST_POSITION);
    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scrolled_)),
                             0.0);
    point_at(start);
    if (!open()) {
        gtk_popover_popup(GTK_POPOVER(popover_));
    }
}

// Under the first letter of the word that is being typed.
void WordList::point_at(const GtkTextIter& start) {
    GdkRectangle place;
    gtk_text_view_get_iter_location(view_, &start, &place);
    gtk_text_view_buffer_to_window_coords(view_, GTK_TEXT_WINDOW_WIDGET, place.x, place.y, &place.x,
                                          &place.y);
    place.width = 1;
    gtk_popover_set_pointing_to(GTK_POPOVER(popover_), &place);
    // As many rows as there are words, up to kRows, each as high as a line of the text.
    const int rows = std::min(static_cast<int>(size()), kRows);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scrolled_), rows * place.height);
}

void WordList::close() {
    if (open()) {
        gtk_popover_popdown(GTK_POPOVER(popover_));
    }
}

void WordList::move(int by) {
    const int last = static_cast<int>(size()) - 1;
    const int to = std::clamp(chosen() + by, 0, last);
    gtk_single_selection_set_selected(selection_, static_cast<guint>(to));
    gtk_list_view_scroll_to(GTK_LIST_VIEW(list_), static_cast<guint>(to), GTK_LIST_SCROLL_NONE,
                            nullptr);
}

bool WordList::take_number(int index) {
    if (index < 0 || index >= static_cast<int>(size())) {
        return false;
    }
    const std::string word =
        gtk_string_list_get_string(words_.get(), static_cast<guint>(index)); // copied
    close();
    take_(word);
    return true;
}

bool WordList::key(guint keyval, GdkModifierType state) {
    if (!open()) {
        return false;
    }
    if (keyval == GDK_KEY_Escape) {
        close();
        gone_();
        return false; // the view hears of it too
    }
    const guint held = state & gtk_accelerator_get_default_mod_mask();
    if (held == GDK_ALT_MASK && keyval >= GDK_KEY_1 && keyval <= GDK_KEY_9) {
        return take_number(static_cast<int>(keyval - GDK_KEY_1));
    }
    if (held != 0) {
        return false;
    }
    switch (keyval) {
    case GDK_KEY_Down:
        move(1);
        return true;
    case GDK_KEY_Up:
        move(-1);
        return true;
    case GDK_KEY_Page_Down:
        move(kRows);
        return true;
    case GDK_KEY_Page_Up:
        move(-kRows);
        return true;
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_Tab:
        return take_number(chosen());
    default:
        return false;
    }
}

} // namespace vermilion::ui
