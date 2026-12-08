# Roadmap: Vermilion Editor

**Status**: rewritten on 2026-11-05 for the greenfield plan, this is the only live roadmap, because the old claude.ai Roadmap Doc is obsolete; the architecture is described in ARCHITECTURE.md, and the working process in AI_ONBOARDING.md and AGENTS.md.

**Line rule**: no line of this file exceeds 60 words, except the row that carries the DOGFOOD 1 note (Adam, 2026-11-29; M2.9b since 2026-12-04), so every gate's row stays short and its longer detail and notes belong in `docs/gate-details.md`. The check `awk 'NF > 60' docs/roadmap.md` prints at most that row.

## How this plan works

- **Gates and steps**: a gate is one row of this roadmap, worked on its own branch `gate/<name>`, and a step is one prompt, one audit verdict and one commit; every gate that adds code adds its tests. A feature contributed from outside is a gate of its own, listed in `docs/addendum.md` and outside the progress figure (M2.11).
- **Commits and pushes**: Adam builds, tests and commits after every audited step, with a sign-off (`git commit -s`), pushes when a step number is finished (AI_ONBOARDING.md section 1), and at the gate's end merges the branch into `main` through a pull request, with a merge commit (M2.11).
- **Milestone reviews**: every milestone ends with a review with Adam before the next one starts (AI_ONBOARDING.md section 2, item 7), and its conclusions are recorded in `docs/milestones/M<n>-review.md`.
- **Marks**: a Δ after a gate's name means that `docs/gate-details.md` describes the gate further (Adam, 2026-12-02); in the Done column ☐ means not done, and ☑ means done, followed by the date (YYYY/MM/DD) and possibly a note mark.
- **Note marks**: the marks \*, †, ‡, ¶, §, ‖ and \#, then doubled (\*\*, ††, ...) and tripled (\*\*\*, †††, ...), point to the milestone's notes in `docs/gate-details.md` and restart in every milestone, which also carries a Status line.
- **Numbers not used**: M2.7b stays unused, since it numbered the light program until 2026-12-02, when the program became M2.11 so that the gates of M2 would read in order.
- **Renumbered on 2026-12-04**: Adam removed spell checking (M2.9) and printing (M2.10), so the light program became M2.9 and the README with the wiki M2.10, while older records (the handoff archive, the milestone reviews, git history) keep the earlier numbers.
- **M2.11 since 2026-12-05**: the number names governance, security reporting and contributions, while records from 2026-12-02 to 2026-12-04 use it for the light program.
- **Standing objective, REUSE certification**: the repository is to pass `reuse lint` (https://reuse.software) with every licence text in `LICENSES/`, which holds GPL-3.0-or-later, FSFAP for the AppStream file (since M2.9b) and MIT for the skill `vermilion-ai-tells` (since M2.11), and none for vendored code since M2.7d removed xxHash.
  Everything created from 2026-11-17 on complies when it is made (AGENTS.md rule 5), and older files are brought into line at M9.

## Progress

- **Sizes (Adam, 2026-12-02, replacing the equal shares of 2026-11-11)**: every gate is sized by its amount of work, a finished gate by the lines it added or changed in `src`, `tests`, `tools`, the CMake files, CI and `res`, counted with git, and an unfinished gate by comparison with finished ones.

| Size | Tiny | Small | Medium | Large | Very large | Huge | Giant |
|---|---|---|---|---|---|---|---|
| Points | 1 | 2 | 3 | 5 | 8 | 10 | 14 |
| Lines changed, about | under 300 | 300 to 1,000 | 1,000 to 2,500 | 2,500 to 5,000 | 5,000 to 8,000 | 8,000 to 12,000 | over 12,000 |

- **Formula**: progress is the points of the gates ticked ☑ divided by the points of all gates, and a milestone's share is the sum of its gates' points, with M9 counted as one gate.
- **The bar**: its 20 cells are 5% each, the bar and the percentage are rounded down, and README.md repeats the bar and the percentage, which are updated with the Done column at every gate commit.
- **Upkeep**: a gate keeps its size once it is set, and sizes change only by Adam's decision at a milestone review, which measures the gates just finished again and may revise the sizes still to come; a gate added to the roadmap receives its size when it is added.
- **Gate sizes (Adam, 2026-12-08)**: a plan aims at gates of Large at most, or the low end of Very large where needed, and a gate that cannot reasonably be broken down keeps its size; rows above Large are looked at again when their milestone is planned.
- **Moves without work**: the bar moves back only when the work to 1.0 grows, because a gate is added or a coming size is raised, or when a finished gate measures smaller than its size at its review, and forward when a gate is removed; the Now line records every such move and its reason.
- **Shares** (402 points): M0 15 (4%) · M1 19 (5%) · M2 100 (25%) · M3 48 (12%) · M4 27 (7%) · M5 93 (23%) · M6 40 (10%) · M7 31 (8%) · M8 19 (5%) · M9 10 (2%)
- **Now**: 134 of 402 points done (M0 15, M1 19, M2 100), 33.3%, shown as 33%; M3's plan added 25 points on 2026-12-08 (M3 from 29 to 48, M4 from 21 to 27), moving the bar back from 35%; at the M2 review M2.8, M2.9, M2.9b and M2.11 took their measured sizes (Adam, 2026-12-07).

**Progress**: `██████░░░░░░░░░░░░░░` 33% of the work to 1.0 · M0, M1 and M2 (Editor, v0.1.0) done; M3 next

## Versions
| Version | Contents | Milestones |
|---|---|---|
| 0.1.0 | The first release, the light editor `vermilion` alone, at the end of M2: the editor, search, settings, crash recovery, the diff view, start settings, Open Recent, auto-indent, bracket matching, a short README and its pages; a `.deb` (PPA and GitHub) and a `.tar.gz`; the ctxmon logic built and tested (no window yet) | M0 to M2 |
| 0.2.0 | The IDE `vermilion-ide` with projects, the Panel and Explorer; build and run, with the output and Problems in the Build tab, and Find in Files in the Search tab; Vermilion builds itself (DOGFOOD 2 and 3); the snap of both editors (M4.6); a first alpha of the IDE, `0.2.0~alpha1`, at M3's end | M3 and M4 |
| 0.3.0 | Agent core, local first (llama.cpp through the OpenAI-compatible API): provider, permission engine, tools, agent loop, change sets with whole-turn and per-hunk revert, staged edits, chat, setup dialog, archive and history, request log, privacy indicator (the diff engine and view are in 0.1.0) | M5 |
| 0.4.0 | ctxmon with the PC readings: the servers' cards and graphs, CPU, GPUs, fans, memory and swap, the terminal, the standalone `ctxmon` and the ctxmon tab; all Python removed | M6 |
| 0.5.0 | Debugger (DAP) | M7 |
| 0.6.0 | Cost display, the New Project wizard, gate framework | M8 |
| 0.9.0 | Packaging, documentation, notices | M9 |
| 1.0.0 | After 0.9.0, `1.0.0-beta.N` builds run as a beta for 8 weeks, then `1.0.0-stable` is released; from then on there are `-stable` and `-beta` branches and extra features are considered (`docs/ideas.md`) | after M9 |

- **Tags**: a version is tagged when the last milestone of its row closes, at that milestone's review (AI_ONBOARDING.md section 2, item 7), and the program's version, which comes from `CMakeLists.txt` alone since M2.9b (`0.1.0` since 2026-12-08), is raised at every tag, while each round of fixes uploaded to the PPA before a tag is a new pre-release.
- **Release branches and the IDE's alpha (M2.11, Adam 2026-12-07)**: each release line gets a branch from its first tag, and only the newest line receives fixes; an alpha counts as a release. At M3's end the IDE comes out as `0.2.0~alpha1`, to the PPA, with `release/0.2`, which fast-forwards to `v0.2.0` when M4 closes.
- **The first release (Adam, 2026-12-02)**: v0.1.0 is the light editor `vermilion` alone, released when M2 closes, with its distribution decided on 2026-12-04 (ARCHITECTURE.md 7.12) and its packaging built in M2.9b, and the IDE follows in v0.2.0 (M3 and M4).
- **Dogfooding markers (◆)**: four gates mark the points at which Adam starts building Vermilion with Vermilion, each set on the date given:
  - DOGFOOD 1 at M2.9b: the light editor `vermilion`, installed from the PPA, replaces gedit and Mousepad on Adam's system (set 2026-11-11; moved from M2.9 on 2026-12-04)
  - DOGFOOD 2 at M4.3: Vermilion builds itself (set 2026-11-05)
  - DOGFOOD 3 at M4.5: Vermilion is the primary editor for this repository
  - DOGFOOD 4 at M5.7b (set 2026-11-13): the built-in agent, with its permission engine, tools, staged edits, loop, diff engine, whole-turn revert, chat and pending-changes bar, is tried against local llama.cpp, while CLion with OpenCode remains the primary agent until Adam judges the built-in one good enough.
- **ctxmon logic (M1)**: being self-contained, it was built early, as the best first job for proving the workflow with the local agent, from an executable specification, the Python original (`ctxmon_gtk.py` in `reference/ctxmon/`, 1,587 lines; logo `reference/ctxmon/ctxmon.svg`).
- **The oracle**: since 2026-11-07 the port in `src/ctxmon/` is the source of truth, and the Python original is frozen as the test oracle until M6.1 removes every Python file.
- **ctxmon's window**: M6, a milestone of its own, brings the PC readings from a C sensor library parked in `reference/pcmon/` until M6.2, the settings, the feeds, the window's content and terminal, the standalone program and the ctxmon tab, which needs the Panel of M3.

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

Revised at the M0 review (2026-11-07), M1 holds pure logic only, in `src/ctxmon/core` with GLib, `GRegex` and json-glib but no GTK, and its tests in `tests/ctxmon/`; its functions take text, JSON strings or a directory root, without HTTP, threads or polling (M6.4), and the expected values come from the frozen Python original through the oracle script.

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
**Status**: ☑ 2026/12/08, closed by its milestone review (`docs/milestones/M2-review.md`) and the v0.1.0 tag · Size: 100 points, 25% of the work

**Before any UI gate**: a talk with Adam about his UI specifications precedes the first gate that builds UI (M2.1, and again the ctxmon window, M6.5), and no UI prompt is written before it.
The talk for the M2 window, held on 2026-11-10, produced ARCHITECTURE.md section 7.10 and the HANDOFF.md decision log, while M3's Panel and Explorer (talk held on 2026-12-08) and the ctxmon window (M6.5) receive talks of their own.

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
| M2.7b | *Not used*: the light program's number until 2026-12-02 (then M2.11, and M2.9 since 2026-12-04) | | | | |
| M2.7c Δ | File → Open Recent: the last six files opened, newest first, kept in `state.ini`; Clear Recent | Opens a recent file; Save As puts the new name on top; a gone file is named and leaves the list | Orchestrator plans, Qwen codes | Medium | ☑ 2026/12/03 \*\*\* |
| M2.7d Δ | Our own 64-bit file hash (`vh64`) in place of the vendored xxHash, behind the same functions; `third_party/` and its licence text deleted | Pinned values; one-byte changes and block splits; `reuse lint`: no unused or missing licence | Orchestrator plans, Qwen codes | Tiny | ☑ 2026/12/03 ††† |
| M2.8 Δ | Auto-indent and bracket matching (Editor tab check boxes); the Settings window in two columns, controls as tall as a drop-down, short labels (amendments) | A new line keeps the indentation of the line above; brackets are shaded only when the box is ticked | Orchestrator plans, Qwen codes | Medium | ☑ 2026/12/03 ‡‡‡ |
| M2.9 Δ | The light program `vermilion` (ARCHITECTURE.md 7.12): the library `vermilion_editor`, the program in `src/apps/vermilion/`, its desktop entry, install rules and timing lines | Opens text files from the file manager; the link check passes; Adam measured the start with and without the warm-ups (ARCHITECTURE.md 5) | Orchestrator plans, Qwen codes | Medium | ☑ 2026/12/06 ¶¶¶ |
| M2.9b Δ | Packaging: the source package, PPA and CI for 24.04, 26.04, 26.10, the release workflow, the `.tar.gz` with `install.sh`, `vermilion --make-default` | The PPA builds; a tag drafts the GitHub release. **◆ DOGFOOD 1: `vermilion`, from the PPA, replaces gedit and Mousepad on Adam's system** | Orchestrator plans, Qwen codes; Adam uploads | Large | ☑ 2026/12/07 §§§ |
| M2.10 Δ | README and pages for visitors: `docs/about/` takes what the README cuts, one home per fact; the README a front page of at most 120 lines | The pages are in `docs/about/`; `wc -l README.md` is 120 or less; Adam has read both | Orchestrator writes, Adam reviews and pushes | Tiny | ☑ 2026/12/07 ‖‖‖ |
| M2.11 Δ | Governance, security reporting and contributions: the community files, `CONTRIBUTING.md` with its pages, sign-off and header checks, issue forms, GitHub settings | A security report can be filed privately; the README links the files; Adam has read them | Orchestrator writes, Qwen codes the checks, Adam sets GitHub | Small | ☑ 2026/12/07 \#\#\# |

## M3: Projects, the Panel and Explorer (v0.2.0~alpha1; v0.2.0 with M4)
**Status**: ☐ · Size: 48 points, 12% of the work

- The design, decided by Adam on 2026-12-08, is `docs/requirements/projects-panel-explorer.md`, which replaced the directory sidebar of 2026-11-05 and ends with each gate's acceptance; `docs/gate-details.md` lists the probes.

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M3.0 Δ | Split `main_window.cpp` and `document_tabs.cpp`; then the `vermilion-ide` executable (ARCHITECTURE.md 7.12): a thin `main` over the editor base, application ID `io.github.adamjeremy_sk.VermilionIde`, recovery folder `ide`, a `--help` without the default-program options, the empty window at every start | Both files below the review mark, behaviour unchanged; the IDE starts empty | Qwen | Medium | ☐ |
| M3.1 Δ | XML in core: expat reads into a document tree of our own that keeps comments and unknown elements, our writer, limits on size and depth; `libexpat1-dev` in CMake, CI and `debian/control` | Round-trip and hostile-file tests pass; `LinkCheck.Vermilion` fails if the light editor links expat | Orchestrator plans, Qwen codes | Medium | ☐ |
| M3.2 | Projects in core: `project.vpf`, `user.vpf`, `.vermilion/.gitignore`, the project list in `state.ini`, read-only folders, and the open, close and switch sequence | Tests for every path through the sequence | Qwen | Medium | ☐ |
| M3.3 Δ | Project commands: the new File menu in both programs, New Project…, New Project from Folder…, the Projects window, Recent Projects, Close Project, Save Project, the Project tabs setting | Adam checks the menus, the window and a project's tabs coming back | Qwen | Large | ☐ |
| M3.4 | The command line: `--open-project` (`-o`), `--new-project` (`-n`), both together, a bare folder refused, a running IDE switching project | Tests of the options and messages; Adam's check | Qwen | Small | ☐ |
| M3.5 Δ | The Panel: the frame, four positions with the restart popup and Restart Now, sizes with Use current size, View → Panel (Ctrl+J), Switch Focus (F6), the Focus items and their setting | Adam checks each position, a restart in place and the keys | Orchestrator plans, Qwen codes | Large | ☐ |
| M3.6 | Explorer's tree: folders read as they open, the order, bold folders ending in `/`, names cut in the middle, hidden files by context, the top setting, `../`, View External, opening files | Tests in core for the order and the rules; Adam checks the tree | Qwen | Large | ☐ |
| M3.7 | Explorer staying current: the folder monitor, Refresh, Sync (Ctrl+Shift+L) and Follow the active tab, Collapse All, expanded folders kept in `user.vpf`, mounted drives shown | The tree follows outside changes; Adam checks a drive being mounted | Qwen | Medium | ☐ |
| M3.8 Δ | Row commands: the right-click menu, New File…, New Folder…, Rename in place (F2), Copy Path, Open in File Manager; the rules outside a project and in read-only folders | Tests in core for the rules; Adam checks each command | Qwen | Medium | ☐ |
| M3.9 Δ | Copy or Move…: the window, the drag that opens it, our own walk for folders and other disks with progress and Cancel | Tests of the walk, with Cancel and failures halfway; Adam checks the window | Orchestrator plans, Qwen codes | Large | ☐ |
| M3.10 | Flush: Delete moves an item into `.vermilion/flush/`, Flushed Items…, the list shown when a project closes | Tests of the flush folder and its record; Adam checks both windows | Orchestrator plans, Qwen codes | Large | ☐ |
| M3.11 Δ | Export Project… and Import Project…: a `.tar.gz` through the system's `tar`, the list of secret-looking names, safe unpacking, only `project.vpf` kept of `.vermilion/` | Tests with hostile archives; Adam exports and imports a project | Orchestrator plans, Qwen codes | Large | ☐ |
| M3.12 | Review of M3, `0.2.0~alpha1` to the PPA and the branch `release/0.2` | Adam signs off | Adam | Tiny | ☐ |

## M4: Build, Output, Problems (v0.2.0 with M3)
**Status**: ☐ · Size: 27 points, 7% of the work

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M4.1 | Project file model (build, run) in core | Tests | Plan first | Medium | ☐ |
| M4.2 | Build-system detection presets | Tests on fixture folders | Qwen | Medium | ☐ |
| M4.3 | Run on `GSubprocess`, the output in the Build tab of the Panel; the Build menu with Build (F7), Run (F5) and Stop; no toolbar | Builds Vermilion itself. **◆ DOGFOOD 2: Vermilion edits and builds its own source** | Qwen | Very large | ☐ |
| M4.4 | Problem matchers, the Problems list in the Build tab, clickable links | Tests on sample compiler output | Qwen | Large | ☐ |
| M4.4b Δ | The Search tab: Find in Files (Ctrl+Shift+F) on a worker thread, its results in the clickable list of M4.4; the Search menu becomes the tab's menu | Tests in core for the search; Adam opens a match | Orchestrator plans, Qwen codes | Medium | ☐ |
| M4.4c Δ | Two tab groups in the Panel: Move to Other Group, tabs dragged between the groups, Use current layout in Settings | Adam checks both groups and the kept layout at the next start | Orchestrator plans, Qwen codes | Medium | ☐ |
| M4.5 | Review of M4 and the v0.2.0 tag (versions follow the milestones) | Adam signs off. **◆ DOGFOOD 3: Vermilion is Adam's primary editor for this repo; CLion stays only as the host of Qwen (Air plugin / OpenCode)** | Adam | Tiny | ☐ |
| M4.6 Δ | The snap: one `vermilion` snap holding both editors, with classic confinement requested as an IDE (ARCHITECTURE.md 7.12) | It installs from the Snap Store and opens files anywhere | Orchestrator plans, Qwen codes; Adam publishes | Tiny | ☐ |

## M5: Agent core (v0.3.0)
**Status**: ☐ · Size: 93 points, 23% of the work

- The agent is local first, talking to llama.cpp through the OpenAI-compatible API; ARCHITECTURE.md 7.6 describes its thirteen tools, the staged edits and the pending-changes bar, and `docs/ideas.md` keeps the other providers and MCP.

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
**Status**: ☐ · Size: 40 points, 10% of the work

- One monitor program, `ctxmon`, shows the llama.cpp servers and this PC (processor, every GPU, fans, memory and swap), as does the IDE's ctxmon tab, with the PC readings taken from a C sensor library parked in `reference/pcmon/` until M6.2 (Adam, 2026-12-02; details in `docs/gate-details.md`).

| Gate | Work | Done when | Who | Size | Done |
|---|---|---|---|---|---|
| M6.1 Δ | Remove all Python: inline C++ case tables replace the oracle's JSON in the ctxmon tests; delete `ctxmon_gtk.py`, `tools/ctxmon_oracle.py` and the fixtures' `expected/`; `SourceCheck.Repo` fails on any tracked `.py` file | No `.py` file in `git ls-files`; same test count, all passing | Qwen | Medium | ☐ |
| M6.2 Δ | The sensor library (C) into `src/ctxmon/sensors/`: renamed, in Vermilion's format and checks, the import audited; the stronger GPU reader kept (`vram.*` goes); its tests in GoogleTest | Tests pass on the fake machines and the captures; the checks cover `.c` files | Orchestrator plans, Qwen codes | Very large | ☐ |
| M6.3 Δ | Captures and `ctxmon --sensors`, `--capture`, `--load`; the root helper `ctxmon-swap-helper` with its polkit policy and install rules | Tests incl. the helper's argument checks; a subagent has reviewed the helper | Orchestrator plans, Qwen codes | Large | ☐ |
| M6.4 Δ | Settings in `settings.ini` and the feeds: log tail with `GFile` async reads, `/slots` and `/props` with libsoup async, a poll timer per server, the sensors on a worker thread | Tests with a fake transport, a temp log and a fake machine; names fixed | Plan first (rule 10) | Large | ☐ |
| M6.5 Δ | The window's content in `src/ctxmon/ui` (design talk with Adam first): server cards and graphs, the PC sections with "Move swap to RAM" and swappiness, `GNotification` warnings, the terminal (VTE; first built here) | Behaves as recorded in gate-details (Adam checks) | Qwen (split as needed) | Huge | ☐ |
| M6.6 Δ | Standalone `ctxmon` executable (application ID `io.github.adamjeremy_sk.Ctxmon`; own window, the same content, no editor; one command line for the servers and the sensors) | Runs without the editor; watches a real llama.cpp server and this PC | Qwen | Medium | ☐ |
| M6.7 | ctxmon tab in the Panel of `vermilion-ide`, hosting the M6.5 content; also adds the offer of this tab to the agent's setup dialog (M5.8) | Tab shows the same content as the standalone program | Qwen | Small | ☐ |
| M6.8 | The Terminal tab in the Panel, with its menu, reusing the terminal built in M6.5; firm since M3's design (2026-12-08) | A shell runs in the tab | Qwen | Medium | ☐ |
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
| M8.2 | The New Project wizard's language, build preset and skeleton, its `PROJECT.md`, and linked subprojects (projects themselves arrive in M3) | The wizard writes `PROJECT.md` and a skeleton that builds | Plan first | Very large | ☐ |
| M8.3 | Slash commands and the gate framework | `/gate` shows a copyable prompt; `/audit` issues a verdict | Plan first | Very large | ☐ |

## M9: Release (v0.9.0, then 1.0.0)
**Status**: ☐ · Size: Huge (10 points, one gate), 2% of the work

- The three programs (`vermilion`, `vermilion-ide`, `ctxmon`) ship through the PPA and the GitHub release, with its `.deb` and its `.tar.gz` holding `install.sh`, as the light editor has since v0.1.0, and through the snap of M4.6, with Depends and Suggests tying the packages together (ARCHITECTURE.md 7.12).
- There is no AppImage, and the `.rpm` packages, with the Fedora virtual machine they need, are parked in `docs/ideas.md` (2026-11-13).
- The README and the pages in `docs/about/` are brought up to date, and a NOTICE lists third-party material once any is bundled, which none is since M2.7d deleted xxHash (Adam, 2026-12-04).
- **REUSE certification**: every older file receives its header, or a `REUSE.toml` annotation where a fixture, image or other file cannot hold a comment, and `reuse lint` passes and joins CI, while files made after 2026-11-17 comply already.
- Each program has a manual page, as the light editor has had `vermilion.1`, written by hand, since M2.9b.
- The version tag, and the checklist of manual tests
- Then `1.0.0-beta.N` builds run for 8 weeks, preceded by the security model pinned on 2026-11-08, while a short SECURITY.md came earlier with M2.11, and `1.0.0-stable` follows, with `-stable` and `-beta` branches.

## Backlog (not scheduled)
Agent shell confinement (Bubblewrap), multi-cursor editing, a theme system, SSH, session restore beyond the file tabs that M2.7 reopens, and indexed search were all considered and dropped from the first scope on 2026-11-05.
Only an MCP server, which lets outside agents use Vermilion's tools, remains planned for after 1.0.0-stable (Adam, 2026-11-29), while spell checking, printing and git integration wait unscheduled in `docs/ideas.md`, and a plugin system is not planned by the maintainer but open to a contributor through an accepted issue (Adam, 2026-12-04; M2.11, 2026-12-07).
New ideas go to `docs/ideas.md`, and before 1.0.0-stable the roadmap grows only by Adam's decision (2026-12-02: M2.8; 2026-12-03: M2.7d; 2026-12-04: M2.9b, M2.10 and M4.6; 2026-12-05: M2.11; 2026-12-08: M3's thirteen gates, M4.4b and M4.4c).
