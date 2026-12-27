// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads the clipboard as a stream, piece by piece, and pastes what came.

#include "ui/clipboard_reader.h"

#include <climits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "flow/glib_timer.h"
#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"
#include "gtkx/soon.h"
#include "gtkx/string.h"
#include "ui/view_place.h"

namespace vermilion::ui {

namespace {

constexpr char kKey[] = "vermilion-clipboard-reader";
constexpr char kPlain[] = "text/plain;charset=utf-8"; // on X11 also what its own names stand for
constexpr gsize kPiece = 1 << 20;

// One text on its way, from the first word of its owner to its end. It owns itself while a piece is
// awaited.
struct Transfer {
    gtkx::ObjectPtr<GInputStream> stream;
    gtkx::ObjectPtr<GCancellable> cancellable;
    std::string text;
    TextWishes* wishes = nullptr; // borrowed: the clipboard's, which lives as long as the display
    unsigned owner = 0;           // TextWishes::owner() when the first word came
    GlibTimer silence;
};

void next_piece(std::unique_ptr<Transfer> transfer);

void on_piece(GObject* source, GAsyncResult* result, gpointer data) {
    std::unique_ptr<Transfer> transfer(static_cast<Transfer*>(data));
    transfer->silence.stop();
    const std::unique_ptr<GBytes, decltype(&g_bytes_unref)> piece(
        g_input_stream_read_bytes_finish(G_INPUT_STREAM(source), result, nullptr), &g_bytes_unref);
    if (!piece) {
        transfer->wishes->answered(
            transfer->owner,
            ClipboardText{std::nullopt,
                          g_cancellable_is_cancelled(transfer->cancellable.get()) != FALSE});
        return;
    }
    gsize size = 0;
    const char* bytes = static_cast<const char*>(g_bytes_get_data(piece.get(), &size));
    if (size > 0 && transfer->text.size() + size < INT_MAX) { // GTK counts a text in an int
        transfer->text.append(bytes, size);
        transfer->wishes->heard();
        // Not from here: GDK 4.14 on X11 forgets what was asked for last only after this call, and
        // would forget the new question with it. Every text of more than one piece was lost.
        gtkx::run_soon(
            [](gpointer waiting) {
                next_piece(std::unique_ptr<Transfer>(static_cast<Transfer*>(waiting)));
            },
            transfer.release());
        return;
    }
    std::string& text = transfer->text;
    text.resize(std::min(text.size(), text.find('\0')));
    const bool right = size == 0 && g_utf8_validate(text.data(), static_cast<gssize>(text.size()),
                                                    nullptr) != FALSE;
    transfer->wishes->answered(
        transfer->owner,
        ClipboardText{right ? std::optional<std::string>(std::move(text)) : std::nullopt, false});
}

void next_piece(std::unique_ptr<Transfer> transfer) {
    Transfer* one = transfer.release(); // on_piece() takes it back
    one->silence.start(TextWishes::kLimitMs, [cancellable = one->cancellable] {
        g_cancellable_cancel(cancellable.get());
    });
    g_input_stream_read_bytes_async(one->stream.get(), kPiece, G_PRIORITY_DEFAULT,
                                    one->cancellable.get(), &on_piece, one);
}

// Lives as long as its clipboard, which is as long as the display.
class ClipboardReader {
public:
    explicit ClipboardReader(GdkClipboard* clipboard)
        : clipboard_(clipboard), wishes_([this] { begin(); }, !on_x11(clipboard)),
          changed_(gtkx::connect<void(GdkClipboard*)>(
              clipboard, "changed", [this](GdkClipboard*) { wishes_.owner_changed(); })) {}

    static ClipboardReader& of(GdkClipboard* clipboard) {
        auto* reader = static_cast<ClipboardReader*>(g_object_get_data(G_OBJECT(clipboard), kKey));
        if (reader == nullptr) {
            reader = new ClipboardReader(clipboard);
            g_object_set_data_full(G_OBJECT(clipboard), kKey, reader, [](gpointer data) {
                delete static_cast<ClipboardReader*>(data);
            });
        }
        return *reader;
    }

    void read(TextWishes::Done done) {
        if (gdk_clipboard_is_local(clipboard_) != FALSE) {
            done(ClipboardText{own_text(), false});
            return;
        }
        if (!clipboard_has_text(clipboard_)) {
            done(ClipboardText{});
            return;
        }
        wishes_.ask(std::move(done));
    }

private:
    // One reading, and the owner that it was asked of.
    struct Reading {
        ClipboardReader* reader;
        unsigned owner;
    };

