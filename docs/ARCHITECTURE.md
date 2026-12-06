# ARCHITECTURE.md: Vermilion Editor
**Status**: rewritten 2026-11-05 for the greenfield plan; section 7.10 (window, look, the light program) added 2026-11-10, 7.11 (crash recovery) and 7.12 (three programs) 2026-11-11, the store paragraph of 7.11 2026-11-12; 7.6 (the agent) revised 2026-11-13 for a local-first scope and 2026-11-14 for the thirteen-tool set, staged edits and per-hunk revert. On 2026-11-17 the diff engine and the DiffView moved to the editor base (gate M2.6), the milestones M5 and M6 swapped numbers (M5 is the agent core, M6 the ctxmon UI) and versions were tied to milestones (the agent core is 0.3.0; roadmap, Versions). On 2026-12-01 the M2.6 docs sweep added "Diff as built" to 7.1, the one exception to "no custom drawing code" to 7.10 and the note on 7.9. On 2026-12-02 the light editor became the first release (v0.1.0, at the end of M2), and auto-indent, bracket matching, spell checking (libspelling) and printing joined M2 (sections 2 and 6, 7.10, 7.12); the light program's gate, M2.7b until then, became M2.11. On 2026-12-03 the M2.7 docs sweep rewrote "Start state and closing" in 7.10 (the start size and the start choice as built; the last tab closed leaves the window open in both editors) and brought sections 2, 7.11, 7.12 and 8 into line; the same day the M2.7c docs sweep added File → Open Recent ("Open Recent as built" in 7.10, with 4, 7.12 and 8), and the M2.7d docs sweep replaced the vendored xxHash with `vh64`, our own file hash ("File hash as built" in 7.1, with 4, 6, 7.6 and 9); the M2.8 docs sweep wrote the Settings window's two-column layout and two rules into 7.10 ("Settings window") and 7.1 ("Settings as built"). On 2026-12-04 Adam removed spell checking and printing from M2 (sections 2 and 6, 7.10, 7.12), so the light program's gate became M2.9 and M2.10 the README with the wiki, and took git integration and a plugin system off the after-1.0.0 plan (section 2). The same evening the distribution talk decided how v0.1.0 ships, where the programs' code lives and the light editor's menus and desktop entry (sections 4, 7.10, 7.12 and 10; gates M2.9, M2.9b and M4.6). Sections marked *Decided* are Adam's decisions; *Proposed* sections are the Orchestrator's recommendations awaiting Adam; menu items and shortcuts in 7.10 that are not built yet are marked as such (audit of 2026-11-21); names marked *(name proposed)* are placeholders fixed at the gate that creates them. On 2026-12-05 section 7 moved to `docs/feature-designs.md` (Adam).

## 1. What this is  *(Decided)*
Vermilion Editor is a native Linux text and code editor written in C++17 on GTK 4 and GtkSourceView 5, with a built-in AI agent, a project build system integration, a debugger and a terminal. It is released under GPL-3.0-or-later. Target system: Ubuntu 24.04 (GTK 4.14, GLib 2.80, gdb 15.1). Linux only. It ships as three programs: the light editor `vermilion`, the IDE `vermilion-ide` and the model monitor `ctxmon` (7.12).

