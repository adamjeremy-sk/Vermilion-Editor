// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A search over one text: options, count and position, Find Next and Previous, Replace.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/pattern_walk.h"
#include "core/search_options.h"
#include "core/text_matches.h"
#include "flow/background_task.h"
#include "flow/glib_timer.h"
#include "flow/replace_run.h"
#include "text/edited_text.h"

namespace vermilion {

// What a Find Next or a Find Previous did.
struct FindResult {
    bool found = false;
    // True only when a match was found and the search had to run past the end of the text (Find
    // Next) or past its start (Find Previous) to find it. Never true when nothing was found.
    bool wrapped = false;
    // It takes longer than a moment, so nothing is selected yet: the match is selected when it is
    // known (set_on_found_later()), unless the text, the options or the selection change before.
    bool later = false;
    bool forward = true; // the direction
};

// What Replace did.
struct ReplaceResult {
    // True when the pattern or the replacement text is not valid (SearchSession::error(), or
    // replacement_error() of core/search_replacement.h): nothing was done.
    bool refused = false;
    // True when the selection was a match and it was replaced.
    bool replaced = false;
    // The match selected afterwards: the next one after the replacement, or, when nothing was
    // replaced, the next one after the selection.
    FindResult next;
};

// What a Replace All run did (SearchSession::end_replace_run).
struct ReplaceAllResult {
    // The number of matches replaced by all the slices of the run; 0 for a run that found nothing.
    std::uint64_t count = 0;
    // True when the run ended because the search gave up (SearchSession::gave_up()) rather than
    // because no match was left; the count then holds what was replaced before that.
    bool gave_up = false;
    // Another edit came in between: the run ended there.
    bool disturbed = false;
    // Where the cursor was when the run began, among the same characters (ReplaceRun::cursor()).
    int cursor = 0;
};

// What a search shows of itself on the screen, and what the screen knows and the text does not.
class SearchView {
public:
    virtual ~SearchView() = default;
    // The places to highlight, null for none. They are borrowed and stay until the next call,
    // which comes after every change of them.
    virtual void show_matches(const std::vector<TextMatch>* matches) = 0;
    // The parts of the text that are folded away, in order: nothing is found there.
    virtual std::vector<TextMatch> hidden() const = 0;
};

// A text to search, and what shows the search in it; both or neither.
struct SearchedText {
    std::shared_ptr<EditedText> text;
    std::shared_ptr<SearchView> view;
};

// The search that the Find and Replace windows run on one document's text. Where the matches are
// is settled by find_text_matches() (core/text_matches.h) for the whole text, and everything goes
// by that one list: the count, the position, Find, Replace and the highlights (SearchView).
// It is made on a worker thread, and again after an edit; the old list moves with the edit until
// then. Replace All (ReplaceRun) walks through the same matches. The session creates no widget and
// runs without a display. Everything runs on the main loop. The windows make one session per
// text; scrolling the view to a match is theirs (the session only selects it).
class SearchSession {
public:
    // Both are borrowed and must outlive the session. The search starts switched off (empty text).
    SearchSession(EditedText& text, SearchView& view);
    // Ends a Replace All run that is still active exactly as end_replace_run() does.
    ~SearchSession();

    SearchSession(const SearchSession&) = delete;
    SearchSession& operator=(const SearchSession&) = delete;

    // Replaces the options and starts a new scan of the text. Wrap-around is always on.
    void set_options(const SearchOptions& options);

    const SearchOptions& options() const { return options_; }

    // pattern_error() of the current options: why the regular expression does not compile.
    const std::optional<std::string>& error() const { return error_; }

    // True when there is something to look for: the text is not empty and the pattern, when
    // there is one, compiles.
    bool active() const { return search_enabled(options_) && !error_.has_value(); }

    // True while the text is still being scanned for the current options (the count is unknown).
    bool searching() const;

    // The number of matches: 0 when the search is not active, negative while searching().
    int count() const;

    // The number of the match that is exactly the current selection, counted from 1; 0 when the
    // search is not active or the selection is not a match (also with no selection); negative
    // while the position is still unknown.
    int position() const;

    // True when the search gave up because the regular expression needed too much work on this text
    // (PCRE2's match, depth or heap limit). What it had found before stays: Find goes through it,
    // and it is the count. Always false while the search is not active. Known when the scan has
    // ended, and at once after a search that met it.
    bool gave_up() const;

    // Whether a regular expression that finds no text matches places without any (`^`), which only
    // Replace All can fill. Known when the scan has ended.
    bool places_only() const;

    // Selects the next match, searching from the END of the current selection (from the cursor
    // when nothing is selected) and wrapping past the end of the text. The cursor is left at the
    // end of the match. When there is no match, or the search is not active, nothing changes.
    // Works at once, before the scan has finished, where that takes no longer than a moment; if
    // not, the result says `later`.
    FindResult find_next();

    // Selects the previous match, searching from the START of the current selection and wrapping
    // past the start of the text. The cursor is left at the start of the match. Otherwise like
    // find_next().
    FindResult find_previous();

    // If the current selection is exactly a match, replaces it with `replacement` (one undo step),
    // puts the cursor after the replacement and selects the next match as find_next() does;
    // otherwise only selects the next match. The next match is the next one of the text as it was
    // before (as with Replace All, however often Replace is pressed), and after the last one the
    // search goes on from the top. The replacement is literal
    // when regex is off; with regex on GLib's replacement syntax applies (\0 to \9, \n, ...).
    // Nothing happens, and `refused` is set, when error() has a value or
    // replacement_error(options(), replacement) has one. With the search not active (empty text)
    // the result is empty and nothing changes.
    ReplaceResult replace(const std::string& replacement);

