<p align="center">
  <img src="res/vedt/vermilion-icon.svg" width="160" alt="Vermilion Editor icon">
</p>

<h1 align="center">Vermilion Editor</h1>

<p align="center"><em>A small IDE for small people</em></p>

<p align="center">
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml"><img src="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://hub.xerj.org/contributors/adamjeremy-sk"><img src="https://hub.xerj.org/contributors/adamjeremy-sk/badge.svg" alt="XERJ Corpus Hub contributor"></a>
</p>

<p align="center">
  <strong>Progress</strong>: <code>██████░░░░░░░░░░░░░░</code> 34% of the work to 1.0 · M0 and M1 done · M2 (Editor) 97% done, 2 gates to go (<a href="docs/roadmap.md">roadmap</a>)
</p>

<p align="center">
  A native Linux code editor with a built-in AI agent, build and debug support, and a live model monitor.<br>
  C++17 &middot; GTK 4 &middot; GtkSourceView 5 &middot; GPL-3.0-or-later
</p>

> **Status: pre-alpha.** It opens, edits and saves files, finds and replaces text, recovers documents after a crash,
> reloads files that change on disk, opens files given on the command line or by a file manager's "Open with", has a
> Settings window with Light, Dark and Follow system colours, a Help window with contents and search, and a Compare
> window that shows a document beside its file on disk (or two files, with `vermilion --diff`). The window opens at the
> size set in Settings, or maximized, and can reopen the tabs of the last quit; File → Open Recent lists the last six
> files opened.
> It is not ready for daily use, and everything marked "Planned" is a plan. See [Status](#status).
> The first release, v0.1.0, will be the light editor `vermilion` alone, at the end of M2.
> Latest: M2.9b, the packages: a PPA for Ubuntu 24.04, 26.04 and 26.10 (see [Installing](#installing)), a release
> workflow for a `.deb`, a `.tar.gz` and the source, and `vermilion --make-default`. Next: M2.10, a shorter README and a
> wiki. 2258 tests.

<p align="center">
  <img src="res/github/vermilion-light.png" width="800" alt="Vermilion Editor 0.1.0~rc1: the main window, the Help window, the About dialog showing version 0.1.0~rc1, and the Compare window with its Find window">
  <br><em>The editor with its Help window, About, and the Compare window.</em>
</p>

---

## Contents
1. [What Vermilion Editor is](#what-vermilion-editor-is)
2. [How it compares](#how-it-compares)
3. [Status](#status)
4. [The window](#the-window)
5. [Planned features](#planned-features)
6. [The AI agent](#the-ai-agent)
7. [ctxmon (model monitor)](#ctxmon-model-monitor)
8. [Project file](#project-file)
9. [Configuration and data](#configuration-and-data)
10. [Installing](#installing)
11. [Building](#building)
12. [Repository layout](#repository-layout)
13. [How the project is developed](#how-the-project-is-developed)
14. [Roadmap](#roadmap)
15. [Feedback](#feedback)
16. [Licence](#licence)

---

## What Vermilion Editor is
A text and source-code editor for Linux (Ubuntu 24.04 is the reference system), written in C++17 on GTK 4 and
GtkSourceView 5. It is for people who write code with an AI agent beside them and want one native window for the whole
loop: edit, ask the agent, review its changes, build, run, debug and watch the model that serves it.

- **Native and direct.** GTK 4 and GLib through their plain C APIs; no language bindings or vendor SDKs. The agent speaks
  the llama.cpp server's OpenAI-compatible HTTP API itself; builds and debuggers run as subprocesses.
- **A built-in agent.** It works through the editor's own tools, under permission presets you control.
- **Reviewable.** Every agent turn is a change set you can read side by side and revert.
- **Local first.** Built for a local llama.cpp server, with a monitor for it. Other OpenAI-compatible servers work, with
  a key taken from an environment variable.
- **Linux only.** Wayland and X11 through GTK. English interface. No telemetry.

---

## How it compares
Zed and Notepatra are two other code editors that pair editing with an AI agent. Vermilion is pre-alpha, so most of its
column is plans: the version in brackets is the release meant to bring each one, and "post 1.0.0" means after
1.0.0-stable (those plans wait in [`docs/ideas.md`](docs/ideas.md)).

| | Vermilion Editor | Zed | Notepatra |
|---|---|---|---|
| Stage | Pre-alpha, no release yet | Stable, 1.31 | 0.1.135 |
| Written in | C++17 | Rust | C++ and Rust |
| Interface | GTK 4 | GPUI, its own GPU toolkit | Qt 5 |
| Platforms | Linux | Linux, macOS, Windows | Linux, macOS, Windows |
| Licence | GPL-3.0-or-later | GPL-3.0-or-later, some parts Apache-2.0 | GPL-3.0 |
| Price | Free | Free; AI plans from $10 a month | Free |
| AI agent | Planned (0.3.0) | Yes | Yes |
| Local models | Planned (0.3.0), llama.cpp | Yes | Yes, Ollama and llama.cpp |
| Outside agents | Planned (post 1.0.0), through MCP | Yes, through ACP | Yes, through MCP |
| Diff view | Yes, side by side; `vermilion --diff` | Yes, split or unified; `zed --diff` | Yes, side by side, word-level highlights |
| Git | — | Yes | Yes |
| Terminal | Planned (0.4.0) | Yes | Yes |
| Debugger | Planned (0.5.0) | Yes | — |
| Plugins | — | Yes | Yes |
| Collaboration | — | Yes | — |
| llama.cpp monitor | ctxmon: logic built, window planned (0.4.0) | — | — |
| Telemetry | None | On by default, can be turned off | None |
| Made by | One developer | Zed Industries | One developer |

A dash (—) means the feature is not offered, or the project's own documentation does not mention it. Compiled on
2026-11-29 (the diff row checked again on 2026-12-01) from [zed.dev](https://zed.dev),
[Zed's repository](https://github.com/zed-industries/zed) and
[Notepatra's repository](https://github.com/singhpratech/notepatra).

---

## Status
M0 and M1 are done (the foundation and the ctxmon logic). M2, the editor, is under way: 19 of 21 gates. The latest,
M2.9b, packaged the light program `vermilion`: Debian packaging and a PPA that builds it for Ubuntu 24.04, 26.04 and
26.10 (release candidates `0.1.0~rc1` and `0.1.0~rc2` so far), CI on all three releases, a release workflow that drafts
a GitHub release with a `.deb`, a `.tar.gz` with its `install.sh`, the source, `SHA256SUMS` and build attestations,
`vermilion --version`, `--make-default` and `--revert-default`, an AppStream file and a manual page. 2258 tests, all
passing at the last commit. Everything after M2 is designed, not started. There are no releases on GitHub yet; the
first, v0.1.0, will be the light editor alone, at the end of M2. Next: M2.10, a shorter README and a wiki; then M2.11,
how to report a security problem and how to contribute.

### Where the work is
Each milestone's share of all the work to 1.0, from the size of its gates (sizes and how they are counted:
[`docs/roadmap.md`](docs/roadmap.md#progress)). The shares are rounded.

| Milestone | Share of all the work | Done |
|---|---|---|
| M0 Foundation | 4% | ✔ |
| M1 Model monitor logic | 5% | ✔ |
| M2 Editor | 26% | 97% |
| M3 Directory sidebar | 8% | – |
| M4 Build and run | 6% | – |
| M5 Agent | 25% | – |
| M6 ctxmon with the PC readings | 11% | – |
| M7 Debugger | 8% | – |
| M8 Costs, project file, gates | 5% | – |
| M9 Release | 3% | – |

### Built so far
Each row is one finished gate; the test count is the total after that gate.

| Gate | What it built | Tests |
|---|---|---|
| M0, foundation | CMake build, an empty window, the `Result` type, logging with secret masking, the `gtkx` helpers, repository checks for headers, file sizes and format | – |
| M1, ctxmon logic | `src/ctxmon/core`: log token and timing lines, server responses, server state with warnings at 80% and 95%, graph geometry, GPU memory; tested against the Python original and hardened against hostile input | 117 |
| M2.0, spikes | Large-file loading in GtkSourceView; the classic stylesheet with dark-mode detection (throwaway programs) | – |
| M2.1, main window | Menu bar, fixed-width tabs, status bar, close and quit questions; `DocumentList` in core | 131 |
| M2.1c, icon | Rendered from the SVG masters at every build; shown in About and by the desktop | 132 |
| M2.1d, CI | GitHub Actions builds and tests every push and pull request to `main` on Ubuntu 24.04 | 132 |
| M2.2, open and save | A core scanner decides encoding, byte-order mark, line endings and binary files; saving keeps them; Save, Save As, Encoding and Line Ending menus; a 38.9 MB file saves in 6.5 s | 205 |
| M2.2b, manual | Help → Index (F1); every `docs/manual/*.md` is compiled in; a Markdown-subset renderer and a page history | 259 |
| M2.2c, crash recovery | Edited documents are copied after you stop typing; after a crash the next start offers Recover, Discard or Decide Later | 482 |
| M2.3, search | Find, Replace and Go to Line windows; regular expressions; match counts; Replace All as one Undo step, sliced and cancellable on huge files (50 MB, 289,000 matches in about a minute); the current line is shaded | 715 |
| M2.4, external changes | A clean tab reloads by itself when its file changes; an edited or large tab shows a bar (Reload, Keep mine); a deleted file keeps its text; File → Reload from Disk (Ctrl+R); the one setting is kept in `settings.ini`; changes are detected by time, size and an xxHash | 970 |
| M2.4b, command line | `vermilion file1 file2 ...` opens every file in its own tab, also in a running window; a missing file is asked about on the terminal and created on a yes; folders are refused; `--help` | 1016 |
| M2.5, settings | Tools → Settings… (Ctrl+Comma): colour mode Light, Dark or Follow system (the whole window and the editor colours follow it, also when the desktop changes), highlight the current line, editor font, tab width 4 or 8, the large-file questions; OK, Cancel and Apply; saved in `settings.ini` | 1235 |
| M2.5b, Help window | The manual in a window with a Contents tree and a Search tab (match case, whole word, regex; highlights on every page; F3), Back, Forward and Hide; the page follows the window width in the system monospace font; the manual is read in the background after start | 1517 |
| M2.6, diff | The Compare window: Tools → Compare with Disk (Ctrl+D), the banner's Show diff, the recovery question's Compare and `vermilion --diff`; whole lines coloured, F3 between changes, both sides scroll together, unchanged lines folded, Refresh and Find; the comparison runs on a worker thread (anchors, then Myers between them). The editor now also colours files such as `CMakeLists.txt` and `Makefile` | 1888 |
| M2.7, start of the window | The main window opens at the size set in Settings (Starting window size, with Use current size), made smaller to fit the screen, or maximized (Start maximized); When Vermilion starts: a blank page, or the file tabs of the last quit in their order with the same tab active, skipped files named on the status bar; the last tab closed leaves the window open | 1987 |
| M2.7c, Open Recent | File → Open Recent: the last six files opened (by File → Open, the command line, Open Recent, or a new name given by Save As), newest first, kept in `state.ini`; a file that is gone is named and leaves the list; Clear Recent | 2053 |
| M2.7d, our own file hash | `vh64`, a 64-bit hash of Vermilion's own, in place of the vendored xxHash (XXH3) behind the same functions, with pinned values and mixing checks; `third_party/` and the BSD-2-Clause text deleted | 2058 |
| M2.8, auto-indent and the Settings layout | Auto-indent (on by default; Shift+Enter starts at the left edge) and bracket matching (off by default), two check boxes on the Editor tab; the three Settings tabs in two columns, every control at one x and as tall as a drop-down, with short labels | 2109 |
| M2.9, the light program | The editor code as the static library `vermilion_editor` and `vermilion` as a thin program over it, checked to link no VTE, libsoup, libsecret, agent or ctxmon code; a desktop entry for plain text and install rules (`cmake --install`); Help reads the manual at once when opened early; `Start:` and `Open:` timing lines under `G_MESSAGES_DEBUG=vermilion` | 2162 |
| M2.9b, packaging | Debian packaging and the PPA `ppa:adamjeremy-sk/vermilion` for Ubuntu 24.04, 26.04 and 26.10; CI on the three; a release workflow (a `.deb`, a `.tar.gz` with `install.sh`, the source, `SHA256SUMS`, attestations); the version from CMake; `--version`, `--make-default` and `--revert-default`; an AppStream file and a manual page; `CHANGELOG.md` | 2258 |

---

## The window
Vermilion ships as three programs: **`vermilion`**, the light editor (a gedit replacement: editor, tabs, search and
settings; no folder, panels or agent); **`vermilion-ide`**, the whole IDE; and **`ctxmon`**, the model monitor. The two
editors share one code base. The window drawn below is `vermilion-ide`.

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
One window, one opened folder. The right-hand stack has the directory sidebar (**Files**), the **Agent** and **ctxmon**
(which also exists as a standalone program). The bottom panel has build output, problems, terminals and the debugger
views. There is no toolbar: every command is a menu item that shows its shortcut.

Today (after M2.7) the window has the menu bar, tabs, the editor, the status bar, the search windows, the Settings
window, the Help window and the Compare window. The right-hand stack arrives with M3, the bottom panel with M4, the Agent tab with M5 and
the ctxmon tab with M6.

---

## Planned features
Rows marked Built exist today; everything else is a plan.

### Editor and IDE
| Feature | State | What it does |
|---|---|---|
| Tabs, open and save | Built (M2.2) | Line endings are detected and kept (LF for new files); the Line Ending button converts |
| Encodings | Built (M2.2) | UTF-8, else UTF-16 (with its mark), Windows-1252 or Latin-1; the Encoding button offers "Reopen as…" and "Save as…" |
| Safe saving | Built (M2.2) | Written beside the original, flushed, then swapped in, so a crash or a full disk never leaves half a file. Closing or quitting with edited documents asks Save, Close Without Saving or Cancel |
| Crash recovery | Built (M2.2c) | Edited documents are copied to recovery files; the next start offers Recover, Compare (M2.6), Discard or Decide Later, with the time of the copy and whether the file changed |
| Syntax highlighting | Built (M2.2, M2.5, M2.6) | GtkSourceView; the language is guessed from the file's name, whole names such as `CMakeLists.txt` and `Makefile` included; the classic scheme in light mode and a dark scheme in dark mode. Choosing the language by hand is not built |
| Classic Windows 2000 look | Built (M2.1, M2.5) | One stylesheet over the GTK theme, system fonts, square bevelled controls, in a light and a dark palette; the colour mode is a setting (Light, Dark, Follow system) |
| Keyboard first | Built (M2.1 to M2.3) | Gedit-style status bar, no toolbar, every command a menu item with its shortcut. Build and debug keys come with their features |
| Fixed-width tabs | Built (M2.1) | Close button at the right edge, an unsaved marker, drag to reorder; a tab is never closed on its own |
| Large files | Built (M2.2) | Loaded in the background, highlighting switched on afterwards: a 50 MB C++ file opens in about 4 s instead of 87. A binary file or a line over 350,000 characters asks "Open anyway / Cancel" |
| Manual inside the program | Built (M2.2b, M2.5b) | Help → Index (F1): the topics of `docs/manual` in a read-only Help window, with links |
| Search, replace, go to line | Built (M2.3) | Find (Ctrl+F), Replace (Ctrl+H), Go to Line (Ctrl+G, `line` or `line:column`); match case, whole word, regular expressions; match count; F3 and Shift+F3; Replace All is one Undo step |
| External changes | Built (M2.4) | A clean tab reloads by itself when its file changes (up to 10 MB); an edited or large tab shows a bar with Reload and Keep mine (and Show diff since M2.6, but not for a large file). A deleted file keeps its tab and text. File → Reload from Disk (Ctrl+R); "Do not ask again" is kept in `settings.ini` |
| Settings | Built (M2.5, M2.7, M2.8) | Tools → Settings… or Ctrl+Comma: colour mode (Light, Dark, Follow system), the current-line band, the editor font (the system monospace font unless you pick one), tab width 4 or 8, the large-file questions, from M2.7 the start settings and from M2.8 auto-indent and bracket matching; three tabs in two columns with short labels; OK, Cancel and Apply; the change shows at once, with no restart (the start settings at the next start) |
| Help window | Built (M2.5b) | A side pane with a Contents tree and a Search tab, Back, Forward and Hide, a status line for the search. The page uses the system monospace font and the program's own colours, wraps to the window width and zooms |
| Diff view | Built (M2.6) | The Compare window: a document against its file on disk (Tools → Compare with Disk, Ctrl+D, or the bar's Show diff), a recovery copy against its file, or `vermilion --diff FILE1 FILE2`. Side by side with coloured lines, F3 between changes, folded unchanged lines, Refresh and Find |
| Start of the window | Built (M2.7) | The window opens at the size set in Settings, made smaller to fit the screen, or maximized; no size or position is remembered (the desktop places the window). Settings can have it reopen the file tabs of the last quit, after any recovery question; files from the command line open instead |
| Open Recent | Built (M2.7c) | File → Open Recent, under Open…: the last six files opened, newest first, by name; a file that is gone is named on the status bar and leaves the list; Clear Recent. Vermilion's own list, kept in `state.ini` |
| Auto-indent and bracket matching | Built (M2.8) | A new line keeps the indentation of the line above (on by default; Shift+Enter starts at the left edge); the bracket beside the cursor and its partner are shaded when Settings → Editor says so (off by default) |
| The light program | Built (M2.9) | `vermilion`, a plain editor for quick edits and a replacement for gedit or Mousepad, and the first release (v0.1.0, at the end of M2). Its editor code is a library that the IDE will share. Installed, it is in the desktop's menu (Accessories) and in a file manager's "Open with" for text files |
| Packages | Built (M2.9b) | The PPA `ppa:adamjeremy-sk/vermilion` for Ubuntu 24.04, 26.04 and 26.10, and from v0.1.0 a `.deb`, a `.tar.gz` with `install.sh` and the source on each GitHub release (see [Installing](#installing)). `vermilion --make-default` makes it your default program for 33 types of text and source files; `--revert-default` puts your earlier choices back |

Known limits of search: Undo of a huge Replace All takes longer than the run, one enormous line with many matches can
slow the window, and there is no search history.

### Other parts
| Part | Version | What it will do |
|---|---|---|
| Directory sidebar | v0.2.0 | A right-hand tree (folders first, lazy loading), filter, hidden-files toggle, Sync, rename, delete to trash, copy, move, drag and drop, automatic refresh. Specified in [`docs/requirements/directory-sidebar.md`](docs/requirements/directory-sidebar.md) |
| Build, Output and Problems | v0.2.0 | Per-folder build and run commands in `.vermilion/project.json`, with presets for CMake, Make, Ninja, Cargo, Gradle and Bazel. Errors from gcc, clang, rustc and javac become a Problems list with clickable links |
| Terminal | v0.4.0 | A VTE terminal, built first inside ctxmon (M6.5). Terminal tabs in the editor's bottom panel are still open |
| Debugger | v0.5.0 | Debug Adapter Protocol, gdb's adapter first (C, C++, Rust): gutter breakpoints, continue and step, call stack, locals, watches. Not planned at first: attach, core dumps, remote debugging |

---

## The AI agent
Planned for v0.3.0; the design is in [`docs/feature-designs.md`](docs/feature-designs.md) section 7.6.

- **Provider.** A local llama.cpp server through the OpenAI-compatible API (start it with `--jinja` for tool calls). Other
  OpenAI-compatible servers work, but nothing else is built; other providers, MCP and keyring storage are in
  [`docs/ideas.md`](docs/ideas.md). Replies stream in and can be stopped.
- **Setup dialog.** On first use: base URL, the name of the environment variable that holds the API key if one is needed
  (Vermilion stores no key), model, a connection test and the permission preset. A local llama.cpp server fills in the model
  and context size and offers the ctxmon tab.
- **Tools.** Thirteen, all through the editor: read, search, edit, create, file operations, read-only git, build, tests,
  format, shell and ask-the-user. Agent edits stay unsaved and undoable until saved.
- **Reviewing.** Every turn is a change set in a side-by-side diff; a whole turn or a single hunk can be reverted. Files are
  snapshotted before the first edit, so revert does not depend on git. Changes made by shell commands are not tracked.
- **Chat.** `/clear` archives the conversation and starts fresh; `/history` opens archived chats; `/copy` copies the last
  output; messages and code blocks have Copy buttons. Slash commands are Markdown templates in `.vermilion/commands/`.
- **Gate framework.** `/gate <task>` builds a self-contained work prompt from your project file and the live tree, with a
  Copy button; `/audit` checks the report that comes back and gives a verdict. The templates are yours to edit.
- **Cost.** Enter prices per million tokens for any endpoint to see what the same work would cost on a paid model. No prices
  are shipped.

**Permission presets.**

| Preset | Edits | Shell | Network |
|---|---|---|---|
| **Restricted** (default) | ask each time | ask each time | model endpoints only |
| **Balanced** | free inside the folder | free, with a deny list (commit, push, destructive git, writes outside the folder) | model endpoints only |
| **Unrestricted** | free | free | free |
| **Custom** | your JSON rules | your JSON rules | your JSON rules |

Unrestricted needs a confirmation and shows a red badge. In every preset the agent cannot change its own preset or read
your API keys. Files such as `.env`, `*.pem`, `id_*` and `*secret*` are never sent to a remote endpoint. The status bar shows
whether the endpoint is local, on your network or remote, and a request log records what was sent (not the prompt text,
unless you turn that on).

---

## ctxmon (model monitor)
ctxmon is a live monitor for a running llama.cpp server, a native C++ port of Adam's `ctxmon`. Its logic is in
`src/ctxmon/core` (no GTK) and its window in `src/ctxmon/ui`. The Python original in
[`reference/ctxmon/`](reference/ctxmon/) is frozen: it supplies the expected values for the tests and is removed at gate
M6.1, after which the repository holds no Python.

It comes in two forms that share the same logic and cards:
- **Built in.** The **ctxmon** tab of `vermilion-ide`, next to Files and Agent.
- **Standalone.** The program `ctxmon`, with its own window. It needs no editor and no folder.

One card per server, several servers side by side:
- **Context.** Percentage and bar, with tokens used, total and free; exact (the request finished and the log confirms it)
  or an estimate (a request is still running).
- **Speed.** Generation speed (live while generating, otherwise the last request) and prompt-processing speed.
- **Graphs.** Context and speed over time.
- **Recent requests.** The newest finished requests: prompt and generated tokens, speeds, and the context size afterwards.
- **Warnings.** At 80% and 95% of the context, as a banner in the card and a desktop notification.
- **Terminal.** Shell tabs (VTE), so a server can be restarted without leaving the window.

Beside the server cards, one section shows this PC: CPU load and temperature, every GPU (load, temperatures, memory,
fan), the fans, RAM and swap, with "Move swap to RAM" and the swappiness setting (through a small helper that asks for
your password). It replaces the GPU memory line of the original.

It polls each server's `/slots` and `/props` endpoints and reads the server log (start the server with `--log-file`). It
talks only to your own servers and shows zeros when nothing is listening. Unlike the Python original it has no tray icon
(GTK 4 has none; notifications use `GNotification`) and no "time until full" estimate, which jumped with every change in
speed. Settings are remembered between runs.

---

## Project file
A project has two files in its folder (names provisional). `PROJECT.md` is a readable description of the purpose, layout,
conventions, decisions and state; the agent reads it first and helps keep it up to date. `.vermilion/project.json` holds the
build, run and debug configurations and per-project settings. **New Project** creates both from a wizard; **Open Folder** can
"Adopt as project", where the agent reads the tree and writes the first description.

---

## Configuration and data
Everything follows the XDG directories; nothing is written next to the executable. File names are provisional until the
gates that create them.

| What | Where |
|---|---|
| Application settings | `~/.config/vermilion/settings.ini` |
| Agent endpoints, presets and rules (JSON) | `~/.config/vermilion/agent.json` |
| Per-project settings | `<folder>/.vermilion/project.json`, `<folder>/PROJECT.md` |
| Chat archive | `~/.local/share/vermilion/chats/` |
| Revert snapshots | `~/.cache/vermilion/snapshots/` |
| Editor colour schemes, light and dark, which also hold the Compare window's colours (copies written on first use) | `~/.cache/vermilion/styles/` |
| Crash recovery copies | `~/.local/state/vermilion/recovery/` |
| The file tabs of the last quit, the recent files, and the default programs that `vermilion --make-default` replaced | `~/.local/state/vermilion/state.ini` |
| Your default program for each file type, which `--make-default` and `--revert-default` change | `~/.config/mimeapps.list` |
| Request log | `~/.local/state/vermilion/requests.log` |
| API keys | not stored: `agent.json` names an environment variable |

---

## Installing
On Ubuntu 24.04, 26.04 or 26.10 (amd64), from the PPA, which also brings every update:

```bash
sudo add-apt-repository ppa:adamjeremy-sk/vermilion
sudo apt install vermilion
```

`vermilion --make-default` then makes it your default program for text and source files. The manual's topic
[Installing and updating](docs/manual/installing-and-updating.md) also covers the `.deb` and the `.tar.gz` of each
GitHub release and how to remove Vermilion.

---

## Building
Reference system: Ubuntu 24.04. Install the development packages:

```bash
sudo apt install build-essential cmake pkg-config libgtk-4-dev libgtksourceview-5-dev libjson-glib-dev \
  libsoup-3.0-dev libvte-2.91-gtk4-dev libgtest-dev librsvg2-bin clang-format desktop-file-utils appstream
```

Then:

```bash
git clone https://github.com/adamjeremy-sk/Vermilion-Editor.git
cd Vermilion-Editor
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix ~/.local
```

- The test run includes these repository checks: `SourceCheck.Repo` (licence header, purpose comment and size of every
  source file), `Format.Check` (`clang-format --dry-run --Werror` with clang-format 18; skipped, not failed, with any
  other version or none), `LinkCheck.Vermilion` (the program links no VTE, libsoup, libsecret, agent or ctxmon code;
  skipped without binutils), `InstallCheck.Vermilion` (an install into a temporary folder holds exactly the program, its
  desktop entry, its icons, its manual page and its AppStream file), `DesktopEntry.Valid` (`desktop-file-validate`;
  skipped when `desktop-file-utils` is missing), `AppStream.Valid` (`appstreamcli validate`, partly skipped without
  `appstream`), `Version.Changelog` and `Changelog.Sections` (the version agrees with `debian/changelog`, the AppStream
  file and `CHANGELOG.md`), `EarlyOptions.Vermilion`, `MakeDefault.Vermilion`, `InstallScript.Home` (the `.tar.gz` and
  its `install.sh` in a home folder of their own) and `PpaUpload.DryRun` (the three source packages, unsigned; skipped
  without `dpkg-dev` and `debhelper`).
- `cmake --install build --prefix ~/.local` puts `vermilion`, its desktop entry, its icons, its manual page and its
  AppStream file in your home folder and
  refreshes that folder's list of file types, so the desktop's menu and a file manager's "Open with" offer Vermilion
  Editor at once. `~/.local/bin` must be on your `PATH` at login. To remove it: `xargs rm -v < build/install_manifest.txt`,
  then `update-desktop-database ~/.local/share/applications`.
- Tests that need a display (the windows, the Compare window's panes, the Help window) skip themselves when there is
  none. GitHub Actions runs them under a virtual X server (`xvfb-run`) with a session bus of their own
  (`dbus-run-session`), and fails the run if one skipped for lack of a display.
- GitHub Actions runs the same steps on clean Ubuntu 24.04, 26.04 and 26.10 for every push to `main` and to the `gate/**` branches, and for every pull request to `main`, with the tests 4 at a time, and builds the Debian package on 26.10, failing on any compiler warning. A pushed `v*` tag runs the release workflow, which drafts a GitHub release. A gate branch reuses the compiled files of its last run (ccache), and a push that changes only documents runs nothing; `main` builds from nothing.
- `librsvg2-bin` provides `rsvg-convert`, which the build uses to render the application icons from `res/vedt/`. CMake stops
  at configure with the package name if it is missing.
- Optional: `python3 tools/ctxmon_oracle.py` regenerates the ctxmon tests' expected values from the Python original. The
  build does not need Python, and the script goes away at M6.1.
- The project is developed in CLion. `build/`, `cmake-build-*/`, `.idea/` and `evidence/` are ignored by git. There is
  no release yet.
- Vermilion logs through GLib under the domain `vermilion`, with secrets masked. Run with `G_MESSAGES_DEBUG=vermilion` (or
  `all`) to see debug and info messages. They include three `Start:` lines (the first frame, the first idle moment and
  the manual's read, in milliseconds from the launch) and `Open:` lines for every file a tab opens (its check, read,
  language and first frame). `VERMILION_NO_WARMUPS=1` turns off the work done in the background after the start (today
  the manual's read).

---

## Repository layout

| Path | Contents |
|---|---|
| `src/core/` | UI-free logic: the document list, text scanner and encodings, the manual's parser, page text, outline, search and result rows and page history, search options, replacement rules, Go to Line, message texts, the external-change policy and file hashing, the settings file and its keys, the command-line open queue, the start's clock and the times of a file's open, crash-recovery logic, the diff engine with its rows, sides, messages and the `--diff` arguments, logging, the `Result` type. Planned: the permission engine, build presets, the debug client, slash commands, cost, archive. No GTK headers |
| `src/ctxmon/core/` | ctxmon logic, UI-free: log lines, server responses, server state and warnings, graph geometry, VRAM readers. No GTK headers |
| `src/ctxmon/ui/` | *(M6)* The ctxmon cards, graphs and terminal, shared by the ctxmon tab and the standalone `ctxmon` |
| `src/agent/` | The provider adapter, the agent loop, the tool registry. No GTK headers |
| `src/ui/` | The editor base, the static library `vermilion_editor`: the program's start, main window and actions, tabs and editor pages, the open and save flow, the search windows and Replace All job, the Settings window, the external-change controller and banner, crash-recovery prompts, the status bar, the Help window (page view, Contents and Search tabs), the background loading of the manual, the Compare window (its panes, linked scrolling, folds, Find and the launcher that runs the comparisons), and the compiled-in resources. `gtkx/` is a small helper layer (reference pointer, signal connection by lambda, string conversion, a guard for asynchronous callbacks) |
| `src/apps/` | One folder per program, each with its thin `main()` and what only that program needs: `vermilion/` holds the light editor's `main.cpp`, its desktop entry, manual page, AppStream file and `install.sh`, and its install rules (`vermilion-ide/` from M3.0, `ctxmon/` from M6.6). No GTK code of their own |
| `tests/` | GoogleTest tests; `tests/ctxmon/` has sample llama.cpp logs and responses and fake GPU sysfs trees in `fixtures/` |
| `tools/` | Repository checks run by `ctest` (the `check_*.sh` scripts), the release tools (`source_tarball.sh`, `debian_series.sh`, `ppa_upload.sh`, `make_tarball.sh`) and `ctxmon_oracle.py` (until M6.1) |
| `.github/workflows/` | `ci.yml`: configure, build and the full test run on Ubuntu 24.04, 26.04 and 26.10, and the Debian package on 26.10; `release.yml`: the release workflow of a `v*` tag |
| `debian/` | The Debian packaging of the light editor, built for the PPA and the GitHub `.deb` |
| `CHANGELOG.md`, `REUSE.toml` | The changes of every version, for the three programs; licence information for files that cannot hold a header (`debian/`) |
| `res/vedt/`, `res/github/` | Vermilion's artwork as SVG masters (the build renders the icons to PNG); images used by this README |
| `LICENSES/` | The full text of the licence in use (GPL-3.0-or-later), for REUSE |
| `reference/ctxmon/` | The Python original of ctxmon (frozen; test oracle until M6.1) and its logo. Not built |
| `reference/pcmon/` | The C code of Adam's PC monitor pcmon (sensor library, root helper, window and tests), parked untouched until M6 brings the PC readings into ctxmon. Not built or checked |
| `docs/` | `ARCHITECTURE.md` (the decided architecture), `feature-designs.md` (the design of each feature), `AI_ONBOARDING.md` and `HANDOFF.md` (how the development process works and where it stands), `manual/` (the user manual, one topic per file, [index](docs/manual/index.md)), `roadmap.md`, `gate-details.md`, `milestones/` (reviews), `requirements/` (behaviour specifications) |
| `AGENTS.md` | The rules for the coding agent (the rest of the development process is in `docs/`) |
| `opencode.json` | Configuration of the local coding agent's model and permissions. Do not edit casually |

---

## How the project is developed
Vermilion Editor is developed with AI assistance in a structured way, and the structure is part of the repository.

- **Adam**, the owner, decides, builds, tests and commits. The coding agent never commits or pushes.
- **An orchestrator** (Claude, working in a claude.ai Project) plans the work, writes self-contained prompts, audits every
  result against the real tree with fresh commands, and maintains the documentation.
- **A local coding agent** (Qwen3.8-27B served by llama.cpp, driven through OpenCode) makes the code changes, one logical
  step per session, following [`AGENTS.md`](AGENTS.md). Since M2.2 it also writes implementation files from written
  specifications; the orchestrator dictates the headers, the tests and the most delicate wiring.

Work proceeds in **gates**: small steps, each ending with verbatim evidence and an audit verdict (pass, pass with notes, or
fail) before the next one starts. Every gate that adds code adds its tests. The agent features of Vermilion itself will
standardise this process (`/gate` and `/audit`).

---

## Roadmap
The plan is in [`docs/roadmap.md`](docs/roadmap.md); the longer description of each gate is in
[`docs/gate-details.md`](docs/gate-details.md).

| Version | Contents |
|---|---|
| 0.1.0 | The first release: the light editor `vermilion` alone, with the editor, search, settings, crash recovery, a diff view, Open Recent, auto-indent and bracket matching, a short README and a wiki (M0 to M2) |
| 0.2.0 | The IDE `vermilion-ide` with the right-hand directory sidebar; build and run, Output pane, Problems (M3 and M4) |
| 0.3.0 | Agent core, local first: tools, permission presets, setup dialog, chat, archive, staged edits, whole-turn and per-hunk revert (M5) |
| 0.4.0 | ctxmon with the PC readings: cards, graphs, CPU, GPUs, fans, memory and swap, the terminal, the standalone `ctxmon` and the ctxmon tab (M6) |
| 0.5.0 | Debugger (M7) |
| 0.6.0 | Cost display, project file, gate framework (M8) |
| 0.9.0 | Packaging and release (M9); then an 8-week beta and 1.0.0 |

---

## Feedback
Bug reports, ideas and questions are welcome as [GitHub issues](https://github.com/adamjeremy-sk/Vermilion-Editor/issues).
The project is at its very beginning and not yet organised for outside code contributions.

---

## Licence
Vermilion Editor is free software under the **GNU General Public License, version 3 or (at your option) any later version**
(GPL-3.0-or-later). See [`LICENSE`](LICENSE).

Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)

Every source file carries an SPDX licence header. REUSE certification (https://reuse.software) is an objective: files
created from 2026-11-17 on carry their licence information, and older files are brought into line at M9. The model monitor
began as a port of ctxmon from [llm-suite-test](https://github.com/adamjeremy-sk/llm-suite-test), also by the author. The
libraries used (GTK, GtkSourceView, GLib, json-glib, libsoup and VTE) are LGPL-licensed;
GoogleTest is BSD-licensed. A full third-party notice file will be added before the first release (v0.1.0).
