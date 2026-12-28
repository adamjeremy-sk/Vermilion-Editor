// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Replace All in several open documents: how many matches each has, which are wanted, and the work.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/document_list.h"
#include "core/search_options.h"
#include "flow/background_task.h"
#include "flow/debounce_timer.h"
#include "flow/replace_run.h"
#include "text/edited_text.h"

namespace vermilion {

// Adam, 2026-12-27 (LB-75): the matches of every open document are counted first, and when more
// than one has any, a list of them asks which are meant. Then they are replaced in one document
// after the other, in slices as ReplaceController does it. Nothing is saved, and each document has
// one step of Undo of its own. What cannot be edited is left out and named; a Cancel keeps what was
// done and says where. Main loop only.
class ReplaceInTabs {
public:
    struct Tab {
        DocumentId id = 0;
        std::string name; // as it is shown
        std::string path; // as it is shown; empty for a document without a file
        std::shared_ptr<EditedText> text;
        bool editable = true; // neither read-only nor busy
        bool loading = false; // its text is not whole yet
    };
    struct Counted {
        Tab tab;
        std::uint64_t matches = 0;
    };

    // What it needs from the window. No tab may be closed while active(), and cancel() comes first.
    struct Host {
        // The open documents, in the order of their tabs.
        std::function<std::vector<Tab>()> tabs;
        // Asks which of these are meant, and then calls replace() or cancel().
        std::function<void(const std::vector<Counted>& found)> choose;
        // Locks a document for the work, or lets go of it again. False when that cannot be done:
        // it began to be loaded or saved a moment ago.
        std::function<bool(DocumentId)> lock;
        std::function<void(DocumentId)> unlock;
        // status() is another one.
        std::function<void()> progress;
        // It is over, and active() false: with what there is to say of it.
        std::function<void(const std::string& message)> done;
    };

    ReplaceInTabs(Host host, std::unique_ptr<DebounceTimer> timer);
    ~ReplaceInTabs(); // ends the work without a word

    ReplaceInTabs(const ReplaceInTabs&) = delete;
    ReplaceInTabs& operator=(const ReplaceInTabs&) = delete;

    // Counts, and goes on by itself. `options` have a text and no pattern_error(), and
    // `replacement` no replacement_error(). Nothing happens while active().
    void start(const SearchOptions& options, const std::string& replacement);
    // The answer to Host::choose.
    void replace(const std::vector<DocumentId>& wanted);
    void cancel();

    bool active() const { return step_ != Step::Idle; }
    // "Searching…", nothing while it asks, then "Replacing: 1,204 of about 15,310".
    std::string status() const;

private:
    enum class Step { Idle, Counting, Choosing, Replacing };
    // The document that is worked on.
    struct Work {
        Tab tab;
        std::unique_ptr<ReplaceRun> run;
        std::unique_ptr<EditedText::Listener> changes;
    };

    void count_next();
    // What a look through a text found.
    struct Count {
        std::uint64_t matches = 0;
        bool gave_up = false; // the pattern was too costly for all of it
    };
    static Count count_matches(const SearchOptions& options, std::string text,
                               const CancelCheck& cancelled);
    void counted(Count count);
    void work_on_next();
    void slice();
    void end_work();
    void finish(bool stopped);
    std::string outcome(bool stopped) const;

    Host host_;
    std::unique_ptr<DebounceTimer> timer_;
    Step step_ = Step::Idle;
    SearchOptions options_;
    std::string replacement_;
    std::vector<Tab> tabs_;      // that are still to be counted or worked on, the next one last
    std::vector<Counted> found_; // that have a match
    std::vector<std::string> left_out_;
    std::vector<std::string> changed_;
    std::vector<std::string> costly_; // where the pattern was given up
    std::uint64_t total_ = 0;
    std::uint64_t replaced_ = 0;
    bool disturbed_ = false;
    std::optional<Work> work_;
    std::unique_ptr<BackgroundScope> counting_; // last member: it goes first
};

} // namespace vermilion