    static bool on_x11(GdkClipboard* clipboard) {
        return std::string_view(G_OBJECT_TYPE_NAME(gdk_clipboard_get_display(clipboard))) ==
               "GdkX11Display";
    }

    void begin() {
        auto* reading = new Reading{this, wishes_.owner()}; // its answer takes it back
        if (gdk_content_formats_contain_mime_type(gdk_clipboard_get_formats(clipboard_), kPlain)) {
            const char* types[] = {kPlain, nullptr};
            gdk_clipboard_read_async(clipboard_, types, G_PRIORITY_DEFAULT, nullptr, &on_stream,
                                     reading);
        } else { // another kind of text, which GDK knows how to make ours
            gdk_clipboard_read_text_async(clipboard_, nullptr, &on_text, reading);
        }
    }

    // The words that a program puts on the clipboard for itself, and the selection of one of our
    // texts, which GTK gives as the whole buffer.
    std::optional<std::string> own_text() const {
        GdkContentProvider* content = gdk_clipboard_get_content(clipboard_); // borrowed
        std::optional<std::string> text;
        if (content == nullptr) {
            return text;
        }
        GValue value = G_VALUE_INIT;
        g_value_init(&value, G_TYPE_STRING);
        if (gdk_content_provider_get_value(content, &value, nullptr) != FALSE &&
            g_value_get_string(&value) != nullptr) {
            text = g_value_get_string(&value);
        }
        g_value_unset(&value);
        if (text) {
            return text;
        }
        g_value_init(&value, GTK_TYPE_TEXT_BUFFER);
        GtkTextIter start;
        GtkTextIter end;
        if (gdk_content_provider_get_value(content, &value, nullptr) != FALSE &&
            g_value_get_object(&value) != nullptr) {
            GtkTextBuffer* buffer = GTK_TEXT_BUFFER(g_value_get_object(&value)); // borrowed
            if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) != FALSE) {
                text = gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, FALSE));
            }
        }
        g_value_unset(&value);
        return text;
    }

    // The owner whose answer this is, as far as can be known (TextWishes::owner).
    static unsigned owner_of(const Reading& reading) {
        const TextWishes& wishes = reading.reader->wishes_;
        return wishes.exact() ? reading.owner : wishes.owner();
    }

    static void on_stream(GObject* source, GAsyncResult* result, gpointer data) {
        const std::unique_ptr<Reading> reading(static_cast<Reading*>(data));
        const char* type = nullptr;
        auto stream = gtkx::ObjectPtr<GInputStream>::adopt(
            gdk_clipboard_read_finish(GDK_CLIPBOARD(source), result, &type, nullptr));
        TextWishes& wishes = reading->reader->wishes_;
        if (!stream) {
            wishes.answered(owner_of(*reading), ClipboardText{});
            return;
        }
        if (wishes.empty()) {
            wishes.unwanted();
            return;
        }
        auto transfer = std::make_unique<Transfer>();
        transfer->stream = std::move(stream);
        transfer->cancellable = gtkx::ObjectPtr<GCancellable>::adopt(g_cancellable_new());
        transfer->wishes = &wishes;
        transfer->owner = owner_of(*reading);
        next_piece(std::move(transfer));
    }

    static void on_text(GObject* source, GAsyncResult* result, gpointer data) {
        const std::unique_ptr<Reading> reading(static_cast<Reading*>(data));
        char* text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, nullptr);
        std::optional<std::string> got;
        if (text != nullptr) {
            got = gtkx::take_string(text);
        }
        reading->reader->wishes_.answered(owner_of(*reading), ClipboardText{std::move(got), false});
    }

    GdkClipboard* clipboard_;
    TextWishes wishes_;
    gtkx::SignalConnection changed_;
};

std::function<void()>& silent_listener() {
    static std::function<void()> listener;
    return listener;
}

// A view that may go while its text is on the way, and the place in it, if not the cursor's.
struct Target {
    GWeakRef view;
    gtkx::ObjectPtr<GtkTextMark> place;

    explicit Target(GtkTextView* to) { g_weak_ref_init(&view, to); }
    ~Target() {
        if (place && !gtk_text_mark_get_deleted(place.get())) {
            gtk_text_buffer_delete_mark(gtk_text_mark_get_buffer(place.get()), place.get());
        }
        g_weak_ref_clear(&view);
    }
    Target(const Target&) = delete;
    Target& operator=(const Target&) = delete;
};