## 2. Decisions in force  *(Decided)*
| Topic | Decision |
|---|---|
| Language | C++17. GTK 4 and GLib are used through their plain C APIs. No gtkmm, no libadwaita, no language bindings, no vendor SDKs. |
| Wrapper rule | Nothing that exists only to wrap another API: talk to the thing directly (C API, subprocess, or wire protocol). Libraries that provide a widget or a service (GtkSourceView, VTE, libsoup, json-glib) are allowed. |
| Licence | GPL-3.0-or-later. Every source file starts with `// SPDX-License-Identifier: GPL-3.0-or-later` and `// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)`. |
| Editor widget | GtkSourceView 5 (syntax, line numbers, gutter marks, search, undo, style schemes). No custom text engine. |
| Build system of Vermilion | CMake, system packages through pkg-config. |
| Platform | Linux, Wayland and X11 through GTK. English UI only. No telemetry. |
| Process | Gate system (AI_ONBOARDING.md, AGENTS.md). Adam builds, tests and commits. |
| Application IDs | Three programs, three IDs: `io.github.adamjeremy_sk.Vermilion` (`vermilion`, the light editor), `io.github.adamjeremy_sk.VermilionIde` (`vermilion-ide`) and `io.github.adamjeremy_sk.Ctxmon` (`ctxmon`). Details: 7.12 (Adam, 2026-11-11). |
| Look and feel | One fixed classic Windows 2000 style from a single GTK CSS stylesheet with a light and a dark palette (Light, Dark, Follow system); system fonts, GTK's own title bar, no icons, no toolbar (keyboard first: every command is a menu item showing its shortcut), no custom drawing code (one narrow exception since M2.6: the diff panes paint their row colours, 7.10). Details: 7.10 (Adam, 2026-11-10). |
| Three programs | `vermilion` (light editor, a gedit replacement), `vermilion-ide` (the whole IDE) and `ctxmon` (model monitor) over one shared base. Details: 7.12 (Adam, 2026-11-11). Replaces the feather mode of 2026-11-10. |
| Agent scope | **Local first** (Adam, 2026-11-13): the agent talks to a local llama.cpp server through the OpenAI-compatible API, and that is the whole of v0.3.0. Other OpenAI-compatible servers work as a happy coincidence, not as a goal. Parked in `docs/ideas.md`: native Anthropic and Gemini adapters, an MCP client, key storage in the system keyring, context summarising, histogram diff, persisted change sets, one undo step per agent turn, `.rpm` packages (per-hunk Accept and Revert was un-parked on 2026-11-14); an MCP server is planned for after 1.0.0 (next row). Details: 7.6. |
| Dropped | Macros, user-tool slots, column mode, bookmarks, templates, FTP, multi-cursor, theme system beyond GtkSourceView style schemes and the system dark mode, SSH, session restore beyond the last folder and the open file tabs (M2.7: no window size or position is remembered), indexed project search. Printing, dropped on 2026-11-05 and brought back on 2026-12-02, left the roadmap again on 2026-12-04 with spell checking; both wait in `docs/ideas.md` (Adam). |
| After 1.0.0 | An MCP server that lets outside agents use Vermilion's tools: planned for after 1.0.0-stable, parked in `docs/ideas.md` until then and not in the roadmap (Adam, 2026-11-29). Git integration and a plugin system, dropped from the first scope on 2026-11-05 and planned here from 2026-11-29, left this plan on 2026-12-04: git integration may come some day, unscheduled, and a plugin system will not be built (Adam; `docs/ideas.md`). |

## 3. The product  *(Decided)*
```
+------------------------------------------------------+------------------------+
| tabs: main.cpp | util.h | ...                        | Files | Agent | ctxmon |
|------------------------------------------------------|------------------------|
|                                                      | v project/             |
|   editor (syntax colours, line numbers,              |   v src/               |
|   breakpoint dots, current-line arrow)               |     main.cpp           |
|                                                      |     util.h             |
|                                                      |   CMakeLists.txt       |
|------------------------------------------------------|------------------------|
| Output | Problems | Terminal | Debug                  | Agent: chat, diff;     |
|   build log, clickable errors                        | ctxmon: server monitor |
+------------------------------------------------------+------------------------+
```
This is `vermilion-ide` (7.12); the light editor `vermilion` is the left-hand part alone, with no folder, panels or right-hand stack. One window, one opened folder at a time. Right-hand stack: **Files** (directory sidebar), **Agent** and **ctxmon** (model monitor) tabs. Bottom panel: Output, Problems, Terminal (VTE, several tabs), Debug (stack, variables, breakpoints, watches). Above everything sits a menu bar (no toolbar); below everything a status bar (7.10).

