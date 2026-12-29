// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What saving, closing and quitting need from the document pages and the window.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/document_list.h"
#include "core/text_format.h"

namespace vermilion {

// What reading the file back after the latest save found: Differs when it holds something else
// than the text, Unreadable also while there is no answer yet, Half after a save that stopped half
// way and left a part of each text in the file.
enum class ReadBack { None, Same, Differs, Unreadable, Half };

// The pages by document id, and the questions. The window's implementation reaches the pages
// through the tabs; the tests can use a recording fake. Every call comes from the main loop, and
// one for a document that has no page does nothing.
class SaveHost {
public:
    virtual ~SaveHost() = default;

    struct Page {
        bool saving = false; // from the start of a save until its file is read back
        bool busy = false;   // it loads, saves or is locked: it takes no save now
        // Another text is on its way into it, by a load or a merge that has read its file: that
        // soon ends by itself.
        bool loading = false;
        bool modified = false; // the text's own flag: it may be newer than the list's
        ReadBack read_back = ReadBack::None;
        std::uint64_t edits = 0; // another number whenever the text is another one
    };

    // Nothing for an id that has no page.
    virtual std::optional<Page> page(DocumentId id) const = 0;

    // Letters that an input method has not finished are put in: they are the person's text.
    virtual void settle_typing(DocumentId /*id*/) {}

    // How many places of a merge still wait for a choice.
    virtual std::size_t undecided(DocumentId id) const = 0;

    // Starts a save of the page's text (EditorPage::save()). Its end comes to
    // SaveController::on_saved().
    virtual void save(DocumentId id, const std::string& path, const TextFormat& format,
                      bool overwrite_changes, bool anywhere) = 0;

    // A Reopen as that is still reading the file is given up: the page keeps its text, and is free.
    virtual void give_up_reopen(DocumentId /*id*/) {}

    // The document has a new file: its colours are chosen anew by the name.
    virtual void guess_language(DocumentId id, const std::string& path) = 0;
    virtual void hide_banner(DocumentId id) = 0;
    virtual void refresh_tab(DocumentId id) = 0;
    virtual void select(DocumentId id) = 0;
    // Closes the tab, and the document leaves the list.
    virtual void close(DocumentId id) = 0;

    // A question with these buttons. The last one is the default and the answer when the question
    // is dismissed: Cancel, but for the message about a file left in pieces, whose one button leads
    // to Save As. on_answer gets the index of the chosen button; it never runs once the window is
    // gone.
    virtual void ask(const std::string& message, const std::string& detail,
                     const std::vector<std::string>& buttons,
                     std::function<void(int)> on_answer) = 0;

    // Save As asks for a name, beginning with the document's file or, for an untitled one, with its
    // title in the home folder. `chosen` gets the absolute path, or an empty text when no name was
    // chosen or it is no file of this computer; it never runs once the host is gone.
    virtual void choose_name(const DocumentRecord& record,
                             std::function<void(const std::string&)> chosen) = 0;

    // Takes the file out of the desktop's list of recent files, where a dialog may have put it.
    virtual void forget_recent(const std::string& path) = 0;
};

} // namespace vermilion
