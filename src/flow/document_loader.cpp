// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Puts the text of a file together piece by piece, and what is no text in it as escapes.

#include "flow/document_loader.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "core/invalid_text.h"

namespace vermilion {

namespace {

constexpr std::size_t kSlice = 1024 * 1024; // bytes; between two of them it can be stopped
// The same for bytes that are shown as escapes, three characters each: whole lines of them.
constexpr std::size_t kInvalidSlice = 4096 * kEscapesInLine;

} // namespace

std::shared_ptr<LoadedText> load_text(std::shared_ptr<const std::string> bytes,
                                      TextEncoding encoding, const CancelCheck& cancelled,
                                      const std::function<void(int)>& done) {
    auto loaded = std::make_shared<LoadedText>();
    loaded->read = text_for_editor(std::move(bytes), encoding);
    const std::string_view text = *loaded->read.text;
    std::size_t at = 0;
    while (at < text.size()) {
        if (cancelled && cancelled()) {
            return nullptr;
        }
        const TextPart part = text_part_at(text, at);
        while (at < part.end) {
            const int place = loaded->text.characters();
            std::size_t end = std::min(at + (part.valid ? kSlice : kInvalidSlice), part.end);
            if (part.valid) {
                while (end < part.end && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
                    --end; // not in the middle of a character
                }
                const std::string_view slice = text.substr(at, end - at);
                loaded->text =
                    place == 0 ? TextState(slice) : loaded->text.replaced(place, place, slice);
            } else {
                loaded->text =
                    loaded->text.replaced(place, place, escapes_of(text.substr(at, end - at)));
                if (!loaded->wrong.empty() && loaded->wrong.back().to == place) {
                    loaded->wrong.back().to = loaded->text.characters();
                } else {
                    loaded->wrong.push_back({place, loaded->text.characters()});
                }
            }
            at = end;
            if (done) {
                done(static_cast<int>(at * 100 / text.size()));
            }
            if (cancelled && cancelled()) {
                return nullptr;
            }
        }
    }
    return loaded;
}

std::shared_ptr<LoadedText> load_text_again(std::shared_ptr<const std::string> bytes,
                                            TextEncoding encoding, const TextState& before,
                                            const CancelCheck& cancelled,
                                            const std::function<void(int)>& done) {
    std::shared_ptr<LoadedText> loaded = load_text(std::move(bytes), encoding, cancelled, done);
    if (loaded != nullptr && before.characters() > 0) {
        loaded->text = before.remade(loaded->text);
    }
    return loaded;
}

// The thread is one of its own, in the ordinary class: somebody waits for the file.
DocumentLoader::DocumentLoader(std::shared_ptr<const std::string> bytes, TextEncoding encoding,
                               Callbacks callbacks, unsigned progress_ms, const TextState& before)
    : callbacks_(std::move(callbacks)), progress_ms_(progress_ms) {
    if (bytes == nullptr || bytes->size() <= kAtOnceBytes) {
        load_ = [bytes = std::move(bytes), encoding, before] {
            return load_text_again(bytes, encoding, before);
        };
        soon_ = g_idle_add_full(
            G_PRIORITY_HIGH, // GTK's events come after it
            [](gpointer data) -> gboolean {
                auto& self = *static_cast<DocumentLoader*>(data);
                self.soon_ = 0;
                self.finish(self.load_());
                return G_SOURCE_REMOVE;
            },
            this, nullptr);
        return;
    }
    timer_.start(progress_ms_, [this] { report(); });
    scope_.run<std::shared_ptr<LoadedText>>(
        [bytes = std::move(bytes), encoding, before,
         percent = percent_](const CancelCheck& cancelled) {
            return load_text_again(bytes, encoding, before, cancelled,
                                   [&percent](int now) { percent->store(now); });
        },
        [this](std::shared_ptr<LoadedText> loaded) { finish(std::move(loaded)); },
        BackgroundPriority::Own);
}

DocumentLoader::~DocumentLoader() {
    if (soon_ != 0) {
        g_source_remove(soon_);
    }
}

// The callback may destroy this object, so it runs last, from a local copy.
void DocumentLoader::finish(std::shared_ptr<LoadedText> loaded) {
    timer_.stop();
    const auto finished = std::move(callbacks_.finished);
    finished(std::move(loaded));
}

void DocumentLoader::report() {
    const int now = percent_->load();
    timer_.start(progress_ms_, [this] { report(); });
    if (now != std::exchange(told_, now)) {
        callbacks_.progress(now);
    }
}

} // namespace vermilion