## 4. Layers and layout  *(layers Decided; directories fixed at M0.2)*
Dependency direction: `ui -> agent -> core`; `ui -> core`; `ctxmon/core -> core`; `ui -> ctxmon/ui -> ctxmon/core`. From M2.9 the `ui` side is the editor base library `vermilion_editor` (`src/ui/`) plus one thin `main` per program in `src/apps/<program>/`, and `vermilion` reaches only `core` (7.12). Core, agent and ctxmon core never include GTK, Pango, GtkSourceView or VTE headers. GLib, GIO and json-glib are allowed there. Check: a grep of `src/core`, `src/agent` and `src/ctxmon/core` for `gtk/`, `gdk`, `pango`, `gtksourceview`, `vte` returns nothing.
| Library | Directory | Contents |
|---|---|---|
| `vermilion_core` | `src/core/` | **Built (M2.7d):** the document list, text scanner and encodings, line-ending and message texts, search options, replacement and Go to Line, the manual (parser, page history with Back and Forward, outline, text and table layout for a given width, search and result rows), the external-change policy and file hashing (`vh64`, our own; 7.1, "File hash as built"), the settings file with its keys and the editor look, the start settings (the start choice, the window size fitted to the screens), the tabs of the last quit in `state.ini` and their reopen plan (7.10, "Start as built"), the recent files of File → Open Recent (7.10, "Open Recent as built"), the command-line open queue (with a mark per file: whether it goes on the recent list), crash recovery (store, tracker, offer), the diff (engine, rows and folds, the sides and their limits, the job and its messages, the `--diff` arguments; 7.1, "Diff as built"), logging and `Result`. **Planned:** permission engine (presets, rules, hard guards), settings and project-file models, build presets and problem matchers, DAP client state machine (transport injected), slash-command and gate-template engine, cost calculator, chat archive. |
| `vermilion_agent` | `src/agent/` | the provider interface with one OpenAI-compatible adapter (for llama.cpp), the agent loop and the tool registry. HTTP through libsoup 3 behind an injectable transport so tests use a fake. |
| editor base and programs | `src/ui/` (the library `vermilion_editor`) and `src/apps/<program>/` *(decided 2026-12-04, Adam; split at M2.9)* | Until M2.9 everything is in one executable, `vermilion`. From M2.9 a static library, `vermilion_editor`, holds the window, document tabs, editor view, open and save, status bar, recovery, search, the diff view, settings and help window, and `vermilion` is a thin `main` over it in `src/apps/vermilion/`; code only one program uses lives in that program's folder (`src/apps/vermilion-ide/` from M3.0, `src/apps/ctxmon/` from M6.6). From M3.0 the `vermilion-ide` executable adds the directory sidebar, bottom panels, terminal, agent tab and setup dialog, debugger panels and the ctxmon tab (hosting the cards from `src/ctxmon/ui`). A small helper layer (`src/ui/gtkx/`: GObject reference pointer, signal connection by lambda, string conversion) sits under all of it. |
| `vermilion_ctxmon_core` *(name proposed, fixed at M1.0)* | `src/ctxmon/core/` | ctxmon logic, UI-free: log token and timing parsing, request history, `/slots` and `/props` parsing, live speed, server state and warnings, graph geometry, VRAM readers. Pure functions on text, JSON strings and file trees; the I/O that feeds them comes in M2. |
| ctxmon UI | `src/ctxmon/ui/` | (M6) The server cards and graphs shared by the ctxmon tab in `vermilion-ide` and the standalone `ctxmon` executable, whose `main` is in `src/apps/ctxmon/`. |
| tests | `tests/`, `tests/ctxmon/` | GoogleTest, one test file per module. Core, agent and ctxmon tests need no display; ctxmon tests take their expected values from the Python oracle (M1.0). Each UI area has a test program of its own, whose display tests skip themselves without a display; CI runs them under Xvfb since M2.6 (step 14b). UI is kept thin, and what tests cannot see is checked by hand. |

Repository checks live in `tools/` and run as ctest tests with every test run: `check_sources.sh` (`SourceCheck.Repo`: SPDX and copyright header, purpose comment, file size per AGENTS.md rule 16) and `check_format.sh` (`Format.Check`: `clang-format --dry-run --Werror` on every `.cpp` and `.h`; skipped when clang-format is missing).

