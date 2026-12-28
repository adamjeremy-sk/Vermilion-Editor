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

namespace vermilion::ui {

namespace {

constexpr char kKey[] = "vermilion-clipboard-reader";
constexpr char kPlain[] = "text/plain;charset=utf-8"; // on X11 also what its own names stand for
// The same without a word on its encoding. GDK takes it for ASCII and writes every other byte as a
// code; a text that is valid UTF-8 is taken for that here, and any other is refused.
constexpr char kUnnamed[] = "text/plain";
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
            transfer->owner, ClipboardText{std::nullopt, g_cancellable_is_cancelled(
                                                             transfer->cancellable.get()) != FALSE
                                                             ? ClipboardMiss::Silent
                                                             : ClipboardMiss::Broken});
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
    while (!text.empty() && text.back() == '\0') { // some programs send the end of a C string
        text.pop_back();
    }
    // One in the middle is no text to us, and a part of it would be put in without a word.
    const bool right = size == 0 && g_utf8_validate(text.data(), static_cast<gssize>(text.size()),
                                                    nullptr) != FALSE;
    transfer->wishes->answered(
        transfer->owner,
        ClipboardText{right ? std::optional<std::string>(std::move(text)) : std::nullopt,
                      ClipboardMiss::Broken});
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
          changed_(
              gtkx::connect<void(GdkClipboard*)>(clipboard, "changed", [this](GdkClipboard* now) {
                  gsize types = 0;
                  gdk_content_formats_get_mime_types(gdk_clipboard_get_formats(now), &types);
                  wishes_.owner_changed(types == 0 && gdk_clipboard_is_local(now) == FALSE);
              })) {}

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
            done(ClipboardText{own_text()});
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
        GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard_); // borrowed
        const bool named = gdk_content_formats_contain_mime_type(formats, kPlain) != FALSE;
        if (named || gdk_content_formats_contain_mime_type(formats, kUnnamed) != FALSE) {
            const char* types[] = {named ? kPlain : kUnnamed, nullptr};
            gdk_clipboard_read_async(clipboard_, types, G_PRIORITY_DEFAULT, nullptr, &on_stream,
                                     reading);
        } else { // another kind of text, which GDK knows how to make ours
            gdk_clipboard_read_text_async(clipboard_, nullptr, &on_text, reading);
        }
    }

    // The words that this program put on the clipboard.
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
            wishes.answered(owner_of(*reading), ClipboardText{std::nullopt, ClipboardMiss::Broken});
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
        reading->reader->wishes_.answered(owner_of(*reading),
                                          ClipboardText{std::move(got), ClipboardMiss::Broken});
    }

    GdkClipboard* clipboard_;
    TextWishes wishes_;
    gtkx::SignalConnection changed_;
};

std::function<void(ClipboardMiss)>& miss_listener() {
    static std::function<void(ClipboardMiss)> listener;
    return listener;
}

} // namespace

bool clipboard_has_text(GdkClipboard* clipboard) {
    GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard); // borrowed
    return gdk_content_formats_contain_gtype(formats, G_TYPE_STRING) != FALSE ||
           gdk_content_formats_contain_mime_type(formats, kPlain) != FALSE;
}

void read_clipboard(GdkClipboard* clipboard, TextWishes::Done done) {
    ClipboardReader::of(clipboard).read(std::move(done));
}

void listen_for_missed_pastes(std::function<void(ClipboardMiss)> listener) {
    miss_listener() = std::move(listener);
}

void tell_missed_paste(ClipboardMiss miss) {
    if (miss_listener()) {
        miss_listener()(miss);
    }
}

} // namespace vermilion::ui