// A step of Undo of its own. A click in the selection puts the text in the place of it, as the
// cursor does; elsewhere what is selected stays.
void put_in(Target& target, const std::string& text) {
    const auto view = gtkx::ObjectPtr<GtkTextView>::adopt(
        static_cast<GtkTextView*>(g_weak_ref_get(&target.view)));
    if (!view || text.empty() || gtk_text_view_get_editable(view.get()) == FALSE) {
        return;
    }
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view.get()); // borrowed
    GtkTextMark* mark = target.place ? target.place.get() : gtk_text_buffer_get_insert(buffer);
    if (gtk_text_mark_get_buffer(mark) != buffer) {
        return;
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_begin_user_action(buffer);
    if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) != FALSE &&
        gtk_text_iter_compare(&start, &at) <= 0 && gtk_text_iter_compare(&at, &end) <= 0) {
        gtk_text_buffer_delete(buffer, &start, &end);
        at = start;
    }
    gtk_text_buffer_insert(buffer, &at, text.data(), static_cast<int>(text.size()));
    gtk_text_buffer_end_user_action(buffer);
    if (!target.place) {
        show_cursor(view.get());
    }
}

void paste(GdkClipboard* clipboard, const std::shared_ptr<Target>& target) {
    read_clipboard(clipboard, [target](const ClipboardText& got) {
        if (got.text) {
            put_in(*target, *got.text);
        } else if (got.silent && silent_listener()) {
            silent_listener()();
        }
    });
}

} // namespace

bool clipboard_has_text(GdkClipboard* clipboard) {
    GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard); // borrowed
    return gdk_content_formats_contain_gtype(formats, G_TYPE_STRING) != FALSE ||
           gdk_content_formats_contain_gtype(formats, GTK_TYPE_TEXT_BUFFER) != FALSE ||
           gdk_content_formats_contain_mime_type(formats, kPlain) != FALSE;
}

void read_clipboard(GdkClipboard* clipboard, TextWishes::Done done) {
    ClipboardReader::of(clipboard).read(std::move(done));
}

void listen_for_silent_clipboard(std::function<void()> listener) {
    silent_listener() = std::move(listener);
}

void paste_plain_text(GtkTextViewClass* klass) {
    klass->paste_clipboard = [](GtkTextView* view) {
        paste(gtk_widget_get_clipboard(GTK_WIDGET(view)), std::make_shared<Target>(view));
    };
}

// Ahead of GTK's own gesture, which would paste too. A child of the view, as the line numbers, has
// clicks of its own. A click into what is selected there is nothing: it would be put in its own
// place.
void add_middle_click(GtkTextView* view) {
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_MIDDLE);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    const auto pressed = +[](GtkGestureClick* gesture, int, double x, double y, gpointer) {
        GtkWidget* widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
        gboolean on = FALSE;
        g_object_get(gtk_widget_get_settings(widget), "gtk-enable-primary-paste", &on, nullptr);
        if (on == FALSE || gtk_widget_pick(widget, x, y, GTK_PICK_DEFAULT) != widget) {
            return;
        }
        gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
        GtkTextView* text_view = GTK_TEXT_VIEW(widget);
        gtk_widget_grab_focus(widget); // as GTK's own handler does, which does not come now
        gtk_text_view_reset_im_context(text_view);
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(text_view); // borrowed
        int buffer_x = 0;
        int buffer_y = 0;
        gtk_text_view_window_to_buffer_coords(text_view, GTK_TEXT_WINDOW_WIDGET,
                                              static_cast<int>(x), static_cast<int>(y), &buffer_x,
                                              &buffer_y);
        GtkTextIter at;
        gtk_text_view_get_iter_at_location(text_view, &at, buffer_x, buffer_y);
        GtkTextIter start;
        GtkTextIter end;
        GdkClipboard* primary = gtk_widget_get_primary_clipboard(widget);
        if (gdk_clipboard_is_local(primary) != FALSE &&
            gtk_text_buffer_get_selection_bounds(buffer, &start, &end) != FALSE &&
            gtk_text_iter_compare(&start, &at) <= 0 && gtk_text_iter_compare(&at, &end) <= 0) {
            return;
        }
        const auto target = std::make_shared<Target>(text_view);
        target->place = gtkx::ObjectPtr<GtkTextMark>::ref(
            gtk_text_buffer_create_mark(buffer, nullptr, &at, TRUE));
        paste(primary, target);
    };
    g_signal_connect(click, "pressed", G_CALLBACK(pressed), nullptr);
    gtk_widget_add_controller(GTK_WIDGET(view), GTK_EVENT_CONTROLLER(click)); // takes it over
}

} // namespace vermilion::ui