## 5. Conventions  *(Decided 2026-11-05 as part of the language decision; details Proposed)*
- **Errors:** no C++ exceptions in project code. An exception escaping through a GTK callback is undefined behaviour. Use `std::optional` or a small `Result<T>` type; at the GTK boundary use `GError`. Compile with `-fno-exceptions` where the dependencies allow it.
- **Memory:** RAII only. Smart pointers or the `gtkx` helpers for GObject references; no raw `new`/`delete`/`g_free` outside the helpers.
- **Threading:** the GLib main loop plus async I/O (`GSubprocess`, libsoup async API, `GTask`) for network, builds, debugger and monitors. Worker threads only for pure data work (heavy computation such as large diffs, and the start-up warm-up below), started through `BackgroundScope` (`src/ui/background_task.h`, M2.5b step 6d0), a wrapper over `GTask`. Widgets are touched from the main thread only. The main loop is never blocked.
- **Start-up and background loading (Adam, 2026-11-24):** the program must be nearly instant to use. Start-up builds only what the first window draws: the window, menus, stylesheet and palette, settings, the names in the recovery folder, and the document on screen (the IDE also lists the top level of the last folder). Everything else is prepared after the window is shown and the first document has loaded: pure data (reading, parsing, indexes; `core/` code without GTK) on a worker thread at low priority, GTK work (building a window, loading a language) in small idle slices on the main thread, and anything with side effects (terminal, debugger, agent connection, model monitor) only when the person asks. Prepared data belongs to the application and stays for the session. A warm-up is added only for something small or very likely to be used, and one for something slow only when a pause of about 50 to 100 ms on first use has been measured. A pane reached before its data is ready opens at once and shows "Loading...". No splash window and no progress bar: one is considered only if a measured start takes 5 seconds or more, and then a status-bar message comes first. M2.9 measures the time until the window is visible and typing works, with and without the warm-ups. **Built (M2.5b):** the first warm-up is the manual: `ManualLibrary` (`src/ui/manual_library.*`, owned by `main.cpp`) reads and parses it in a `BackgroundScope` job started when the main loop is first idle after the window is shown, and the Help window shows "Loading..." until it is ready. Open point for M2.9: a thread in the idle scheduling class gets no processor while every core is busy, so under full load Help could wait; if that is seen, Help opened early reads the manual on the main thread.
- **Paths and data:** `std::filesystem` or GIO. XDG locations for config, data, cache and state. Text is UTF-8; encoding and line endings are explicit at file boundaries.
- **Style:** `clang-format` (`.clang-format` committed at M0.2: LLVM base, indent 4, 100 columns; enforced by ctest `Format.Check`), warnings as errors (`-Wall -Wextra -Werror`), `clang-tidy` where cheap, ASan and UBSan builds run by Adam on request.
- **Size and shape:** one responsibility per file; a source file over 300 lines is reviewed, over 500 is split (tests and data tables 500 and 800); functions over 50 lines are flagged; UI is one widget or panel class per file pair and `window` only assembles panels. Details: AGENTS.md rule 16.
- **Regular expressions:** GLib's `GRegex` (PCRE2: lookbehind, named groups, no exceptions), part of GLib and allowed in every layer; `std::regex` is not used (Adam, 2026-11-07). Later users: ctxmon parsing (M1), editor search (M2.3), problem matchers (M4.4).
- **Identity stability:** never rename config keys, JSON fields, file formats, command names or IDs when only display text changes.

## 6. Dependencies  *(Decided; versions are those of Ubuntu 24.04)*
| Need | Library | Ubuntu package |
|---|---|---|
| UI | GTK 4 | `libgtk-4-dev` |
| Editor widget | GtkSourceView 5 | `libgtksourceview-5-dev` |
| JSON | json-glib | `libjson-glib-dev` |
| HTTP, SSE | libsoup 3 | `libsoup-3.0-dev` |
| Terminal | VTE (GTK 4) | `libvte-2.91-gtk4-dev` |
| Tests | GoogleTest | `libgtest-dev` |
| Display tests without a desktop (CI only, M2.6) | a virtual X server and a session bus of their own | `xvfb`, `dbus-daemon` (and `libgl1-mesa-dri`) |
| Icon rendering (build only; the program does not need it) | `rsvg-convert` | `librsvg2-bin` |
| Tooling | CMake, pkg-config, clang-format, clang-tidy | `cmake pkg-config clang-format clang-tidy build-essential` |
All are LGPL-style or permissive and compatible with GPL-3. New dependencies need Adam's decision.