    // Replace All in slices, so that the window stays alive while a very large text is worked on
    // (Adam, 2026-11-16: the library's own replace_all froze the window on a 50 MB file). A run
    // replaces the matches of the text as it was at its start, one by one, in text order
    // (ReplaceRun); it stops after every slice and is carried on by the caller from the main loop.
    // Whole document: from 0 to the number of characters of the text. The search is off until the
    // end, so nothing is highlighted and count() is 0. While
    // a run is active the caller must not edit the text, change the options or use any other
    // function of this session that changes the text or the selection (the Replace window locks the
    // document); the selection is left alone until the run ends.
    //
    // Starts a run over the characters from offset `from` up to offset `to` (offsets count
    // characters; both are clamped to the text). Opens ONE undo step that stays open until
    // end_replace_run(), however many slices and main-loop turns lie between. Returns false and
    // starts nothing when the run is refused: error() or replacement_error() has a value, the
    // search is not active, the clamped range is empty (from >= to), or a run is already active.
    bool begin_replace_run(const std::string& replacement, int from, int to);

    // True from a successful begin_replace_run() until end_replace_run() (or the destructor).
    bool replace_run_active() const { return run_ != nullptr; }

    // Replaces matches that lie wholly inside the range, in text order, and returns when one of
    // three things has happened: `max_matches` matches were replaced in this call (0 means no
    // limit); `deadline_us`, a time on the g_get_monotonic_time() clock in microseconds (0 means
    // none), has passed after a match; or no match is left, which sets `finished`. A slice that
    // stops at a limit leaves `finished` false even when it replaced the last match: the next slice
    // then replaces 0 matches and finishes. A slice that stops at its deadline while it still looks
    // for matches has replaced 0 too, and is not finished. Matches without a character (`^`) count,
    // except at the end of a range of whole lines. Without an active run it replaces nothing and
    // reports finished.
    ReplaceSlice replace_run_slice(std::uint64_t max_matches, std::int64_t deadline_us);

    // Ends the run: closes its undo step (the whole run is one Undo), and, when at least one match
    // was replaced, leaves the range, which now ends after the last replacement, selected with
    // the cursor at its end. Returns the number of matches replaced by all the slices. Without an
    // active run it does nothing and returns a count of 0.
    ReplaceAllResult end_replace_run();

    // Called on the main loop whenever there is a new count (a scan has finished, the search was
    // switched off) and whenever gave_up() may have changed. It may also be called from inside
    // set_options() and from inside any call that searches (find_next(), find_previous(),
    // replace(), replace_run_slice()). Replaces the previous callback; an empty function removes
    // it.
    void set_on_count_changed(std::function<void()> callback);

    // Called on the main loop with the end of a search whose result said `later`. Replaces the
    // previous callback; an empty function removes it.
    void set_on_found_later(std::function<void(const FindResult&)> callback);

    // How long Find, and a Replace, may hold the window while they look for a match.
    static constexpr std::int64_t kMomentUs = 500000;
    void set_moment_us(std::int64_t moment_us) { moment_us_ = moment_us; } // for the tests

private:
    // One Replace after another: the matches of the text as it was before the first of them.
    struct Plan {
        Plan(const SearchOptions& options, std::string text, std::size_t from)
            : walk(options, std::move(text), from) {}
        PatternWalk walk; // at the match that is replaced next
        int shift = 0;    // how much longer the text has become since
    };

    // Where a search goes on when it is known where the matches are.
    struct Later {
        bool forward = true;
        int start = 0; // the selection then
        int end = 0;
    };
    // The match that was looked for, or that it is not known yet.
    struct Next {
        std::optional<TextMatch> match;
        bool later = false;
    };

    void scan_soon(unsigned wait_ms);
    void scan();
    bool scan_at_once();
    void take(TextMatches made);
    FindResult find(bool forward);
    FindResult find_later(bool forward);
    void go_on_later();
    Next next_match(int at, bool forward);
    Next next_match_slowly(int at, bool forward) const;
    void select(const TextMatch& match, bool cursor_at_end);
    std::unique_ptr<Plan> plan_for(int start, int end);
    bool refuses(const std::string& replacement) const;
    void count_changed();
    void on_edit(int at, int removed, int added);

    EditedText& text_;
    SearchView& view_;
    std::unique_ptr<EditedText::Listener> listener_;
    SearchOptions options_;
    std::optional<std::string> error_;
    std::function<void()> on_count_changed_;
    std::function<void(const FindResult&)> on_found_later_;
    std::optional<Later> later_;
    std::vector<TextMatch> matches_; // of the text at the last scan, moved with the edits since
    bool known_ = true;              // no edit since, and no other options
    bool places_ = false;
    bool gave_up_ = false;
    bool replacing_ = false; // the edit is replace()'s own
    std::unique_ptr<Plan> plan_;
    std::unique_ptr<ReplaceRun> run_; // an active Replace All
    std::int64_t moment_us_ = kMomentUs;
    std::size_t moved_ = 0; // matches that edits have moved since the main loop last ran
    GlibTimer moved_soon_;
    GlibTimer soon_;
    std::unique_ptr<BackgroundScope> scope_; // the scan under way; last member: it goes first
};

} // namespace vermilion
