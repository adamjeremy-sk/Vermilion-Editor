# Gate details and notes: Vermilion Editor

The detail behind the gates of `docs/roadmap.md`, which keeps one short row per gate and marks with Δ each gate that has an entry here. Here are the longer descriptions, and the notes the marks in the Done column point to. The line rule of the roadmap applies here too: no line has more than 60 words.

## M0: Reset and foundation

### Notes

\* Every gate committed and pushed; 67 tests. Milestone review: `docs/milestones/M0-review.md`.

## M1: Model monitor logic (core, tests from the Python oracle)

### Notes

\* Every gate committed and pushed; 117 tests. Milestone review: `docs/milestones/M1-review.md` (held 2026-11-08, before the M1.7 hardening gates; outcome appended).

† 103 tests.

‡ 109 tests.

¶ 117 tests.

## M2: Editor

### Gate details

- **M2.0** has two spikes.
  - (a) GtkSourceView with a 50 MB file: measure open time, scrolling and memory.
  - (b) Look spike: one bare window with a menu bar, a notebook with an editor, a status bar and the classic stylesheet in a light and a dark palette (ARCHITECTURE.md 7.10). It also checks how GTK 4.14 reports the system dark mode.
  - If the CSS fights GTK, fall back to the lighter touch: grey, flat buttons, tight spacing.
- **M2.1** builds the main window.
  - Menu bar (File, Edit, View, Help at first), no toolbar, and a status bar with Line/Column, INS, Language and Tab Width panels. Every command is a `GAction` shared by menu and shortcuts.
  - Document tabs: fixed width of 18 characters with an ellipsis, tooltip with the path, unsaved marker, middle-click close, drag to reorder, arrows and wheel on overflow. The close button sits at the tab's right edge (a bold `×` in a raised bevelled square of about 16 px). Tabs never stretch to fill the strip.
  - An untitled document at start (lowest free number). Closing an edited tab, or quitting with edited documents, asks Close Without Saving / Cancel (Save joined at M2.2).
  - Closing the active tab selects its left neighbour (right if it was first); closing a background tab keeps the active one. Closing the last document leaves a blank window with every document command greyed out (ARCHITECTURE.md 7.10).
  - Adam checks the look, including the fused selected tab and the sunken editor well (light palette only; dark and Follow system arrive with M2.5).
- **M2.1c** application icons.
  - Rename `res/vedt/Vermilion Editor Icon.svg` to `vermilion-icon.svg` (README reference updated, rule 8 proof).
  - Every build renders both SVGs to PNG with `rsvg-convert` (`librsvg2-bin`; configure stops with the package name if it is missing): `vedticon.svg` at 16 and 24 px, `vermilion-icon.svg` at 32, 48, 64, 128 and 256 px.
  - The PNGs are compiled into the resources under `icons/<n>x<n>/apps/`, named by the application ID; GtkApplication adds that path to the icon theme. GTK picks the small icon for the title bar and the large one for the panel, Alt+Tab and About. The resource test checks every size. Fully dictated.
- **M2.1d** continuous integration (build infrastructure, ahead of M2.2).
  - The workflow `.github/workflows/ci.yml` runs on every push and pull request to `main`, and since 2026-11-21 on every push to a `gate/**` branch.
  - A clean Ubuntu 24.04 runner installs the README's packages (without `clang-tidy`), configures, builds and runs the full `ctest`, including `SourceCheck.Repo` and `Format.Check`. UI tests that need a display run under `xvfb` since M2.6 (step 14b).
- **M2.2 Open.**
  - Before a file loads, the core `TextScanner` reads it once in 64 KiB blocks ("Checking … P%") and decides the encoding: a strict whole-file UTF-8 check, a UTF-8 or UTF-16 byte-order mark, else Windows-1252, or Latin-1 when one of its five undefined bytes occurs.
  - It also decides the line endings (a file with several kinds shows "Mixed" and saves with the ending most lines use), the longest line, and whether the file is binary (a NUL byte).
  - GtkSourceView then loads with exactly that encoding and no language; the language is set after the load (M2.0a).
  - A binary file, or a line longer than 350,000 characters (Adam measured 500,000 and it still felt fine; a setting at M2.5), asks "Open Anyway / Cancel". A binary file opened anyway, and one whose bytes had to be escaped, are read-only.
  - Word wrap is off when a file opens, is switched on per document, and is never asked or saved as a default. The dialogs start in the home folder.
- **M2.2 Save.**
  - File → Save (Ctrl+S) and Save As… (Ctrl+Shift+S) go through `GtkSourceFileSaver`: a new copy beside the original, flushed and swapped in, so a failure leaves the original; no backup files.
  - The implicit trailing newline is off so a file round-trips byte for byte; the byte-order mark stays in the text as U+FEFF.
  - A file changed on disk asks "Save Anyway / Cancel". Save As refuses a path open in another tab. The document is locked while it loads or saves; errors keep it unsaved and give the reason.
- **M2.2 Questions and status bar menus.**
  - Closing an edited tab asks Save / Close Without Saving / Cancel (untitled: Save As first; cancelling it cancels the close). Quitting asks about each edited document in turn, selecting its tab; Cancel stops the quit.
  - The Encoding panel opens "Reopen as" (UTF-8, UTF-16 LE and BE, Windows-1252, Latin-1; with unsaved edits it asks Save and Reopen / Discard Changes and Reopen / Cancel) and "Save as" (the same plus UTF-8 with BOM).
  - The Line Ending panel converts to LF, CRLF or CR at the next save.
- **M2.2 Process.** Measured by Adam: a 38.9 MB file saves in 6.5 s with the window usable. First gate of the Qwen-writes-implementations trial: Qwen wrote the core `.cpp` files, `document_saver.cpp` and the status bar; the Orchestrator dictated headers, tests and the rest of the UI.
- **M2.2b** Help → Index.
  - Every `docs/manual/*.md` is collected by CMake into the resources (a new topic needs no code change) and shown in a separate read-only window (F1; a second Help → Index brings it forward) that opens on `index.md`. It replaces a separate Help → Keyboard Shortcuts item.
  - The window has labels and grids, links between topics that replace the page, and Back and Index buttons (Alt+Left) over a tested page history.
  - A small renderer handles a Markdown subset (headings, paragraphs with joined source lines, lists, bold, inline code, tables, links to topics; anything else shows as plain text), tested without a display.
  - A test checks that every manual file is in the program, linked from the index and inside the subset.