## 7. Feature designs  *(moved to `docs/feature-designs.md`, Adam, 2026-12-05)*
The feature designs live in `docs/feature-designs.md` under the same numbers, so a reference such as "ARCHITECTURE.md 7.12" leads there. They are read when a gate touches their area, not at the start of a session (AI_ONBOARDING.md 6.1). What each section holds:
- 7.1 Editor: open and save, search and replace, external changes, the command line, settings, the diff and the file hash, each as built.
- 7.2 Directory sidebar; 7.3 Build; 7.4 Terminal; 7.5 Debugger: the scope of M3, M4 and M7.
- 7.6 Agent: providers (local first), the setup dialog, the tools, staged edits, context, permission presets, chat, slash commands and the gate framework, cost.
- 7.7 ctxmon (model monitor); 7.8 Project file; 7.9 not used.
- 7.10 Window, look and the light program: look, fonts and icons, commands, menus, status bar, tabs, the start, search windows, shortcuts, the Settings window, the manual.
- 7.11 Crash recovery: where, when, the start-up question, the recovery file.
- 7.12 Three programs: one base and thin programs, settings, names, icons, the first release, the desktop entry, how it ships.

## 8. Configuration and data locations  *(Proposed names)*
| What | Where |
|---|---|
| Application settings (key file, shared by `vermilion` and `vermilion-ide`; keys: `[appearance] colour_mode`, `highlight_current_line`; `[editor] font`, `tab_width`, `auto_indent`, `highlight_matching_brackets` (M2.8); `[files] confirm_large_reload`, `long_line_limit`, `on_start` (`blank_page` or `reopen_tabs`, M2.7); `[window] start_maximized`, `width`, `height` (M2.7)) | `$XDG_CONFIG_HOME/vermilion/settings.ini` |
| The file tabs of the last quit and the recent files (key file, M2.7 and M2.7c; a group per program, `[light]` and later `[ide]`, named as its recovery folder; `tabs`: the files' `file://` URIs, one per line, since a key file must be UTF-8 and a path need not be; `active`: the place of the active tab, from 0; `recent`: the files of File → Open Recent, their `file://` URIs one per line, newest first, at most 6). The tabs are written at every quit and the recent files at every change of the list, both through `SettingsFile`, so the two editors keep each other's groups; a damaged file reopens nothing and gives an empty recent list, and it is kept as `state.ini.bad` the next time the file is written | `$XDG_STATE_HOME/vermilion/state.ini` |
| Agent endpoints, presets, rules (JSON; keys by reference only) | `$XDG_CONFIG_HOME/vermilion/agent.json` |
| Per-folder project settings | `<folder>/.vermilion/project.json`, `<folder>/PROJECT.md` |
| Chat archive | `$XDG_DATA_HOME/vermilion/chats/<folder>/` |
| Snapshots for revert | `$XDG_CACHE_HOME/vermilion/snapshots/` |
| Request log | `$XDG_STATE_HOME/vermilion/requests.log` |
| Editor colour scheme files for GtkSourceView (`styles/vermilion-classic.xml` and, since M2.5, `vermilion-classic-dark.xml`: copies written on first use from the program's resources, so that GtkSourceView can find them by name; since M2.6 they also hold the diff window's row colours) | `$XDG_CACHE_HOME/vermilion/styles/` |
| Crash-recovery copies (mode 0700 folder, 0600 files) | `$XDG_STATE_HOME/vermilion/recovery/<program>/` (`light` or `ide`) |
| API keys | not stored by Vermilion: `agent.json` holds an `env:NAME` reference (keyring parked, 7.6) |
GSettings is not used (it needs installed schemas). Nothing is written next to the executable.

## 9. Do not touch
- `opencode.json` and `~/.jetbrains/` (the coding agent's harness).
- `res/vedt/` (Vermilion's own artwork: icon, small icon, logo), except when Adam replaces an asset.
- `LICENSE` (GPL-3 text) and the copyright headers.
- `.idea/` and `cmake-build-*/` are per-user and never committed.

## 10. Open items
- Names of the configuration files and JSON schemas (decided when each is first written; config-format work is plan-first, AGENTS.md rule 10).
- Whether gdb's DAP is solid enough (spike at the debugger milestone).
- Provider details: usage-on-stream support, tool-call formats (checked at the provider gate).
- Packaging for the IDE and `ctxmon` (7.12, "How it ships", decided for the light editor on 2026-12-04): how the `.tar.gz` and `install.sh` offer three programs is settled at M9; the snap's classic confinement is requested at M4.6.
- Agent shell confinement (Bubblewrap) as a later hardening step.
