# Roadmap: Vermilion Editor

**Status**: rewritten 2026-11-05 for the greenfield plan. This is the live roadmap (the old claude.ai Roadmap Doc is obsolete). Architecture: ARCHITECTURE.md. Process: AI_ONBOARDING.md and AGENTS.md.

**Line rule**: no line of this file has more than 60 words (one exception, Adam 2026-11-29: the M2.11 row, which carries the DOGFOOD 1 note). A gate's table row stays short. Longer detail and the notes go in `docs/gate-details.md`. Check: `awk 'NF > 60' docs/roadmap.md` prints only the M2.11 row.

## How this plan works

- **Gates and steps.** A gate is one row of this roadmap, worked on its own branch `gate/<name>`. A step is one prompt, one audit verdict and one commit. A gate that adds code also adds its tests. Adam builds, tests, commits and pushes after every audited step, and merges the branch into `main` (`--no-ff`) when the gate ends.
- **Milestone reviews.** Every milestone ends with a review with Adam before the next one starts (AI_ONBOARDING.md section 2, item 7). Its conclusions go to `docs/milestones/M<n>-review.md`.
- **Δ** after a gate's name: `docs/gate-details.md` has more about that gate (Adam, 2026-12-02).
- **Numbers not used.** M2.7b is not used: it was the light program's number until 2026-12-02, when the light program became M2.11 so that the gates of M2 read in order (Adam). Older records (the handoff archive, the milestone reviews, git history) still call it M2.7b.
- **The Done column.** ☐ means not done. ☑ means done, followed by the date (YYYY/MM/DD). A note mark (\*, †, ‡, ¶, §, ‖, \#, then doubled: \*\*, ††, ..., then tripled: \*\*\*, †††, ...) points to the notes of that milestone in `docs/gate-details.md`; the marks start again in each milestone. Each milestone also has a Status line.
- **Standing objective: REUSE certification.** The repository is to pass `reuse lint` (https://reuse.software), with the licence texts in `LICENSES/`. Everything created from 2026-11-17 on is compliant when it is made (AGENTS.md rule 5); older files are brought into line at M9. Already done: `LICENSES/`, which holds only GPL-3.0-or-later since M2.7d removed the vendored xxHash, the one file under another licence.

## Progress

- **Sizes (Adam, 2026-12-02; they replace the equal shares of 2026-11-11).** Every gate has a size from the amount of work in it. A finished gate is sized by the lines it added or changed in `src`, `tests`, `tools`, the CMake files, CI and `res` (counted with git); a gate still to do, by comparison with finished ones.

| Size | Tiny | Small | Medium | Large | Very large | Huge | Giant |
|---|---|---|---|---|---|---|---|
| Points | 1 | 2 | 3 | 5 | 8 | 10 | 14 |
| Lines changed, about | under 300 | 300 to 1,000 | 1,000 to 2,500 | 2,500 to 5,000 | 5,000 to 8,000 | 8,000 to 12,000 | over 12,000 |

- **Formula.** Progress is the points of the gates ticked ☑ divided by the points of all gates. A milestone's share is the sum of its gates' points; M9 counts as one gate. The bar has 20 cells of 5% each; the bar and the percentage are rounded down.
- **Upkeep.** A gate keeps its size once it is set; sizes change only when Adam decides, at a milestone review, where the gates just finished are measured again and the sizes still to come may be revised. A gate added to the roadmap gets its size then.
- **When the bar goes back.** Only when the work to 1.0 grows (a gate is added, or a size still to come is raised) or a finished gate measures smaller than its size at its review. The Now line says when and why; the first time was 2026-12-02, when M2.8 to M2.10 were added.
- **The bar** is updated with the Done column at every gate commit, and the same line is in README.md.
- **Shares** (375 points): M0 15 (4%) · M1 19 (5%) · M2 99 (26%) · M3 29 (8%) · M4 20 (5%) · M5 93 (25%) · M6 40 (11%) · M7 31 (8%) · M8 19 (5%) · M9 10 (3%).
- **Now**: 120 of 375 points (M0 15, M1 19, M2 86 of 99), 32.0%, shown as 32% (M2.7d done 2026-12-03; the bar went back from 30% to 29% when M2.8 to M2.10 were added on 2026-12-02).

**Progress**: `██████░░░░░░░░░░░░░░` 32% of the work to 1.0 · M0 and M1 done · M2 (Editor) 86% done, 4 gates to go

## Versions
| Version | Contents | Milestones |
|---|---|---|
| 0.1.0 | The first release: the light editor `vermilion` alone, at the end of M2. The editor, search, settings, crash recovery, the diff view, the start settings, Open Recent, auto-indent, bracket matching, spell checking and printing; the ctxmon logic is built and tested (no window yet) | M0 to M2 |
| 0.2.0 | The IDE `vermilion-ide` with the right-hand directory sidebar; build and run, the Output pane, Problems; Vermilion builds itself (DOGFOOD 2 and 3) | M3 and M4 |
| 0.3.0 | Agent core, local first (llama.cpp through the OpenAI-compatible API): provider, permission engine, tools, agent loop, change sets with whole-turn and per-hunk revert, staged edits, chat, setup dialog, archive and history, request log, privacy indicator (the diff engine and view are in 0.1.0) | M5 |
| 0.4.0 | ctxmon with the PC readings: the servers' cards and graphs, CPU, GPUs, fans, memory and swap, the terminal, the standalone `ctxmon` and the ctxmon tab; all Python removed | M6 |
| 0.5.0 | Debugger (DAP) | M7 |
| 0.6.0 | Cost display, project file, gate framework | M8 |
| 0.9.0 | Packaging, documentation, notices | M9 |
| 1.0.0 | After 0.9.0, `1.0.0-beta.N` builds run as a beta for 8 weeks, then `1.0.0-stable` is released; from then on there are `-stable` and `-beta` branches and extra features are considered (`docs/ideas.md`) | after M9 |

- **Tags.** A version is tagged when the last milestone of its row is closed, at that milestone's review (AI_ONBOARDING.md section 2, item 7). The program's version string (`CMakeLists.txt` and `src/core/version.cpp`, still 0.0.1) is raised at each tag.
- **The first release (Adam, 2026-12-02).** v0.1.0 is the light editor `vermilion` alone, released when M2 closes. How it is packaged and distributed is decided at the start of M2.11 (ARCHITECTURE.md 7.12). The IDE follows in v0.2.0 (M3 and M4).
- **Dogfooding markers (◆)** are the gates where Adam starts building Vermilion with Vermilion:
  - DOGFOOD 1 at M2.11: the light editor `vermilion` replaces gedit and Mousepad on Adam's system (set 2026-11-11).
  - DOGFOOD 2 at M4.3: self-build (set 2026-11-05).
  - DOGFOOD 3 at M4.5: Vermilion is the primary editor for this repo.
  - DOGFOOD 4 at M5.7b: the built-in agent is tried against local llama.cpp (set 2026-11-13). It has the permission engine, tools with staged edits, loop, diff engine, whole-turn revert, chat UI and pending-changes bar to work with. CLion/OpenCode stays the primary agent until Adam judges the built-in one good enough.
- **ctxmon logic (M1)** is built early because it is self-contained. The Python original (`ctxmon_gtk.py` in `reference/ctxmon/`, 1,587 lines; logo `reference/ctxmon/ctxmon.svg`) is an executable specification, the best first job to prove the workflow with the local agent. Since 2026-11-07 the port in `src/ctxmon/` is the source of truth and the Python original is frozen as the test oracle.
- **ctxmon's window** is its own milestone, M6: the PC readings (a C sensor library parked in `reference/pcmon/` until M6.2), settings, the feeds, the window's content and terminal, the standalone program and the ctxmon tab (which needs the right-hand stack from M3).

## M0: Reset and foundation
**Status**: ☑ 2026/11/07 \* · Size: 15 points, 4% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M0.1 | Reset the tree: one `git rm -r` of everything except the kept files; GPL-3 `LICENSE`; remove the `upstream` remote; commit docs | `git ls-files` shows only the kept files; tree clean | Adam, Orchestrator checks | Tiny | ☑ 2026/11/05 |
| M0.2 | CMake skeleton: top level, `src/core`, `src/agent`, `src/ui`, `tests`, GoogleTest target, `.clang-format`, `.gitignore`, a `GtkApplication` window with the application ID | Configures and builds; empty window opens; `ctest` runs one trivial test | Qwen | Tiny | ☑ 2026/11/05 |
| M0.3 | Fix target linkage (`-fno-exceptions` must not reach the tests); `src/ui/gtkx` library with `ObjectPtr` and string helpers, tested without a display | Compiles; `vermilion_gtkx_tests` pass; compile commands show tests without `-fno-exceptions` | Qwen | Small | ☑ 2026/11/05 |
| M0.4 | `gtkx` signal connections by lambda (RAII disconnect) | Tests with `GListStore` and `GSimpleAction` pass | Qwen | Small | ☑ 2026/11/05 |
| M0.5a | `Error` and `Result<T>` types in core (`Status` = `Result<Unit>`), tested incl. death tests for misuse | Tests pass; header compiles under `-fno-exceptions` | Qwen | Tiny | ☑ 2026/11/05 |
| M0.5b1 | `redact_secrets` (on a `std::string_view`) in core: masks API keys, bearer tokens and secret-named fields (pure text, no GLib) | Tests pass; header and source compile under `-fno-exceptions` | Qwen | Small | ☑ 2026/11/05 |
| M0.5b2 | Log layer over GLib `g_log` (domain `vermilion`), every message passed through `redact_secrets`; links GLib into core. A thin layer is allowed because it adds redaction (wrapper rule) | Tests capture messages with a log handler; no secrets in log output | Qwen | Tiny | ☑ 2026/11/06 |
| M0.5d1 | Debt clearing (runs before M0.5c; no carried debt): `gtkx` internals into `detail`, `SignalConnection` doc comment, `ObjectPtr` assignment tests, disconnect inside a handler test, `main.cpp` on `gtkx::connect`, purpose comments in `src/ui` and the gtkx tests | Tests pass (58); window still opens (Adam) | Qwen | Tiny | ☑ 2026/11/06 |
| M0.5d2 | Debt clearing (runs before M0.5c): `result.h` `<utility>` and the `&`/`const&` abort death tests; `redact.cpp` stops at `\v`/`\f` and the four untested paths; purpose comments in `src/core`, `src/agent` and their tests | Tests pass (65) | Qwen | Tiny | ☑ 2026/11/06 |
| M0.5d3 | One-time `clang-format -i` pass over every `.cpp` and `.h` in `src` and `tests` with the committed `.clang-format`; no other change | `clang-format --dry-run --Werror` is clean; tests pass | Qwen | Tiny | ☑ 2026/11/06 |
| M0.5c1 | Check script `tools/check_sources.sh` as ctest `SourceCheck.Repo`: SPDX header and purpose comment on every source file; file-size report (review above 300 lines, fail above 500; tests and data 500 and 800; AGENTS.md rule 16); `evidence/` in `.gitignore` | No file lacks a header or purpose comment; 66 tests pass | Qwen | Tiny | ☑ 2026/11/07 |
| M0.5c2 | Format check `tools/check_format.sh` as ctest `Format.Check`: `clang-format --dry-run --Werror` on every `.cpp` and `.h` in `src` and `tests` (clang-format 18.1.3 on Adam's machine); skipped, not failed, when clang-format is missing | 67 tests pass | Qwen | Tiny | ☑ 2026/11/07 |

## M1: Model monitor logic (core, tests from the Python oracle)
**Status**: ☑ 2026/11/10 \* · Size: 19 points, 5% of the work

Revised at the M0 review (2026-11-07): pure logic only, in `src/ctxmon/core` (no GTK; GLib, `GRegex` and json-glib allowed), tests in `tests/ctxmon/`. Functions take text, JSON strings or a directory root; no HTTP, threads or polling (M6.4). Expected values come from the frozen Python original through the oracle script.

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M1.0 | Scaffold `src/ctxmon/core` (library `vermilion_ctxmon_core`) and `tests/ctxmon` (`vermilion_ctxmon_tests`); `tools/ctxmon_oracle.py` runs the Python original and writes expected values as JSON to `tests/ctxmon/fixtures/expected/`; first port `fmt_duration`. Each later gate adds its own fixtures and one oracle generator | Builds; oracle output committed; 69 tests pass | Qwen | Tiny | ☑ 2026/11/07 |
| M1.1 | Token lines: `TOKEN_RE` kinds final/prompt/past, last match wins, session floor and truncation (`last_tokens` on text plus offsets) | Tests match the oracle | Qwen | Small | ☑ 2026/11/07 |
| M1.2 | Timing lines (`GEN_RE` with the lookbehind, `PROMPT_RE`), `last_speeds`, `parse_requests` (pairing prompt, generation and the context line after) | Same | Qwen | Small | ☑ 2026/11/07 |
| M1.3 | `/slots` and `/props` parsing on JSON strings (n_ctx, is_processing, n_decoded in both `next_token` shapes; model alias, else file name; `/v1/models` fallback) | Same, on captured JSON | Qwen | Small | ☑ 2026/11/08 |
| M1.4a | `live_speed`, `ServerState` without warnings (histories and pruning, requests, exact versus estimated tokens); the oracle scripts the snapshot sequences | Same; 87 tests | Qwen | Medium | ☑ 2026/11/08 |
| M1.4b | `ServerState` warnings: levels 80% and 95% with hysteresis, the first-update rule, time-to-full alert; `down` resets the warning state; `ServerState::update` split into helpers | Same, alerts and level in the scripted sequences | Qwen | Small | ☑ 2026/11/08 |
| M1.5 | Graph geometry: `graph_segments`, `nice_max`, `graph_span` | Same | Qwen | Small | ☑ 2026/11/08 |
| M1.6 | VRAM readers: AMD sysfs under an injected root, `nvidia-smi` output parsing | Tests on fake sysfs trees and sample output | Qwen | Small | ☑ 2026/11/08 |
| M1.7a | Split from M1.7 (gate size). Time-to-full estimate removed (`eta`, its alert, `kEtaWarnSeconds`; oracle and `server_state.json` regenerated, 20 scenarios); three `live_speed` hand tests | 103 tests passing | Qwen | Tiny | ☑ 2026/11/10 † |
| M1.7b | Split again (gate size). `server_api`: bodies over 1 MiB and nesting deeper than 32 levels count as not JSON (json-glib 1.8.0 crashes on 100,000 levels); negative `n_ctx` or `n_decoded` count as missing; six hand tests | 109 tests passing | Qwen | Tiny | ☑ 2026/11/10 ‡ |
| M1.7c | `vram` `read_file` reads only ordinary files of at most 64 bytes, found by reading (sysfs reports 4096 for every file); anything else counts as missing; four `vram` tests on a temporary tree; two `log_tokens` and two `timing` tests (1 MB lines, huge numbers) | 117 tests passing | Qwen | Tiny | ☑ 2026/11/10 ¶ |

## M2: Editor (v0.1.0, the first release: the light editor)
**Status**: ☐ · Size: 99 points, 26% of the work; 86 points done (86%)

**Before any UI gate:** the first gate that builds UI (M2.1, and again before the ctxmon window M6.5) is preceded by a talk with Adam about his UI specifications; no UI prompt is written before that.
The talk for the M2 window was held 2026-11-10; its outcome is ARCHITECTURE.md section 7.10 and the HANDOFF.md decision log. The right-hand stack and sidebar (M3) and the ctxmon window (M6.5) get their own talks.

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M2.0 Δ | Two spikes: a 50 MB file in GtkSourceView, and the look | Numbers recorded in HANDOFF.md; Adam judges the look by eye before M2.1 starts | Orchestrator plans, Qwen codes, Adam measures and looks | Medium | ☑ 2026/11/10 \* |
| M2.1 Δ | Main window: menu bar, tabs, status bar, shared `GAction`s | Opens and closes tabs; Adam checks the look | Qwen (split as needed: window and actions, then tabs) | Medium | ☑ 2026/11/11 † |
| M2.1c Δ | Application icons: both SVGs rendered to PNG at every build | Icon above the name in About; small icon in the title bar | Qwen | Tiny | ☑ 2026/11/11 ‡ |
| M2.1d Δ | Continuous integration on GitHub Actions | The first run on GitHub is green | Qwen | Tiny | ☑ 2026/11/11 ¶ |
| M2.2 Δ | Open and save, encodings, line endings | Core tests for the scanner, formats, document list and messages; Adam's 18-point run of open and save | Qwen | Large | ☑ 2026/11/11 § |
| M2.2b Δ | Help → Index: the manual in a read-only window | Every topic opens and reads correctly; renderer, history and manual tests | Qwen writes the renderer, the page history and the window from specs; headers, tests and wiring dictated | Medium | ☑ 2026/11/11 ‖ |
| M2.2c Δ | Crash recovery | A killed editor offers the unsaved text at the next start; core tests | Qwen | Very large | ☑ 2026/11/12 \# |
| M2.3 | Search, replace (regex), go to line; the Search menu | Manual check plus core tests for the search options and the replacement rules | Qwen | Huge | ☑ 2026/11/17 \*\* |
| M2.4 Δ | File monitor and the external-change policy (the banner's Show diff button joined with the diff view, M2.6) | Edit on disk reloads a clean buffer; dirty buffer shows the banner | Orchestrator plans, Qwen codes | Very large | ☑ 2026/11/18 †† |
| M2.4b Δ | Files from the command line: `vermilion file1 file2 ...`, a terminal question for missing files, the open queue, the manual topic Command-line options | Core tests for the argument sorting, the queue and the question machine; Adam's hands-on run from a terminal | Orchestrator plans, Qwen codes | Medium | ☑ 2026/11/19 ‡‡ |
| M2.5 Δ | Settings window and key file: colour mode, schemes, editor font, tab width; the Tools menu | Settings persist; Adam checks light and dark | Orchestrator plans, Qwen codes | Very large | ☑ 2026/11/21 ¶¶ |
| M2.5b Δ | Help window with a contents tree and a search tab | Manual check: tree, search with each option, Back, Forward, Hide; core tests for the page search and the history | Design talk with Adam, then plan first (rule 10) | Huge | ☑ 2026/11/25 §§ |
| M2.6 Δ | Diff engine and the Compare window: Compare with Disk (Ctrl+D), Show diff, the recovery Compare, `--diff`, folds, Find | Tests incl. edge cases (applying a diff to A gives B); manual check of the view, the banner button and the Compare button | Orchestrator plans, Qwen codes | Giant | ☑ 2026/12/01 ‖‖ |
| M2.7 Δ | The start of the window and its tabs: the start size from Settings, fitted to the screens, or maximized; reopening the file tabs of the last quit; the last tab closed leaves the window open | Starts as Settings says; the tabs come back | Orchestrator plans, Qwen codes | Large | ☑ 2026/12/03 \#\# |
| M2.7b | *Not used*: the light program's number until 2026-12-02; it is M2.11 since, so that the gates of M2 read in order (Adam) | | | | |
| M2.7c Δ | File → Open Recent: the last six files opened, newest first, kept in `state.ini`; Clear Recent | Opens a recent file; Save As puts the new name on top; a gone file is named and leaves the list | Orchestrator plans, Qwen codes | Medium | ☑ 2026/12/03 \*\*\* |
| M2.7d Δ | Our own 64-bit file hash (`vh64`) in place of the vendored xxHash, behind the same functions; `third_party/` and its licence text deleted | Pinned values; one-byte changes and block splits; `reuse lint`: no unused or missing licence | Orchestrator plans, Qwen codes | Tiny | ☑ 2026/12/03 ††† |
| M2.8 Δ | Auto-indent and bracket matching: two check boxes on the Editor tab of Settings, auto-indent on and bracket matching off by default; then the Settings window in two columns, every control as tall as a drop-down (amendment of 2026-12-03) | A new line keeps the indentation of the line above; brackets are shaded only when the box is ticked | Orchestrator plans, Qwen codes | Small | ☐ |
| M2.9 Δ | Spell checking with libspelling, switched on and off in Settings; design talk first | Misspelt words are underlined, with suggestions on right-click; switched off, nothing is underlined | Design talk, then plan first | Medium | ☐ |
| M2.10 Δ | Printing: File → Print through GtkSourceView and GTK's print dialog; design talk first | A document prints as the talk decides | Design talk, then plan first | Medium | ☐ |
| M2.11 Δ | The light program `vermilion` (ARCHITECTURE.md 7.12). It is the first release, v0.1.0, so the gate opens with a discussion of how to distribute it, and M2 ends with the release | Opens text files from the file manager; the link check passes; Adam measures startup with and without the warm-ups (ARCHITECTURE.md 5). **◆ DOGFOOD 1: `vermilion` replaces gedit and Mousepad on Adam's system** | Orchestrator plans, Qwen codes | Large | ☐ |

## M3: Directory sidebar (right-hand side) (v0.2.0 with M4)
**Status**: ☐ · Size: 29 points, 8% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M3.0 | The `vermilion-ide` executable appears (ARCHITECTURE.md 7.12): a thin `main` over the editor base, application ID `io.github.adamjeremy_sk.VermilionIde`, recovery folder `ide`. Then Open Folder, Recent Folders, Close Folder and restoring the last folder, with their File menu items | Folder restored on start | Qwen | Medium | ☐ |
| M3.1 | FileOps interface in core with a fake, plus tests | Acceptance tests in the sidebar requirement (`docs/requirements/`) pass | Qwen | Medium | ☐ |
| M3.2 | Tree widget, lazy loading, folders first | Opens a folder, lists files | Qwen | Large | ☐ |
| M3.3 | Filter, hidden-files toggle, Sync, Refresh, keys | Manual check against the requirement | Qwen | Large | ☐ |
| M3.4 | Context menus, rename, delete (trash), copy, move, drag and drop | Same | Qwen | Very large | ☐ |
| M3.5 | Folder monitor | Tree follows external changes | Qwen | Large | ☐ |

## M4: Build, Output, Problems (v0.2.0 with M3)
**Status**: ☐ · Size: 20 points, 5% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M4.1 | Project file model (build, run) in core | Tests | Plan first | Medium | ☐ |
| M4.2 | Build-system detection presets | Tests on fixture folders | Qwen | Medium | ☐ |
| M4.3 | Run on `GSubprocess`, Output pane; the Build menu with Build (F7), Run (F5) and Stop; no toolbar | Builds Vermilion itself. **◆ DOGFOOD 2: Vermilion edits and builds its own source** | Qwen | Very large | ☐ |
| M4.4 | Problem matchers, Problems list, clickable links | Tests on sample compiler output | Qwen | Large | ☐ |
| M4.5 | Review of M4 and the v0.2.0 tag (versions follow the milestones) | Adam signs off. **◆ DOGFOOD 3: Vermilion is Adam's primary editor for this repo; CLion stays only as the host of Qwen (Air plugin / OpenCode)** | Adam | Tiny | ☐ |

## M5: Agent core (v0.3.0)
**Status**: ☐ · Size: 93 points, 25% of the work

- The agent is local first: llama.cpp through the OpenAI-compatible API. The toolset (thirteen tools), staged edits and the pending-changes bar are in ARCHITECTURE.md 7.6. Other providers and MCP are in `docs/ideas.md`.

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M5.1 Δ | Provider interface and one OpenAI-compatible adapter for llama.cpp (Chat Completions, streaming, tool calls) behind a fake transport; fixes the `agent.json` schema | Tests on recorded streams; real llama.cpp check by Adam | Plan first | Very large | ☐ |
| M5.2 Δ | Permission engine in core: presets, rules, hard guards, among them that the agent's tools never run `pkexec`, `sudo`, `su` or `doas` | Rule-matching tests incl. guards | Plan first | Very large | ☐ |
| M5.3a Δ | Tool registry and the read-side tools | Tests per tool | Qwen | Very large | ☐ |
| M5.3b Δ | Edit-side tools and staged edits | Tests per tool; an agent edit leaves the buffer unsaved and undoable | Plan first | Huge | ☐ |
| M5.3c Δ | Build-side tools | Tests per tool, including the warning cases | Qwen | Large | ☐ |
| M5.4 | Agent loop with limits (50 turns, a token cap). When the server reports that the context is exceeded, it stops with "context full, use /clear" instead of failing or looping | Tests with a scripted provider | Qwen | Large | ☐ |
| M5.6 Δ | Change sets, lean: turn snapshots and whole-turn revert | Revert a turn restores files | Plan first | Very large | ☐ |
| M5.6b Δ | Reverse hunks in core | Tests on all the edge cases; reverting every hunk of a file gives the snapshot | Plan first | Large | ☐ |
| M5.7 | Chat UI in the Agent tab: Stop, approvals that show the proposed edit as a plain diff, the `ask_user` question card (one multiple-choice question; the agent waits), Copy buttons; status "Processing" while the agent works; the model's reasoning collapsed, expandable to the full text | Manual check | Qwen | Huge | ☐ |
| M5.7b Δ | Pending-changes bar in the Agent tab | Manual check. **◆ DOGFOOD 4: first try of the built-in agent against local llama.cpp on small tasks, with staged edits** | Qwen | Large | ☐ |
| M5.8 Δ | Setup dialog: provider type, base URL, key variable name, model, connection test, preset | Endpoint configured without editing files | Plan first | Large | ☐ |
| M5.9 | Chat archive, `/clear` and `/copy`: the transcript model, the archive writer and reader (JSON plus a Markdown copy under `$XDG_DATA_HOME/vermilion/chats/<folder>/`, hardened like the recovery file) and a minimal command parser in the chat entry | Archive round trip tests | Qwen | Large | ☐ |
| M5.10 | `/history`: lists archived chats and opens one read-only | Manual check | Qwen | Medium | ☐ |
| M5.11b | Per-hunk Accept and Revert in the DiffView of M2.6: controls beside each changed block, using the reverse-hunk core of M5.6b; a refused revert shows its plain message; a revert is one undo step in the buffer | Manual check | Orchestrator plans, Qwen codes | Large | ☐ |
| M5.12 Δ | Request log and privacy indicator | Log written; indicator shows the right state | Qwen | Medium | ☐ |

## M6: ctxmon with the PC readings (v0.4.0)
**Status**: ☐ · Size: 40 points, 11% of the work

- One monitor program, `ctxmon`, shows the llama.cpp servers and this PC (CPU, every GPU, fans, memory and swap); the IDE's ctxmon tab shows the same. The PC readings come from a C sensor library parked in `reference/pcmon/` until M6.2 (Adam, 2026-12-02; see gate-details).

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M6.1 Δ | Remove all Python: inline C++ case tables replace the oracle's JSON in the ctxmon tests; delete `ctxmon_gtk.py`, `tools/ctxmon_oracle.py` and the fixtures' `expected/`; `SourceCheck.Repo` fails on any tracked `.py` file | No `.py` file in `git ls-files`; same test count, all passing | Qwen | Medium | ☐ |
| M6.2 Δ | The sensor library (C) into `src/ctxmon/sensors/`: renamed, in Vermilion's format and checks, the import audited; the stronger GPU reader kept (`vram.*` goes); its tests in GoogleTest | Tests pass on the fake machines and the captures; the checks cover `.c` files | Orchestrator plans, Qwen codes | Very large | ☐ |
| M6.3 Δ | Captures and `ctxmon --sensors`, `--capture`, `--load`; the root helper `ctxmon-swap-helper` with its polkit policy and install rules | Tests incl. the helper's argument checks; a subagent has reviewed the helper | Orchestrator plans, Qwen codes | Large | ☐ |
| M6.4 Δ | Settings in `settings.ini` and the feeds: log tail with `GFile` async reads, `/slots` and `/props` with libsoup async, a poll timer per server, the sensors on a worker thread | Tests with a fake transport, a temp log and a fake machine; names fixed | Plan first (rule 10) | Large | ☐ |
| M6.5 Δ | The window's content in `src/ctxmon/ui` (design talk with Adam first): server cards and graphs, the PC sections with "Move swap to RAM" and swappiness, `GNotification` warnings, the terminal (VTE; first built here) | Behaves as recorded in gate-details (Adam checks) | Qwen (split as needed) | Huge | ☐ |
| M6.6 | Standalone `ctxmon` executable (application ID `io.github.adamjeremy_sk.Ctxmon`; own window, the same content, no editor; one command line for the servers and the sensors) | Runs without the editor; watches a real llama.cpp server and this PC | Qwen | Medium | ☐ |
| M6.7 | ctxmon tab in the right-hand stack of `vermilion-ide`, hosting the M6.5 content; also adds the offer of this tab to the agent's setup dialog (M5.8) | Tab shows the same content as the standalone program | Qwen | Small | ☐ |
| M6.8 | Terminal tabs in the editor's bottom panel, reusing the terminal built in M6.5 (not urgent). Built only if that terminal proves burdensome to use | Shell in the opened folder | Qwen | Medium | ☐ |
| M6.9 | v0.4.0 review and tag: ctxmon in both forms with the PC readings, the terminal, all Python removed | Adam signs off; the v0.4.0 tag (versions follow the milestones) | Adam | Tiny | ☐ |

## M7: Debugger (v0.5.0)
**Status**: ☐ · Size: 31 points, 8% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M7.1 | DAP client state machine in core (transport injected) | Tests on scripted adapter sessions | Plan first | Very large | ☐ |
| M7.2 | Spike: gdb's built-in DAP on a C++ sample | Breakpoint, step, variables work; else fall back to GDB/MI | Adam measures | Small | ☐ |
| M7.3 | Breakpoint gutter marks and current-line marker; breakpoints are kept by file in core, not in the buffer, so closing a tab does not lose them | Manual check | Qwen | Large | ☐ |
| M7.4 | Run control (continue, step over, into, out) from the Debug menu and F5, F10, F11, Shift+F11; no toolbar or button strip | Same | Qwen | Large | ☐ |
| M7.5 | Stack, variables, watches | Same | Qwen | Very large | ☐ |
| M7.6 | Terminal integration for the debuggee's stdin and stdout | Same | Qwen | Medium | ☐ |

## M8: v0.6.0
**Status**: ☐ · Size: 19 points, 5% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M8.1 | Cost display with user prices | Totals per conversation and session | Qwen | Medium | ☐ |
| M8.2 | Project file: New Project wizard, Adopt as project | Creates `PROJECT.md` and `project.json` | Plan first | Very large | ☐ |
| M8.3 | Slash commands and the gate framework | `/gate` shows a copyable prompt; `/audit` issues a verdict | Plan first | Very large | ☐ |

## M9: Release (v0.9.0, then 1.0.0)
**Status**: ☐ · Size: Huge (10 points, one gate), 3% of the work

- Three programs (`vermilion`, `vermilion-ide`, `ctxmon`) are released as `.deb` packages, and as one release zip holding all three prebuilt programs with a custom `install.sh`. The script installs, uninstalls and lets the user choose light, IDE, ctxmon or all three, after checking the system's GTK 4, GtkSourceView 5, libspelling and glibc (Depends and Suggests as in ARCHITECTURE.md 7.12).
- No AppImage. The `.rpm` packages and the Fedora VM are parked in `docs/ideas.md` (2026-11-13).
- README and a NOTICE of third-party material (no code is vendored since M2.7d deleted xxHash, which was to be its first entry).
- **REUSE certification**: every older file gets its header, or a `REUSE.toml` annotation for fixtures, images and other files that cannot hold a comment. `reuse lint` passes and is added to CI. Files made after 2026-11-17 are compliant already.
- A man page `vermilion.1` generated from the manual (the Command-line options topic) when 1.0.0-beta is packaged (no man page before then).
- Version tag and the manual test checklist.
- Then `1.0.0-beta.N` builds run for 8 weeks. The SECURITY.md work (pinned 2026-11-08) happens before the beta starts. `1.0.0-stable` follows, with `-stable` and `-beta` branches.

## Backlog (not scheduled)
Agent shell confinement (Bubblewrap); multi-cursor; theme system; SSH; session restore (beyond the file tabs that M2.7 reopens); indexed search. All were considered and dropped from the first scope on 2026-11-05.
Planned for after 1.0.0-stable (Adam, 2026-11-29), waiting in `docs/ideas.md`: git integration and a plugin system (both dropped from the first scope on 2026-11-05), and an MCP server that lets outside agents use Vermilion's tools. New ideas go to `docs/ideas.md`; the roadmap does not grow before 1.0.0-stable, except by Adam's decision (2026-12-02: M2.8 to M2.10; 2026-12-03: M2.7d).