- **M2.2c** crash recovery (a basic editor function, not a new feature; talk held and decided the same night).
  - Every edited document, untitled ones included, is copied to a recovery file in `$XDG_STATE_HOME/vermilion/recovery/<program>/` (`light` for `vermilion`, `ide` for `vermilion-ide`). The copy is made 5 s after typing stops and at the latest 30 s after the first unsaved change. Saving or Close Without Saving deletes it.
  - A large document times its own main-loop freeze and the next copy waits at least 20 times that.
  - Above a ceiling size there is no copy and the status bar says so. The ceiling is counted in characters (fixed at 100,000,000 from Adam's run on the 39 MB file; the copy logs its hold, nothing is measured outside the repo).
  - Files and folder are private (0700 and 0600) and barred to the agent's file tools. The file format was planned with Adam first (AGENTS.md rule 10).
  - At start-up each leftover copy is offered in turn with the time of the copy and of the file: Recover, Discard or Decide Later (Recover All when more than one waits). The Compare button came with the diff view (M2.6).
- **M2.4** file monitor and the external-change policy (design talks decided with Adam; ARCHITECTURE.md 7.1 "External changes as built").
  - A clean tab whose file changes reloads by itself (10 MiB or less): undo cleared, cursor and scroll kept, the status bar says so. An edited tab, or a clean tab over 10 MiB, gets a banner: Reload, Keep mine (Reload, Ignore when large). Show diff joined at M2.6 (not on the large-file banner).
  - A deleted or moved file keeps its tab and text, is marked as needing a save and keeps its recovery copy; its return reloads a clean tab or shows the banner.
  - Our own saves, `touch` and a rewrite of identical text show nothing: time and size first, then a hash of the bytes (xxHash, vendored in `third_party/xxhash`, until M2.7d replaced it with `vh64`).
  - Only the active tab is watched (300 ms debounce); a background tab is checked when selected, every tab at quit, and a tab when its close button is pressed.
  - File → Reload from Disk (Ctrl+R) reloads even an unchanged file. An edited tab asks first; a clean file over 10 MiB asks with "Do not ask again", which is saved as `[files] confirm_large_reload` in `settings.ini`. The Settings window offers it from M2.5.
- **M2.4b** files from the command line (split off from the light program's gate, now M2.9; the program takes files before it is the light program).
  - `vermilion file1 file2 ...` opens every file, in order, one after the other (a queue in `FileOpener`); a second launch while the editor runs opens its files in the running window. Relative names are taken from the launching folder. The program has `G_APPLICATION_HANDLES_COMMAND_LINE`; a launch without files is an activation; `--help` and `-h` are answered by the program.
  - A name that does not exist is asked about on the launching terminal, `'name' does not exist. Create it? (Y/n)`, and an empty file is created on a yes (a terminal question, not a dialog; Adam, 2026-11-19). The lines are read asynchronously, so the editor stays usable while a question waits.
    Without a terminal nothing is asked or created and the status bar says "does not exist".
  - Folders and other entries that are not files are refused on the terminal and in the status bar. The same name twice opens once. An untouched blank start document is replaced by the first file that opens.
  - New manual topic "Command-line options"; M2.9 keeps the rest (the single-instance rule, desktop entry, application ID).
- **M2.5** settings (built; ARCHITECTURE.md 7.1 "Settings as built").
  - A modal Settings window (OK, Cancel, Apply) with the tabs Appearance, Editor and Files, opened from Tools → Settings… and Ctrl+Comma, and the key file `settings.ini`.
  - Settings: colour mode Light, Dark or Follow system (two classic palettes; the schemes `vermilion-classic` and `vermilion-classic-dark`), the current-line band, the editor font (default: the system monospace), tab width 4 or 8 (the Tab key inserts spaces), the large-reload question and the long-line limit.
  - Changes show 100 ms after Apply, with no restart and no preview.
  - Left out on purpose (Adam, 2026-11-19): style presets, a Colour Mode menu item and Zoom (parked in `docs/ideas.md`).
- **M2.5b** Help window (built; ARCHITECTURE.md 7.10, "Manual"; a Windows 98 Help screenshot was a layout idea only).
  - The Help → Index window (M2.2b) has a side pane on the left with a **Contents** tab (the topics in the order of the index, each with its headings; the current topic open).
  - The **Search** tab has a box with Match case, Whole word and Regex, one result row per page with a count and a snippet, and Previous and Next.
  - Text-only buttons **Hide**/**Show**, **Back** and **Forward** at the top, a status line at the bottom. Keys: Alt+Left, Alt+Right, Ctrl+F, F3, Shift+F3 and the zoom keys. No Index tab or button.
  - The page is one read-only text view in the system monospace font and the program's colours. Text and tables follow the window width; the highlights follow the last search on every page.
  - The manual is read in the background after the first window shows (`ManualLibrary`, `BackgroundScope`; ARCHITECTURE.md 5). The program bundles no font (Adam, 2026-11-23).
- **M2.6** diff (built; ARCHITECTURE.md 7.1, "Diff as built"; the diff is part of the light editor `vermilion` too).
  - **Engine** in core: lines numbered through a hash table, the common start and end stripped, anchors (lines that occur once on each side, patience style), then linear-space Myers between them (`myers_diff`, the one function another algorithm such as histogram would replace). Whole lines only: no word highlights (Adam, 2026-11-27).
  - **Engine limits**: a cap of 10,000 differing lines per gap and a work limit of 200 million steps, counted and never timed; a place past a limit is one replaced block with a note.
  - **Limits**, each a plain message: a side over 10 MiB, a binary file, a line over the long-line limit of Settings, bytes not valid in the file's encoding, over 1,000,000 lines.
  - **The Compare window** (`DiffWindow`, one window reused by every request): two read-only panes side by side with filler rows, whole-row colours painted by the panes themselves (A11), a stronger band for the current change, syntax colours per pane. It shows a snapshot with its time in the pane titles.
  - **In the window**: F3 and Shift+F3, scrolling linked by row, folds of unchanged lines behind marker rows (a click, Show All or Fold Unchanged, F4), Refresh (F5), Find (Ctrl+F or the Find button), Escape.
  - **Ways in**: Tools → Compare with Disk (Ctrl+D), the Show diff button of the external-change banner (M2.4), the Compare button of the crash-recovery question (M2.2c), and `vermilion --diff FILE1 FILE2` (alone, with its own look, when the editor is not running).
  - **On the way**: the editor guesses a file's language from its base name and the content type of that name, so `CMakeLists.txt`, `Makefile` and `.bashrc` are coloured (A16); `.clang-format` puts braces around every body (`InsertBraces`, step 4b0); CI reuses compiled files on gate branches and, since step 14b, runs the display tests under `xvfb`.
  - The agent's Review and the per-hunk controls (M5.6b, M5.11b) use it later.
- **M2.7** the start of the window and its tabs (Adam, 2026-12-02; the design and the plan are `claude/M2.7_design.md` and `claude/M2.7_plan.md` in the claude.ai Project; as built: ARCHITECTURE.md 7.10, "Start state and closing", "Start size" and "Start as built", and the manual topics "The window and tabs" and "Settings").
  - The main window opens at the size of Settings → Appearance (1100 x 700, from 640 x 400 to 7680 x 4320, with "Use current size"), shrunk to fit the largest screen, or maximized ("Start maximized", off).
  - No size or position is remembered: GTK 4 cannot place a window, so the desktop places it (the reasons are in ARCHITECTURE.md 7.10; the manual has the line for xfwm4's centring).
  - Settings → Files, "When Vermilion starts": Open a blank page (the default), or Reopen the tabs from last time. Files from the command line open instead.
  - The file tabs open at every quit are kept in `$XDG_STATE_HOME/vermilion/state.ini` (group `[light]`) and come back at a plain start in their order, the same tab active, after the recovery question; skipped files are named by full path after "Not reopened:" on the status bar.
  - The last tab closed leaves the window open and empty, in the light editor too. The start settings act at the next start. Settings stays tabs only, with at most one row of nested tabs (Adam's rule for later).
  - Rejected: reopening at the cursor line (not parked). "A blank window" waits for the IDE (M3.0).
  - Built differently from the plan: no `DocumentTabs::order()` (the document list follows a dragged tab), and the command line's pending status line now waits until no page is loading (a load's "Opened" line had hidden it since M2.4b).
- **M2.7b** *(not used)*: the light program's number until 2026-12-02, then M2.11 so that the gates of M2 read in order, and M2.9 since 2026-12-04 (Adam). Older records use the earlier numbers.
- **M2.7c** File → Open Recent (Adam, 2026-12-03; the design and the plan are `claude/M2.7c_design.md` and `claude/M2.7c_plan.md` in the claude.ai Project; as built: ARCHITECTURE.md 7.10, "Open Recent as built", and the manual topics "Opening and saving files" and "Settings").
  - A submenu under File → Open…: at most six files, the newest on top, by name only (two files of the same name look the same); Clear Recent under a separator; an empty list shows a greyed "No recent files". No access letter: Alt+F and the arrow keys reach it.
  - A file goes to the top when a tab opens it (File → Open, the command line, "Open with", Open Recent, a file the command line created) or when a save gives it a new name. Not for a file already open, reopened tabs, recovered documents, Compare-only files, reloads, or a save to its own name.
  - A file that is gone is named by its full path on the status bar and leaves the list; any other failure keeps it. The entries are not checked when the menu opens.
  - Vermilion's own list in `state.ini` (the key `recent`, one group per program), written at every change. It does not follow the start choice of M2.7, which gained no new choice.
  - Rejected: GTK's shared list of recent files, numbers or folders in the menu, a question before Clear Recent, greying or keeping entries whose file is gone.
- **M2.7d** our own file hash, `vh64` (Adam, 2026-12-03; the plan and its probe are `claude/M2.7d_plan.md` and `claude/M2.7d_probe.md` in the claude.ai Project; as built: ARCHITECTURE.md 7.1, "File hash as built").
  - Debian Policy wants a Debian package to use the system copy of a library that Debian has. Adam chose a hash of our own, a drop-in for the vendored xxHash, over the system `libxxhash`.
  - `vh64` in `src/core/file_hash.cpp` behind the same functions (`StreamHasher`, `hash_bytes`, `hash_file_blocking`), so no caller changes. Safe because no hash is written to disk: recovery copies and `state.ini` hold none.
  - The design, of three options (our own; XXH64 written from its description; FNV-1a 64): our own. Four lanes of multiply and rotate, the length, SplitMix64's final scramble; constants from square roots and the golden ratio; bytes read in a fixed order, so every machine gives the same hash.
  - Tests: pinned values on every path; any block split gives the one-call hash; mixing checks (every input bit reaches every output bit; zero runs of every length differ; any one-byte change changes the hash; any memory offset gives the same hash). One SMHasher run in the cloud for the record.
  - A deliberate change of the algorithm or its constants repeats the SMHasher run before it is committed.
  - `third_party/` (only xxHash) is deleted, and `LICENSES/BSD-2-Clause.txt` with it: `reuse lint` lists GPL-3.0-or-later as the only licence in use. No dependency is added.
  - Its own gate right after M2.7c, before M2.8 (Adam, option 1 of 3).
- **M2.8** auto-indent and bracket matching (Adam, 2026-12-02).
  - Auto-indent: a new line starts with the indentation of the line above (GtkSourceView's own, off by default there). A check box on the Editor tab, on by default.
  - Bracket matching: with the cursor beside a bracket, it and its partner are shaded. GtkSourceView does it by default, so the editor shows it today. It becomes a check box on the Editor tab, off by default.
  - The gate's plan proposes the `settings.ini` keys. Decided (Adam, 2026-12-03, 17:31; `claude/M2.8_plan.md`, section 2): `[editor] auto_indent` (true) and `[editor] highlight_matching_brackets` (false); both carried by `EditorLook`, so Apply reaches every open tab at once; the Compare panes keep both off; GtkSourceView's own indenter, unchanged (Shift+Enter does not indent).
  - **Amendment 1, the Settings layout** (Adam, 2026-12-03, 18:13 to 18:34; plan section 6; mockup A of two): the Settings window's tabs in two columns, words first, then the check boxes in one column; every control at one x on all tabs and as tall as the Colour mode drop-down (the rule from then on);
    the Editor tab's two notes go to the manual (tooltips later, `docs/ideas.md`); "Font:" and "Starting window size:" go, "Long line limit:" replaces the Files sentence. Steps 3 to 5, then the sweep.
  - **Amendment 2, short labels** (Adam, 2026-12-03, 22:11 to 22:24; plan 6.5): Highlight current line, Use system font, Auto-indent, Matching brackets, On start (Blank page, Reopen last tabs), Long line limit, Ask before reloading files over 10 MB (its letter moves from A, Apply's, to R).
    The rule from then on: every label in the program, menus and Settings alike, is a short phrase, never a sentence; the details are in the manual. Step 5b deletes the old column helpers in a step of its own; the sweep rewrites all 13 manual topics, shorter and denser.
- **Removed on 2026-12-04** (Adam): spell checking (M2.9, added 2026-12-02) and printing (M2.10, back from the dropped features that day). What was known about both is in `docs/ideas.md`. The light program became M2.9, and M2.10 is the README with the wiki.
- **M2.9** the light program (numbered M2.7b until 2026-12-02 and M2.11 until 2026-12-04; its talk held 2026-12-04, ARCHITECTURE.md 7.12).
  - **The first release (Adam, 2026-12-02).** M2 ends with the release of the light editor alone as v0.1.0, after M2.9b, M2.10 and M2.11; the IDE follows in v0.2.0 (M3 and M4).
  - **The distribution talk (Adam, 2026-12-04)** decided how v0.1.0 ships (ARCHITECTURE.md 7.12, "How it ships"); the packaging is its own gate, M2.9b.
  - The M2 code becomes the static library `vermilion_editor` in `src/ui/`, and `vermilion` a thin `main` in `src/apps/vermilion/` (no `--feather` flag); later programs get `src/apps/vermilion-ide/` and `src/apps/ctxmon/`.
  - `vermilion [file...]`: files from the command line (done in M2.4b) and from "Open with", its own application ID, the single-instance rule; it stays open and empty when the last tab closes (M2.7).
  - The desktop entry `io.github.adamjeremy_sk.Vermilion.desktop`, claiming `text/plain` only (ARCHITECTURE.md 7.12), and CMake install rules for the binary, the entry and the icons; the hands-on check installs with `cmake --install` into `~/.local`, and M2.9b's packages build on the same rules.
  - Found in Adam's hands-on of step 3 (2026-12-05; step 3 fix 1): the entry also claims `application/x-zerosize`, the type of an empty file without an extension. A direct install rebuilds the icon cache of its prefix when one is there, because GTK trusts an old cache and showed no icons (Adam, option A, 21:25); it never creates one.
  - Measured on the way: 45 of 46 common source and config types inherit the entry through `text/plain`; with no default of their own, `.cpp`, `.py` and `.sh` defaulted to Vermilion after the install into `~/.local`.
  - The menus File, Edit, Search, View, Tools and Help (Tools kept, Adam 2026-12-04), the start choices of M2.7, recovery folder `light` and the group `[light]` of `state.ini`.
  - A ctest (`LinkCheck.Vermilion`) checks that the executable links no VTE, libsoup, libsecret, agent or ctxmon code. The start was measured (¶¶¶; ARCHITECTURE.md 5, "Start timing as built").
  - Step 4 in three parts (2026-12-05). 4a: the clock in core (`start_timing`: field 22 of `/proc/self/stat`, the boot clock, the line text, the switch) and `ManualLibrary::load_now()`, which `MainWindow::show_help` calls, so `HelpWindow` keeps its "Loading..." state for any other caller.
    4b: the start lines and `VERMILION_NO_WARMUPS` in the program. 4c (Adam, 21:57, option A): an `Open:` line for every file a tab opens: its read, its language (GtkSourceView loads a language's file on first use) and the next frame, under `G_MESSAGES_DEBUG=vermilion` only.
    4c went out in two parts: 4c1 the times (`open_timing` in core, `EditorPage::load_times()`, `FileOpener::check_us()`), 4c2 `OpenReport` and the lines.
  - Found at 4b (2026-12-05): under a window manager the manual's warm-up sometimes ran before the first frame, so the warm-ups now start at the first idle moment after it (Adam, 22:45, option 1 of 2; ARCHITECTURE.md 5).
  - Hands-on C also opened a `.txt`, `.cpp`, `.py`, `.md` and a large file, each type twice, and ran one start after emptying the file cache (`sync; echo 3 | sudo tee /proc/sys/vm/drop_caches`).
  - Later command-line options go into the manual topic Command-line options (created in M2.4b).
- **M2.9b** packaging (Adam, 2026-12-04; ARCHITECTURE.md 7.12, "How it ships").
  - CI builds and tests on Ubuntu 24.04 and 26.04 (GitHub's hosted runners) and 26.10 (its container on a hosted runner). Package builds do not treat warnings as errors.
  - Before the plan, the Orchestrator builds the tree against 26.04 and 26.10 in the cloud, so the fixes the newer GTK and compilers need are known.
  - `debian/` in the repository: a `3.0 (quilt)` source package, its tarball from `git archive` of the tag without `debian/`, versions like `0.1.0-1~ubuntu24.04.1`, the Debian copyright file, and an AppStream metainfo file.
  - The PPA `ppa:adamjeremy-sk/vermilion` (made 2026-12-04, `amd64` only) builds 24.04, 26.04 and 26.10; one upload script loops over the three, signed with Adam's key (`BD192105D1EA9F985672CA36270B03703093AFC7`, registered on Launchpad).
  - **◆ DOGFOOD 1** (Adam, 2026-12-04, moved from M2.9): once the PPA's three builds pass, Adam installs `vermilion` from it in place of gedit and Mousepad. That upload comes before the v0.1.0 tag, so it carries the pre-release version `0.1.0~rc1`, which 0.1.0 replaces (Adam, 21:22).
  - A release workflow on a `v*` tag makes a draft GitHub release: one `.deb` built on 24.04 (the 26.04 and 26.10 builds install it once), the `.tar.gz`, the source tarball and `SHA256SUMS`.
  - `install.sh` in the `.tar.gz` installs into `~/.local` without a password, checks GTK 4, GtkSourceView 5 and glibc, refreshes the menu and icons, uninstalls, and warns about a `.deb` install; a test runs it in a throw-away home folder.
  - **Make default** (Adam, 2026-12-05, 21:25 to 21:32, option A twice): `vermilion --make-default` sets the defaults of the user who runs it, through GIO in their own `~/.config/mimeapps.list`, and a matching option undoes them. `install.sh` asks "Make Vermilion your default text editor? [y/N]" and calls it on a yes; Enter,
    no answer or no terminal is No, and `install.sh --make-default` says yes without asking, for a scripted install (Adam, 21:32).
  - The `.deb` and the snap ask nothing about defaults: apt installs as root for the whole machine, and each user's own choices would win anyway. The manual and the PPA's description give the command.
  - **Updates for the GitHub `.deb`** (Adam, 2026-12-05, 21:47, option A): its install asks through debconf whether to add the PPA, default Yes, as VS Code's `.deb` does. A yes writes a `sources.list.d` entry for the machine's release and the PPA's signing key, trusted for the PPA only (`Signed-By`).
    The entry is skipped when the PPA is already set up, which covers the PPA's own package, and on a release the PPA does not build; a purge removes the entry and the key. PPA versions sort at or above the GitHub `.deb`; the question's wording is settled in the plan.
  - The types: a fixed list in the program, tested, which the manual prints: plain text and the common source and config types, and empty files; not HTML, SVG, CSV or `.desktop` launchers, which other programs open. The exact list and the option names are settled in the plan.
  - No NOTICE file: nothing third-party is bundled, which the README says from M2.10.
  - Estimated Small (500 to 1,000 lines), Medium if the newer GTK needs real fixes. Adam's part: at each release the tag, the draft and the upload script (the key and the PPA exist since 2026-12-04).
- **M2.10** the README and the pages for visitors (Adam, 2026-12-04; replanned 2026-12-07, record `claude/M2.10_plan.md`).
  - Planned as a GitHub wiki; the design talk (Adam, 2026-12-07, 12:33 to 12:54) put the pages in the repository instead, under `docs/about/`, because GitHub hides a wiki from search engines below 500 stars.
  - Pages in the repository change with the code on the gate branch and are kept by each tag. The wiki is turned off in the repository's settings.
  - One home per fact: the README's features table and its "Built so far" table left, since the manual and the roadmap rows hold the same facts. Seven short pages (`index`, `comparison`, `plans`, `files-and-folders`, `building`, `repository-layout`, `development`) summarise and link the internal docs; one `REUSE.toml` entry covers them, and CI skips a push that changes only them.
  - The comparison sets the light editor beside gedit, Mousepad, Notepad++ and Crimson Editor, and the planned IDE beside Zed and Notepatra (Adam, 13:09 to 13:27): Yes or — in each cell, a plugin from another project not counted, a one-person project named by its author with a link.
  - Every docs sweep checks each editor's latest version in its own repository and updates "*Data updated on YYYY/MM/DD*".
  - The README is a front page of 106 lines with absolute links, which also work in the `.tar.gz` copy (Adam, option B).
  - It holds the progress bar, the CI, Tests, Light editor and IDE badges, the screenshot, what it is, installing, the quick build, how it is developed, feedback and contributions, the licence. The Tests count and the two status badges are static and change at a sweep (Adam, 13:47 to 13:53).
  - **The status word** (Adam, 2026-12-07, 11:49 to 11:57, confirmed 13:53): the light editor is pre-alpha until M2 closes with the v0.1.0 tag, then alpha; the IDE is planned; "beta" is kept for the `1.0.0-beta.N` builds. The AppStream release type of 0.1.0 (the release candidates are `development`) is settled with the version bump.
  - The README and every page pass `docs/readability/fi.md` and then the skill `vermilion-ai-tells`; the README only after its cut (Adam, 2026-12-04).
  - Its own gate after the light program and before the v0.1.0 tag at the M2 review (Adam, option A of two). Tiny: one line of CI and no code.
- **M2.11** governance, security reporting and contributions (Adam, 2026-12-05, 21:02 to 21:07; the design talk 2026-12-07, 14:31 to 15:47, 18 decisions).
  - Governance: Adam decides, and a big change gets the label `rfc` and a stated decision date; there is no successor, so the project stops when Adam stops, and the GPL lets anyone fork it under a new name and application ID (`GOVERNANCE.md`, with the accounts and key fingerprints).
  - Security: GitHub's private vulnerability reporting only; only the newest release receives fixes, an alpha included; a report is acknowledged within 7 days and fixed in a release within 30; a crash from a crafted file counts, while hangs and wrong display are public issues (`SECURITY.md`).
  - Contributions: GPL-3.0-or-later with the Developer Certificate of Origin, a `Signed-off-by` on every commit, Adam's included, checked by the CI job `Sign-off`; contributors' copyright lines, at most five with Adam's first, then `AUTHORS.md`, checked by `SourceCheck.Repo` (`CONTRIBUTING.md`; AGENTS.md rule 5).
  - Scope: fixes are welcome; a feature, a dropped idea or a translation comes through an accepted issue and its agreed design, as a gate of its own on finished milestones only, listed in `docs/addendum.md`; the rails stay closed.
  - AI help: disclosed in the pull request; code an AI writes from instructions follows the human, orchestrator and coder protocol, with the files of every step attached as one `.zip` (`docs/contributing-with-ai.md`).
  - Branches and rules: a release branch per line from its first tag, with fixes merged upward; no force push or deletion, protected `v*` tags; CI required on `main` and `release/**`, so a gate ends through a pull request; a short code of conduct; issue forms and a pull request template.
  - On the way (Adam, 18:06 to 18:11): the IDE comes out as `0.2.0~alpha1` at M3's end, to the PPA, with `release/0.2`, which fast-forwards to `v0.2.0` when M4 closes.

### Notes

\* 117 tests; results in ARCHITECTURE.md 7.1 and 7.10.

† 131 tests. Five steps in one prompt, then STEP 4b (fixes after Adam tried the tabs) and STEP 5 (menu colours); fix 1 shortened Help → About.

‡ 132 tests. Two steps (the rename, then rendering and use). Fix 1: GTK focuses the program name when About opens, so the stylesheet now draws selected text in About without a highlight.
On XFCE with Greybird the title bar shows the window-menu arrow, not an application icon, so the badge is used where XFCE asks for small icons.

¶ 132 tests. One step; the workflow was checked as YAML before it was issued and is first run by GitHub after the push.

§ 205 tests. The core (scanner, formats, file documents, open messages), the open flow, and the save part (core, saver, status bar menus, Save, Save As, questions), then one fix (dialogs start in the home folder; Save and Reopen).
Adam's 18 hand checks of open and save matched byte for byte. Long-line limit 350,000 characters; saving 38.9 MB took 6.5 s.

‖ 259 tests. Six one-step prompts: the spans, the page blocks, the page history, the manual as a second resource, the help window, the wiring.
Qwen wrote four `.cpp` files from specifications; audits used a differential fuzz against the Orchestrator's reference code. The manual gained the topic "Using the manual".

\# 482 tests. Fifteen prompts; Qwen wrote the `.cpp` files from specs, and headers, tests and wiring were dictated. A recovered document takes over its old copy's id.
Adam's run on a 52,428,800-character file: a copy holds the main loop 95 to 125 ms, a restore of the whole text takes 976 ms, nothing felt slow. The ceiling stays at 100,000,000 characters and the text is taken in one call (ARCHITECTURE.md 7.11).

\*\* 715 tests (ARCHITECTURE.md 7.1 and 7.10). The Find, Replace and Go to Line windows, F3 and Shift+F3, the always-on current-line band, and Replace All as a cancellable sliced job that is one Undo step (STEPS 13a to 13f). Adam's hands-on list on the 50 MB file passed.
Measured: 289,088 matches replaced in 64.5 s; Undo of a 19,040-match run took 10.6 s with the window frozen (accepted; the manual documents the cost).
Known limit: highlighting every match on one huge line can freeze the window. The manual gained the topic "Find, Replace and Go to Line".

†† 970 tests (ARCHITECTURE.md 7.1). Eleven steps, 2 to 11, with the baseline replacing the recovered-document check, the controller and banner, the Reload from Disk command and the settings file; Qwen wrote the `.cpp` files from specifications, and headers, tests and wiring were dictated. The manual gained the topic "Files changed on disk".
Adam's hands-on lists passed: edits from a terminal (append, identical rewrite, touch, rename over, delete and recreate, move away and back), 12 MB and 50 MB files, two tabs, quit with a changed file, and Reload from Disk with its questions.

‡‡ 1016 tests (ARCHITECTURE.md 7.1 "Command line as built"). Five steps (1 core sorting and queue, 2 the question machine, 3 the handler, 4 the open queue in the window, 5 documents); Qwen wrote the `.cpp` files of steps 1 to 3 from specifications, headers, tests and wiring were dictated.
Fix 1 of step 3: with `G_APPLICATION_HANDLES_COMMAND_LINE` GApplication does not parse options, so `--help` tried to create a file; the program now answers `--help` and `-h` itself.
Adam's hands-on lists passed: one and several files, a relative path, the same file twice, a missing file answered y, n and Enter, a folder, no arguments, `--help`, a second launch while the editor runs, Ctrl+C during a question, no terminal, a binary file with Cancel and Open Anyway.

¶¶ 1235 tests (ARCHITECTURE.md 7.1 "Settings as built"). Steps 1a to 6: the core values and the colour mode, the dark palette and scheme, `Style`, the appearance controller and its wiring, the editor font, the page look, `SystemTheme` (Follow system), the Settings window shell, its three pages and the wiring.
Qwen wrote the `.cpp` files from specifications; headers, tests and wiring were dictated. Fixes followed steps 3a, 4 (the About logo size under Greybird and Greybird-dark), 5a (a wrong comment in the window test) and 5d (the room around the Settings tab labels, found in Adam's hands-on). The manual gained the topic "Settings".
Adam's hands-on lists passed: Follow system on XFCE in light and dark, Tools → Settings… and Ctrl+Comma, Apply, OK, Cancel and Esc, the colour mode, the font, tab width 4 and 8, the large-file settings, and a hand edit of `settings.ini` that shows at the next open.

§§ 1517 tests (ARCHITECTURE.md 7.10, "Manual"). Steps 1a to 8b, each one prompt and one commit. The core came first: tables, the page as one text, Forward, the outline, page search and result rows.
Then the page view (5a to 5m), the search highlights and the background library (6a to 6d2), the Contents and Search tabs (6e1 to 6f2), and the window (7a to 7c).
Revised on 2026-11-23 after Adam saw the first page: the bundled Fantasque Sans Mono and the fixed 100-column page were removed (steps 5f, 5i, 5m). On 2026-11-24 the side pane moved to the left.
Qwen wrote the `.cpp` files from specifications; headers and tests were dictated and built in the cloud first. Step 8a made the Help window tests share one registered application per test program; 8b corrected a comment in `manual_text.h`.
After the merge, a fix on `main` made the page wrap at whole words (it still broke lines inside words, as the fixed page had); one test added.

‖‖ 1888 tests (ARCHITECTURE.md 7.1, "Diff as built"). 47 steps, 1 to 14c, each one prompt and one commit, plus the CI change after step 7b1. The design talk (17 items) and the amendments A1 to A17 were decided with Adam, from the cloud probe (A7 to A9) to the details of Find (A17).
Steps 14a to 14c came from the docs sweep and its audit: four comments that still named the File menu; the display tests, which had skipped in CI for lack of a display; and the `--help` text, which said diff window.
The first CI run with a display still skipped 3 tests: Xvfb resets when its last client leaves, so 14b fix 1 gave it `-noreset`.
Qwen wrote the `.cpp` files from specifications; headers and tests were dictated, built and run in the cloud first and checked with mutants. Before step 9 nothing opened the window, so Adam judged cloud screenshots; from step 9 on, his hands-on lists passed after every step that changed the program, up to Find in step 13b.
Found on the way: GTK paints no paragraph background on an empty line (the panes paint their rows, A11), rows can be higher in one pane (scrolling by row, A12), and the editor's language guess missed whole-name files (A16). The manual gained the topic "Comparing with the file on disk", and its index was put in three groups (Adam, 2026-12-01).

\#\# 1987 tests (ARCHITECTURE.md 7.10, "Start as built"). Eight steps, each one prompt and one commit, with no fix round: 1a and 1b the start settings in core, 2a and 2b the state file and the reopen plan, 3a and 3b the Settings pages, 4 the start size, 5 reopening the tabs.
Qwen wrote the `.cpp` files from specifications; headers and tests were dictated, built and run in the cloud first and checked with mutants. A probe on GTK 4.14 came first (the plan, section 2).
Steps 4 and 5 were also run as the real program under Xvfb and Openbox, and that script's output judged the mutants of UI code no test reaches.
About 2,600 lines added or changed in `src` and `tests` (2,610 added, 36 removed): Large, as estimated.
Adam's hands-on lists passed after steps 3 to 5: the new Settings rows and Use current size, the start maximized and windowed, a size larger than the screen, three tabs reopened with the second active, a deleted file named.
Also a quit from the empty window, a file from the command line, a killed editor's recovery question before the tabs, and a folder refused on the command line, named once the files have loaded.
On the way: Adam's PC monitor pcmon was parked in `reference/pcmon/` for M6 (`2e16a43`), and M2 gained M2.8 to M2.10, with the light program renumbered M2.11 (2026-12-02; on 2026-12-04 M2.9 and M2.10 were removed, and the light program became M2.9).

\*\*\* 2053 tests (ARCHITECTURE.md 7.10, "Open Recent as built"). Four steps and one fix, each one prompt and one commit: 1a the list in core, 1b the open queue's mark, 2 the menu, 3 putting files on the list.
Fix 1 of step 3 (the order of one callback and three small points) is a commit of its own, because step 3 had been committed with its notes open.
Qwen wrote the `.cpp` files from specifications; headers and tests were dictated, built and run in the cloud first and checked with mutants. A probe on GTK 4.14 came first (the plan, section 2).
Steps 2 and 3 were also run as the real program under Xvfb and Openbox. That run found a GTK 4.14 trap: an entry taken out of the menu while the keyboard focus is still on it leaves the menu bar unable to open Open Recent from the keyboard, so the menu waits until the focus has left it.
About 1,660 lines added or changed in `src` and `tests` (1,595 added, 65 removed): Medium, as estimated.
Adam's hands-on lists passed after steps 2 and 3.
On the way: the orchestration documents moved into `docs/` (`a11494d`), and M2.7d, our own file hash, was added (Adam, 2026-12-03).

††† 2058 tests (ARCHITECTURE.md 7.1, "File hash as built"). Three steps: 1 `vh64` and its tests, 2 the deletion of `third_party/` and `LICENSES/BSD-2-Clause.txt`, 3 this sweep.
The design was put to Adam as options in four topics (the hash, its constants and name, the byte order, the tests). The plan's probe found the first avalanche check too weak (seven weakened versions passed it), and a stricter one replaced it.
Qwen wrote `file_hash.cpp` from a specification; the header and tests were dictated, built and run in the cloud first and checked with 17 mutants. Qwen fixed one fault of their own in step 1, which the split tests caught.
Step 2 needed a one-step exception to the "Do not touch" list (AGENTS.md rule 5, ARCHITECTURE.md 9), written before its prompt and removed by this sweep. `reuse` is not on Adam's machine, so the Orchestrator ran it in the cloud on his working tree.
About 290 lines added or changed in `src` and `tests` (253 added, 40 removed), and the 268 KB vendored header deleted: Tiny, as estimated.
Adam's hands-on passed after step 2: a `touch` and a copy back show nothing, a change from another editor reloads, and an edited tab gets the banner.

‡‡‡ 2109 tests (ARCHITECTURE.md 7.1, "Settings as built", and 7.10, "Settings window"). Seven steps, each one prompt and one commit, with no fix round:
1 the two settings in core and on the pages, 2 the Editor tab's check boxes, 3 the Settings grid, its size group and the number box heights, 4 the Appearance tab, 5a the Files tab, 5b the deletion of the old layout helpers, 6 this sweep.
Qwen wrote the `.cpp` files from specifications; headers and tests were dictated, built and run in the cloud first and checked with mutants. GtkSourceView 5.12 was probed with real keys first (the plan, section 3), and every layout step went out with pictures of the real program from its cloud reference.
Two amendments grew the gate after step 2 (Adam, 2026-12-03): the two-column layout, every control at one x and as tall as the Colour mode drop-down (mockup A of two, rendered in the real program), and the short labels.
About 1,580 lines added or changed in `src` and `tests` (1,459 added, 116 removed): Medium, against Small as estimated before the amendments; the M2 review set it to Medium (Adam, 2026-12-07).
Adam's hands-on lists passed after the UI steps: indentation, Shift+Enter, Undo after Enter and the bracket box; the three tabs lined up, their heights and access letters.

¶¶¶ 2162 tests (ARCHITECTURE.md 5, "Start timing as built" and "Open timing as built"; 7.12, "One base as built" and "Desktop entry as built"). Eleven steps, each one prompt and one commit:
1a the library, 1a2 the tests on it (the Orchestrator's one-time exception), 1b the window's program, 1c the thin program, 2 the link check, 3 the entry and the install, 4a the start's clock and Help's read at once, 4b the start lines, 4c1 and 4c2 the open lines, 5 this sweep.
Two fix rounds: step 3 (the empty file's type and the icon cache, from Adam's hands-on) and 4c2 (a dictated test assumed a quiet window 300 ms after its show; it now waits for 200 ms without a frame).
Qwen wrote the `.cpp` files from specifications; headers, tests and CMake were dictated, built and run in the cloud first and checked with mutants.
Three of 4b's mutants survived at first and were caught once the tests were hardened: a destructor that kept its idle source (the test now reuses the freed memory), a fault seen only as a GLib critical (criticals made fatal), and an idle at the redraw priority (a marker idle).
Measured on Adam's desktop: the first frame and typing at about 195 ms (173 to 212), with or without the warm-ups; a language's first load 7 to 44 ms, so none is warmed up; details in ARCHITECTURE.md 5.
About 2,360 lines added or changed in `src`, `tests`, `tools`, the CMake files and CI (2,058 added, 301 removed): Medium, against Large as estimated; the M2 review set it to Medium (Adam, 2026-12-07).
Adam's hands-on lists passed: A after 1c (nothing looked different), B after step 3 (the menu entry, Thunar's Open With, a file joining the running editor, the panel), C after 4c2 (the start and open lines, an empty file cache, all cores busy with F1).

§§§ 2258 tests (feature-designs 7.12, "How it ships as built"; ARCHITECTURE.md 4, 5, 6 and 8). Seventeen code steps, each one prompt and one commit:
1 the newer GTK, 2 CI on 24.04, 26.04 and 26.10, 3 the version and the early options, 4a1, 4a2, 4b1, 4b2 and 4c the default programs, 5 the AppStream file and the manual page,
6 the Debian packaging and the PPA upload, 6b same-size rewrites, 7 the PPA question, 7b `0.1.0~rc2` and `CHANGELOG.md`, 8 the `.tar.gz` and `install.sh`, 9 the release workflow, 9b its safe checkout, 9c a line of its notes; then 10, this sweep.
Three fix rounds (4a1, 4b2 and 8); three steps came from real runs: 4c from Adam's hands-on B, 6b from Launchpad's builders (coarse file times on kernel 6.8), 9b from the first tag (git's ownership check in a container job).
Qwen wrote the `.cpp` files and the two scripts of step 8 from specifications; headers, tests, CMake, packaging and workflows were dictated, built and run in the cloud first, in Docker images of 24.04, 26.04 and 26.10, and checked with mutants.
The PPA `ppa:adamjeremy-sk/vermilion` holds `0.1.0~rc2` for 24.04, 26.04 and 26.10 (it superseded `0.1.0~rc1` on 2026-12-07), and **DOGFOOD 1** began on 2026-12-06. The release workflow was rehearsed with the tag `v0.1.0-rc2`: every file checked, then the draft and the tag deleted.
About 3,835 lines added or changed in `src`, `tests`, `tools`, the CMake files, CI and `res` (3,781 added, 54 removed), and 328 more in `debian/`, `REUSE.toml`, `CHANGELOG.md` and `LICENSES/`: Large, against Small as estimated; the M2 review set it to Large (Adam, 2026-12-07).
Adam's hands-on lists passed: A after step 3, B after 4b2 (amendment 3 came from it), C (the first upload, DOGFOOD 1), the upgrade to rc2, and D after 9c (the tag, the draft, the attestations, the signature).

‖‖‖ 2258 tests, unchanged: the gate changed no code. Six commits: 1 CI skips `docs/about/` (Qwen, one dictated line), 2 the seven pages with their `REUSE.toml` entry, 3 the README cut from 468 to 106 lines, 4 the README rewritten with absolute links and the contributions line, then the shorter top with its badges, and this sweep.
The wiki planned on 2026-12-04 became pages in the repository at the design talk; the comparison was rebuilt like for like from each project's repository; outside contributions to the light editor open with v0.1.0.
One line of CI and no code: Tiny, as estimated; in the documents, 195 lines of pages added and the README down by 362.

\#\#\# 2260 tests (AI_ONBOARDING.md section 1, AGENTS.md rule 5, ARCHITECTURE.md 2 and 4). Each step one commit: 1 the sign-off check and CI's release branches, 2 the header rule of `SourceCheck.Repo` with fix 1, 3a and 3b the community files and contributor pages, 4b CI on pull requests into gate branches, 4a the issue forms, 6 this sweep.
Qwen wrote both scripts from specifications; their tests were dictated, built and run in the cloud first and checked with mutants (18 of 18, then 50 of 52 with two equivalent). The Orchestrator wrote every Markdown file and the forms, measured with `docs/readability/fi.md` and checked with `vermilion-ai-tells`.
Adam set the GitHub switches in step 5 (private reporting, Discussions, approval for outside contributors, merge commits only, signed-off web commits) and keeps a private record of the accounts and keys. Step 7, the pull request into `main` and the rulesets, closes the gate.
About 630 lines added or changed in `tools`, `tests`, the CMake files and CI (608 added, 22 removed; the issue forms and the pull request template are not counted): Small, against Tiny as estimated; the M2 review set it to Small (Adam, 2026-12-07). Every commit from `0a96a8f` on carries a sign-off.

## M3: Projects, the Panel and Explorer (v0.2.0~alpha1; v0.2.0 with M4)

### Gate details

- **The design** (Adam, 2026-12-08): `docs/requirements/projects-panel-explorer.md`, from M3's design talk (11:40 to 17:10, its recap confirmed at 17:14), which replaced `directory-sidebar.md` of 2026-11-05. Its section 6 gives each gate's acceptance; each gate's own plan settles the Settings keys and labels, the Panel's default sizes and the letters inside each menu.
- **Gate sizes** (Adam, 2026-12-08): Large at most where a gate can reasonably be split, so the six gates of 29 points became thirteen of 48 (roadmap, "Gate sizes").
- **M3.0** the split, then `vermilion-ide` (ARCHITECTURE.md 7.12), from the M2 review (Adam, 2026-12-07; `docs/milestones/M2-review.md`).
  - Before it grows them, the gate splits `src/ui/main_window.cpp` (408 lines, a constructor of 103) and `src/ui/document_tabs.cpp` (472), since a file over the 300-line review mark is split when it is next edited (review, decision 4).
  - A fix on `release/0.1` that touches a file split here conflicts when it is merged upward, because git follows a rename but not a split; that merge resolves it by hand (review, decision 5).
  - On 2026-12-08 no fix was waiting on `release/0.1`, and of the open bugs in `docs/ladybug.md` only two might reach these files, depending on how they are fixed: LB-18 (the focus after a menu command) and the third case of LB-3 (the check before quitting).
  - The IDE starts with the empty window every time, and it has no `--make-default` or `--revert-default`, so its `--help` lists neither (requirement 3.7 and 3.10).
  - The design talk the review asked for (decision 7) was held on 2026-12-08 and settled far more than the five places where the old requirement disagreed with later decisions.
- **M3.1** XML in core.
  - expat is a new dependency: `libexpat1-dev` in CMake, CI and `debian/control` (ARCHITECTURE.md 6). The project code lives in a library that only `vermilion-ide` links, and `LinkCheck.Vermilion` fails if the light editor links expat.
  - Our own document tree keeps comments and elements it does not know, so a file survives being saved by a program that does not know all of it; the writer is ours. A file from someone else is untrusted input, read within limits on size and depth.
- **M3.3** project commands.
  - The light editor takes the renamed File items in this gate: Open File…, Recent Files and Save File, labels only, since the actions keep their names (`win.open`, `win.save`). They reach users in `0.2.0~alpha1`, never on `release/0.1`, and the manual topics that name them change in the gate's sweep.
  - Save Project (Ctrl+Alt+S), like every new key of M3, is checked against GtkSourceView's own keys and the XFCE and GNOME shortcuts before it is built.
- **M3.5** the Panel.
  - Probe first, a restart in place: the new process must not register on the session bus while the old one still holds the application's name, or it hands its command line to the dying one. Either the old process runs the program as its last act, or the new one waits for the name to go.
  - Probe, the menu bar's width on Adam's desktop: a GTK menu bar cannot fold menus away, so the IDE's smallest window width follows the bar, measured again at each milestone that adds a menu, while the light editor keeps 640 px.
  - Switch Focus (F6) replaces the binding GTK gives the split, `cycle-child-focus`.
- **M3.8** row commands.
  - Probe: a key shown in a right-click menu without being a window-wide shortcut (F2, Delete), since the tree's keys act only while Explorer has the focus.
  - Rename edits the name in place in the tree, and Sync is greyed for an untitled tab (Adam, 17:14, with the recap).
- **M3.9** Copy or Move.
  - Probe: a folder copied, and an item moved to another disk, by our own walk, with progress and Cancel; a move on the same disk is a rename.
- **M3.11** Export and Import.
  - Probe: what GNU `tar` refuses by itself when unpacking (`../`, absolute paths, links pointing out), and so what our own check must add.
  - Only names are scanned for secrets, never contents, and the dialog promises nothing about secrets.

## M4: Build, Output, Problems (v0.2.0 with M3)

### Gate details

- **From M3's design** (Adam, 2026-12-08): Terminal, Build and the agent with no project open are decided at their own milestones (M4 to M6), and Export Project learns to leave out build output once M4 knows where that output goes.
- **M4.4b** the Search tab (M3's design, item 34).
  - Find in Files searches every file of the project, or under Explorer's top outside a project, on a worker thread, skipping binary and very large files, `.git/` and `.vermilion/flush/`.
  - Its results (file, line and the matching line) share the clickable list that M4.4 builds for compiler errors, and a click opens the file at the line. Search → Find in Files… (Ctrl+Shift+F); the Search menu becomes the tab's menu, with Focus first.
- **M4.4c** two tab groups (M3's design, items 14 and 15).
  - At most two groups: one above the other in a side Panel, side by side in a top or bottom one. Move to Other Group, in a Panel tab's right-click menu and in View, acts on the current tab; the second group appears with its first tab and goes with its last.
  - Tabs drag between the groups through GTK (two `GtkNotebook`s sharing a group name). Use current layout, in Settings, keeps the second group's tabs and its divider for every start; the gate's plan decides what happens when a kept layout names a renamed tab.
- **M4.6** the snap (Adam, 2026-12-04; ARCHITECTURE.md 7.12, "How it ships").
  - One snap, `vermilion`, holding both editors, built with Snapcraft's GNOME extension on `core24`; whether that runtime carries GtkSourceView 5 is checked first.
  - Classic confinement, requested from the Snap Store as an IDE: a strict snap could open no hidden file in the home folder and nothing outside it, and would keep its own settings.
  - It comes after M4.5, so it packs the tagged v0.2.0. Adam registered the name `vermilion` on 2026-12-04.
  - A NOTICE file if the snap bundles third-party libraries (GtkSourceView, for example). Tiny.

## M5: Agent core (v0.3.0)


### Gate details

- **M5.1** provider.
  - Fixes the schema of `agent.json`: endpoint, model, key reference `env:NAME`; a plaintext key is rejected. Plan first (AGENTS.md rule 10). Until M5.8 the endpoint is written by hand.
  - A spike inside the gate: does llama.cpp send `usage` on the last stream chunk, and does tool calling work with Qwen when the server runs with `--jinja`.
- **M5.2** permission engine.
  - Presets Restricted, Balanced, Unrestricted and Custom; rules (a glob per tool, the last match wins); hard guards (the agent cannot change its own preset or read keys); the never-send list.
  - A further hard guard in every preset (Adam, 2026-12-02): the agent's tools never run `pkexec`, `sudo`, `su` or `doas`. It also covers ctxmon's root helper (M6.3).
  - A per-preset "ask before saving" setting: on in Restricted, off in Balanced and Unrestricted. `run_command` is an always-ask tool that is off in Balanced.
  - It comes before the tools because they call it (the order was left to the Orchestrator).
- **M5.3a** the original eight tools became thirteen, in three gates.
  - Each tool is a name, a JSON schema and a function (the shape OpenAI tool calls use, so a later MCP adapter would not change the registry). Every call goes through the permission engine (M5.2). Results are truncated with an explicit marker.
  - `read_file`: a file or a folder; line ranges; a tail mode; size, line count, encoding and line ending.
  - `search`: regex, file globs, context lines, match counts, a file-name mode; it reads open buffers, so it sees pending agent edits.
  - `editor`: state only here (open buffers, active file, selection, cursor); its open and go-to-line actions come in M5.3b.
  - `git`: read-only (status, diff, log, show); commit, push and destructive git are not offered.
- **M5.3b** edit-side tools and staged edits.
  - Tools: `replace_text` (exact match; it carries the buffer version that `read_file` returned and fails if the buffer changed since), `create_file` (with an overwrite option), `file_ops` (delete, rename, copy, mkdir), `save_file`, and the open and go-to-line actions of `editor`.
  - Agent edits stay in the buffer, unsaved and undoable, until saved. An edit to a closed file opens it in a tab (there is no tab limit) and leaves it unsaved. `save_file` and the save that `run_build` makes follow the preset's "ask before saving" setting.
  - The plan settles what happens when the buffer already holds the user's unsaved changes (it asks first), and whether `replace_text` needs whitespace tolerance (OpenCode's `edit` tries several matching strategies; the expectation is that Qwen copes with exact match). Decided from the OpenCode usage log (HANDOFF.md, Backlog) and at DOGFOOD 4; `replace_lines` stays in `docs/ideas.md` until exact-match failures show.
- **M5.3c** build-side tools.
  - `run_build` refuses to compile while open buffers have unsaved changes. Restricted asks "Save N files and build?" once per cycle; Balanced and Unrestricted save the agent-touched files themselves unless "ask before saving" is on. It returns the problems parsed by the M4.4 matchers (file, line, severity, message) and always the warning count.
  - `run_tests`: a filter; passed, failed and skipped counts, where 0 tests found is a failure; warnings from the build and the test output (compiler warnings, `GLib-CRITICAL` and `GLib-GObject-WARNING` messages, sanitizer reports); "passed with warnings" is its own status.
  - `format_file`: clang-format with the project's `.clang-format`.
  - `run_command`, the always-ask fallback: it removes every variable named in `agent.json` as a key reference from the shell's environment, sees only the disk, and its changes are not tracked.
- **M5.6** change sets, lean.
  - Each agent turn is a change set kept in memory for the session. Before the first edit of a file in a turn it is snapshotted into `$XDG_CACHE_HOME/vermilion/snapshots/` (an open buffer: its text; a closed file: its bytes), so revert never depends on git.
  - Whole-turn revert: a file the user changed after the agent is asked about first; a file the agent created is removed; a file the agent deleted or renamed is restored.
  - Deletes, renames and copies made through `file_ops` are tracked (the bytes are snapshotted first). Changes made by `run_command` are not, and the manual says so.
  - Not included: persisted change sets and one undo step per turn.
- **M5.6b** reverse hunks in core.
  - A change set also keeps the agent's result and exposes its hunks (the diff of the snapshot against the result, from the M2.6 engine).
  - Reverting a hunk finds the agent's lines in the current text by exact context and puts the snapshot's lines back. It refuses with a plain message when the text there has changed since (no fuzzy matching). Accepting a hunk keeps it.
  - The plan settles what Accept writes to disk and when (per hunk, or once every hunk of a file is decided).
  - Edge cases: adjacent hunks, line shifts after an earlier revert, the end of the file, a missing final newline, CRLF, repeated lines.
- **M5.7b** pending-changes bar.
  - While a change set has unsaved or undecided files, the bar reads "N files changed: Review, Accept all, Revert all". Accept saves, Revert restores from the snapshots, Review opens the DiffView of M2.6. "Allow for this session" covers saves.
  - **◆ DOGFOOD 4:** the first try of the built-in agent against local llama.cpp on small tasks, with staged edits. CLion/OpenCode remains the primary agent until Adam judges it good enough (set 2026-11-13).
- **M5.8** setup dialog.
  - Provider type (OpenAI-compatible), base URL, the name of the environment variable that holds the key (Vermilion stores no key), model, connection test, permission preset.
  - It reads `/props` when llama.cpp answers on `127.0.0.1:8080`; the offer of the ctxmon tab joins when that tab exists (M6.7).
  - The key resolver knows `env:`; a `keyring:` reference gets "not supported in this version".
- **M5.12** request log and privacy indicator.
  - The status bar shows the endpoint as local (loopback), network (a private IP address) or remote (anything else). A hostname other than `localhost` counts as remote, because resolving it would block the main loop.
  - An append-only `requests.log` in the XDG state folder: endpoint, time, sizes, token counts, tool names; no prompt text by default, never a key.

## M6: ctxmon with the PC readings (v0.4.0)

### Gate details
Decided by Adam on 2026-12-02 (fifty-sixth chat, 20:51 to 21:44); the Orchestrator's full record is `claude/pcmon_absorption_design.md` in the claude.ai Project.
- **What comes in.** Adam's pcmon, a GTK 4 PC monitor written in C, merges into ctxmon: one monitor program for the llama.cpp servers and this PC.
  - Its code was copied without its history into `reference/pcmon/` (`2e16a43`: `src/`, `tests/` with three captured test machines, the top-level `CMakeLists.txt` and the polkit policy) and stays untouched until M6.2; nothing builds or checks `reference/`.
  - Its window is not ported: it is the behaviour reference for M6.5, and `reference/pcmon/` goes once its last part has moved.
- **One project.** pcmon, ctxmon and Vermilion read as one project developed together: Vermilion's names, format, checks and tests, and no doc calls ctxmon a port. History records (the handoff archive, git) stay as they are.
- **M6.1** Python out. The Python original stays readable in git history as a behaviour reference for M6.5. The icon `reference/ctxmon/ctxmon.svg` stays until its place is decided (ARCHITECTURE.md 7.12).
- **M6.2** the sensor library.
  - C is allowed for exactly two parts, an exception to rail 2: the sensor library (`src/ctxmon/sensors/`, GLib only) and the root helper (the C library only). Names start with `ctxmon_`, `Ctxmon` or `CTXMON_`; one `.clang-format`; `SourceCheck.Repo` and `Format.Check` cover `.c` files; AGENTS.md gains a short section for the C code.
  - The Orchestrator audits every C line that comes in, with a sanitizer run and mutants; fixes are steps of their own.
  - One GPU reader. pcmon's (every GPU: load, temperatures, fans, VRAM, integrated graphics, names from `lspci`, NVIDIA per PCI slot) is expected to be the stronger, confirmed by running both on the captures; it takes ctxmon's file rule from M1.7c (only ordinary files of at most 64 bytes), and ctxmon's `vram.*` goes.
  - Every test is converted to GoogleTest, together with its module. A sanitizer run in CI covers the sensor library.
- **M6.3** captures and the root helper.
  - `ctxmon --sensors` prints what was found, as JSON; `--capture FILE` writes the sensor files of a machine as one text file, and `--load FILE DIR` makes a folder of it again, so another person's machine becomes a test machine. Captures start `ctxmon-capture 1`.
  - `ctxmon-swap-helper`, installed in `libexec/ctxmon`, does "Move swap to RAM" and the swappiness through `pkexec`, with the polkit action `io.github.adamjeremy_sk.Ctxmon.manage-swap`. As code that runs as root it is reviewed by a subagent. The agent never runs it (M5.2).
- **M6.4** settings and feeds. One `settings.ini` for all three programs, each in its own groups (fan names, the shared-memory line, warning levels, notifications, the sections shown). No opacity and no always-on-top (the manual names the window manager's own "Always on Top"; xfwm4: Alt+Space), no theme (ctxmon follows the colour mode). pcmon's own `~/.config/pcmon/settings.ini` is not read.
- **M6.5** the window's content.
  - A design talk comes first: the layout of the server cards and the PC sections, what hides or collapses, where the options live, the key names and the command line.
  - The two graphs are a second narrow exception to "no custom drawing code" (ARCHITECTURE.md 7.10): lines and warning bands in the palette's colours, nothing else drawn.
  - The terminal stays, collapsed by default. The IDE tab shows the same content, the swap controls included.
- **M6.6** the standalone `ctxmon`. It is the first program that needs the editor's look without an editor window, so it brings one appearance mechanism for the whole program, in place of `MainWindow`'s and `DiffAppearance` (A15's option C, `claude/M2.6_design_amendment_A15.md`; the M2 review, decision 4, Adam 2026-12-07).
