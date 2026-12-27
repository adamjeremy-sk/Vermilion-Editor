// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// --make-default and --revert-default without GIO: the types the editor takes over, the record of
// the user's earlier choices in state.ini, and what a revert puts back.

#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/default_choices.h"
#include "core/settings_file.h"

namespace vermilion {

// The types --make-default makes the editor the default for, in this order: plain text and empty
// files; C and C++; Python; shell scripts; Markdown, JSON, YAML and TOML; CMake and makefiles; logs
// and patches; Java, C#, Go, Rust, JavaScript, CSS, Perl, Ruby, Lua, PHP, SQL and XML; Meson,
// systemd units, READMEs and change logs. Each is shared-mime-info's own name for the type (not an
// alias) and, but for empty files, a kind of text/plain. Shell scripts stand under two names:
// shared-mime-info 2.5 calls them text/x-shellscript and keeps the older name as an alias, and a
// default is looked up under the name of the system's own version alone. Not HTML, SVG, CSV or
// .desktop launchers, which other programs open.
inline constexpr std::array<std::string_view, 34> kDefaultTypes = {
    "text/plain",
    "application/x-zerosize",
    "text/x-csrc",
    "text/x-chdr",
    "text/x-c++src",
    "text/x-c++hdr",
    "text/x-python",
    "text/x-python3",
    "application/x-shellscript",
    "text/x-shellscript",
    "text/markdown",
    "application/json",
    "application/yaml",
    "application/toml",
    "text/x-cmake",
    "text/x-makefile",
    "text/x-log",
    "text/x-patch",
    "text/x-java",
    "text/x-csharp",
    "text/x-go",
    "text/rust",
    "text/javascript",
    "text/css",
    "application/x-perl",
    "application/x-ruby",
    "text/x-lua",
    "application/x-php",
    "application/sql",
    "application/xml",
    "text/x-meson",
    "text/x-systemd-unit",
    "text/x-readme",
    "text/x-changelog",
};

// The name in state.ini (a name never changes): the record --make-default keeps for
// --revert-default, in the program's own group (core/last_tabs.h).
inline constexpr const char* kStatePreviousDefaults = "previous_defaults";

// One line of the record: a type the editor took over and the program the user had chosen for it.
struct PreviousDefault {
    std::string type;
    // The desktop IDs of the user's earlier choice, the first one first and with ";" between them,
    // as mimeapps.list has them; empty when they had chosen none. Before 0.9.1 it was the first
    // alone.
    std::string desktop_ids;
};

inline bool operator==(const PreviousDefault& a, const PreviousDefault& b) {
    return a.type == b.type && a.desktop_ids == b.desktop_ids;
}

// The record, in the order of kDefaultTypes when --make-default wrote it.
using PreviousDefaults = std::vector<PreviousDefault>;

// The record's text: one line per entry, the type alone or the type, a space and the desktop IDs;
// the lines joined by line feeds, with none after the last. No entries give an empty text.
std::string format_previous_defaults(const PreviousDefaults& record);

// The record from its text: a line's type runs to its first space, and the desktop IDs are the rest
// of the line (empty when there is no space). An empty line, a line that starts with a space, and
// a line whose type came earlier are dropped.
PreviousDefaults parse_previous_defaults(const std::string& text);

// Reads the record kept in `group` of `file` (already load()ed). A missing group or key, or a file
// that is Missing or Damaged, gives no entries.
PreviousDefaults load_previous_defaults(const SettingsFile& file, const char* group);

// Remembers `record` in `group` of `file` (set_string of its text; the caller calls save()). The
// group's other keys are not touched; an empty record gives an empty value.
void store_previous_defaults(const PreviousDefaults& record, SettingsFile& file, const char* group);

// The record --make-default keeps, from the record of an earlier run (`earlier`) and the user's
// choices `now`, read before anything changes: one entry per type of kDefaultTypes, in that order.
// Where the user's first choice is a program other than `own_id`, their whole list. Where it is
// `own_id` already, what `earlier` has for the type, so that a second run does not take the first
// one's doing for the user's; without such an entry it is the user's own doing, and their list.
// Where the user has no choice, none.
PreviousDefaults record_before_make_default(const PreviousDefaults& earlier,
                                            const DefaultChoices& now, const std::string& own_id);

// One thing --revert-default does.
struct RevertStep {
    enum class Action {
        PutBack, // make `desktop_ids` the user's choice for `type` again
        Remove, // take the editor out of the user's choice for `type`: the system's default applies
    };
    std::string type;
    Action action = Action::Remove;
    // The list put back; empty for Remove.
    std::string desktop_ids;
};

inline bool operator==(const RevertStep& a, const RevertStep& b) {
    return a.type == b.type && a.action == b.action && a.desktop_ids == b.desktop_ids;
}

// What --revert-default does, from the record and the user's choices `now`, in the order of
// kDefaultTypes. Nothing for a type whose first choice is not `own_id` (the user has chosen
// another program since, or none). PutBack for a type whose record names `own_id`, or a program
// that `installed` says is still there; Remove for the rest. `installed` is asked only about such
// recorded programs, up to the first one that is there.
std::vector<RevertStep> plan_revert(const PreviousDefaults& record, const DefaultChoices& now,
                                    const std::string& own_id,
                                    const std::function<bool(const std::string&)>& installed);

// The text of the user's mimeapps.list once --revert-default has taken the steps of plan_revert,
// in their order. PutBack makes the recorded program the type's default (with_default); Remove
// takes `own_id` out of the type's default (without_default). Either way `own_id` is taken out of
// the type's added associations (without_association), since GIO falls back to that list when a
// type has no default. Types without a step are not touched. No steps give the text as it is.
// nullopt when the text is not a key file.
std::optional<std::string> apply_revert(const std::string& mimeapps_text,
                                        const std::vector<RevertStep>& steps,
                                        const std::string& own_id);

// What the user had said about `own_id` itself, apart from the defaults: where it stood in the list
// of a type's added or removed associations.
struct PreviousAssociation {
    std::string type;
    bool removed = false; // the list of kRemovedAssociationsGroup, not of kAddedAssociationsGroup
    std::string desktop_ids; // the whole list, as in PreviousDefault
};

// The name in state.ini, beside kStatePreviousDefaults; since 0.10.0.
inline constexpr const char* kStatePreviousAssociations = "previous_associations";

// One line for each: "added" or "removed", a space, the type, a space, the list. Any other line is
// dropped.
std::string format_previous_associations(const std::vector<PreviousAssociation>& record);
std::vector<PreviousAssociation> parse_previous_associations(const std::string& text);

// Those of `mimeapps_text` that hold `own_id`, for the types of kDefaultTypes. A type of
// `earlier`, the record of the defaults before this run, has been through --make-default already,
// which adds `own_id` and takes a refusal away: where it is added now, what `known` has for the
// type stays; where it is refused, or in neither list, the person has said so since.
std::vector<PreviousAssociation>
associations_before_make_default(const std::string& mimeapps_text, const std::string& own_id,
                                 const PreviousDefaults& earlier = {},
                                 const std::vector<PreviousAssociation>& known = {});

// The text after apply_revert() with these lists as they were, for every type of `defaults`, the
// record of the same run: also where the person has chosen another program since, for which
// apply_revert() does nothing. A list that has changed otherwise since only gets `own_id` again, at
// its end; a refusal that is newer than the run stays. nullopt when the text is not a key file.
std::optional<std::string> restore_associations(const std::string& mimeapps_text,
                                                const std::vector<PreviousAssociation>& record,
                                                const PreviousDefaults& defaults,
                                                const std::string& own_id);

// The text of the user's mimeapps.list once --make-default has made `own_id` the default of each
// type of kDefaultTypes, in that order, as GIO did (LB-8): `own_id` alone as the type's default
// (with_default), at the end of the type's added associations unless it is there already
// (with_association), and out of its removed associations (without_removed_association).
// Comments, other groups and other types stay, and a second run gives its text back unchanged.
// nullopt when the text is not a key file.
std::optional<std::string> apply_make_default(const std::string& mimeapps_text,
                                              const std::string& own_id);

// How many types of kDefaultTypes GIO gives as `own_id` once apply_make_default's text is the
// user's mimeapps.list. `desktop_lists` holds the choices of the user's desktop-specific files
// (desktop_mimeapps_names, each read with read_default_choices), in order: GIO reads them first.
// For each type, the IDs these lists give it are taken in order, and the first that is `own_id`, or
// that `installed` says is there, decides; when none decides, the type has `own_id`. `installed`
// is asked only about IDs other than `own_id` that come before the decision.
int defaults_after_make_default(const std::vector<DefaultChoices>& desktop_lists,
                                const std::string& own_id,
                                const std::function<bool(const std::string&)>& installed);

} // namespace vermilion
