<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# ladybug.md: Known bugs that do not block a release
**Purpose**: this is the project's bug tracker, which lists every known bug that does not block a release so that none is forgotten, and the bugs are fixed as there is time (Adam, 2026-12-07); a bug that blocks a release is fixed before that release and never waits here. The name is Adam's: ladybugs are red, like vermilion, and this list tracks bugs.

**Rules**: Adam decides whether a bug blocks a release, and each bug receives the next number (LB-1, LB-2 and so on), which is never reused. Each entry is a table whose rows give when and by whom the bug was found, the files involved, what is wrong and a suggested fix, which is only a starting point: the design is settled when the bug is taken up, with the options presented first, as for any other change. A fix goes through an audited step like any other change, a Qwen step when it touches code, and the fixed bug then moves to "Fixed" with the commit that fixed it, where it remains as a record.

**Sources of the first entries**: the M2 docs audit of 2026-12-07; two security reviews of `0.1.0~rc2`, made the same day for Adam by Claude Opus 5.5 and by Qwen4-Max; and four older bugs moved from the backlog in `docs/HANDOFF.md` (LB-18 to LB-21). Neither review found a memory-safety bug, since the whole test suite passed under AddressSanitizer and UBSan and about 30 million fuzzing runs over five parsers found no crash or hang, and an entry that falls under the scope of `SECURITY.md` says so.

## Open

### LB-1: `reuse lint` reads the header check's sample lines as licence lines
| | |
|---|---|
| Found | 2026-12-07, by the M2 docs audit. |
| Where | `tools/check_sources.sh` (line 35) and `tools/check_sources_test.sh` (lines 94 to 200), both from M2.11 step 2. |
| Bug | The two scripts hold sample `SPDX-License-Identifier` lines as test data. `reuse lint` reads them as the scripts' own licence lines and reports 6 invalid licence expressions. One sample names MIT, so if its quoting were ever tidied, `reuse lint` would count the test script as partly MIT. The scripts' real headers are correct, and the programs are not affected. |
| Suggested fix | Put `# REUSE-IgnoreStart` before the sample lines and `# REUSE-IgnoreEnd` after them, in both scripts. Tried in the cloud on `f428a65`: `reuse lint` then reports no invalid expression, `SourceCheck.Rules` passes all 67 checks and `SourceCheck.Repo` passes on all 533 files. |

### LB-2: A forged change on disk goes unnoticed
| | |
|---|---|
| Found | 2026-12-07, by both security reviews (Opus: Medium, reproduced; Qwen4-Max: information only). |
| Where | `src/core/file_hash.cpp`, `src/core/external_change.cpp`. |
| Bug | When a file's time or size changes, the editor hashes it with vh64 and treats an equal hash as a mere touch: nothing reloads and no banner appears. vh64 has no key and each lane step can be inverted, so anyone who can write the file can make different bytes with the same size and hash (change one 8-byte word, then put a fix-up word 32 bytes later). Opus overwrote an open script in place with such a forgery of the same 186 bytes, and the editor kept showing the old text with no banner. It needs write access to a file the user has open, for example in a shared group folder, on a network share or in a synced folder. |
| Suggested fix | Hash with SHA-256 (GLib's `GChecksum`), or with a keyed hash whose key is made at random at start-up, then revise the comment "Not for secrets" in `file_hash.h`. vh64 was chosen for speed in M2.7d, so the cost of either must be measured first. |

### LB-3: A FIFO or a device file hangs the editor
| | |
|---|---|
| Found | 2026-12-07, by both security reviews (Medium; Opus reproduced all three cases). `SECURITY.md` counts a hang as an ordinary public bug. |
| Where | `src/ui/file_probe.cpp`, `src/ui/file_opener.cpp`, `src/ui/file_inspector.cpp`, `src/core/file_hash.cpp` (`hash_file_blocking`), `src/ui/external_change_look.cpp`. |
| Bug | The editor reads some paths with a blocking `open()`, without checking that they are regular files and with no end to the read. (1) File > Open on a FIFO or on a link to `/dev/zero` never finishes: `/dev/zero` used a full core while the status bar said "Ready", and later opens queued behind it. The command line, Open Recent and the reopened tabs check the path first and refuse such files; File > Open does not. (2) An open file replaced by a link to `/dev/zero` makes the hash read forever on a worker thread. (3) An open file replaced by a FIFO blocks the worker in `open()`; with unsaved changes, Ctrl+Q then never asks "Save changes" and the editor stays open. Archives can carry FIFOs and device links, and a shared folder can swap a file under an open tab. |
| Suggested fix | Open with `O_NONBLOCK`, call `fstat`, refuse anything that is not a regular file, then clear `O_NONBLOCK`, as `recovery_store.cpp` and the diff job already do. Stop reading at the size `fstat` gave. Call `classify_path` in `FileOpener::start`. Give the check that runs before closing or quitting a time limit, after which it asks the plain "Save changes" question. |

### LB-4: The coding agent's configuration allows any shell command
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (Medium; read from the file, OpenCode not run). |
| Where | `opencode.json` at the root of the repository, which the source tarball leaves out since the M2 review. ARCHITECTURE.md section 9 lists it under "Do not touch", so any change is Adam's. |
| Bug | It sets `"edit": "allow"` and `bash "*": "allow"` with a denylist of git commands. If the patterns match the start of the command text, `/usr/bin/git push`, `env git commit` and `sh -c 'git push'` all fall through to allow, and `curl` or `wget` reach the network although `webfetch` is denied. A prompt injection in anything the agent reads could then run any command as Adam, on the machine where commits and PPA uploads are signed. OpenCode loads a project's `opencode.json` for whoever opens the repository, so contributors get the same rules. |
| Suggested fix | Set bash to `ask`, with an allowlist of what the workflow needs (`cmake`, `ctest`, `ninja`, read-only git, the `tools/check_*.sh` scripts). Keep the signing keys behind a passphrase or a hardware key. |

### LB-5: `vermilion *` runs `--make-default` when a file in the folder has that name
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (Low, reproduced). Close to the first item of `SECURITY.md`'s list: a file makes the editor change a file it was not asked to change, although through its name rather than by being opened. |
| Where | `src/core/early_option.cpp`, `src/ui/program.cpp`. |
| Bug | `--help`, `-h`, `--version`, `--make-default` and `--revert-default` are accepted in any position, and so is `--diff`; `--` does not end the options, which `early_option.h` documents as intended. In a folder holding `a.txt` and an empty file named `--make-default`, `vermilion *` made Vermilion the default for 33 of 33 types and rewrote `mimeapps.list` instead of opening the files. A file named `--revert-default` reverted them. |
| Suggested fix | Let `--` end the options, and read options only before the first file name. `--make-default` and `--revert-default` could also require being the only argument. |

### LB-6: Terminal escape codes in file names reach the terminal
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (Low, reproduced). |
| Where | `src/ui/command_line.cpp`, `src/core/open_arguments.cpp`. |
| Bug | The messages saying that a name is not a regular file, is a directory or does not exist, and the question whether to create it, print the name after `g_filename_display_name`, which keeps ESC and the other control characters. A file name carrying escape codes set the terminal's title, cleared the screen and turned the text red; a terminal that accepts OSC 52 would also let such a name write the clipboard. |
| Suggested fix | One helper that escapes C0 and C1 controls and DEL (for example as `\x1b`) in every message sent to the terminal; the window can keep the plain name. |

### LB-7: No size limit on open
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (Low, reproduced). |
| Where | `src/ui/file_opener.cpp`, `src/core/open_messages.cpp`. |
| Bug | Open asks first for binary files and for lines over the long-line limit, never for size. A 400 MB file of 80-byte lines opened with no question and used 1,119 MB of memory, about 2.8 times its size. At that rate a 2.5 GB log needs about 7 GB, enough to bring an 8 GB machine to the out-of-memory killer, which may stop another program instead. |
| Suggested fix | A large-file question with Open Anyway and Cancel above a limit (for example 100 MB, or a share of the available memory), the limit kept in Settings like the long-line limit. The probe already knows the size. |

### LB-8: `--revert-default` widens the permissions of `mimeapps.list`
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (Low, reproduced). In the scope of `SECURITY.md`: it widens who can read a file, though the file holds program choices, not secrets. |
| Where | `src/core/default_apps.cpp`. |
| Bug | `revert_default` writes `~/.config/mimeapps.list` with `g_file_set_contents`, which makes a new file with mode 0666 minus the umask: a 0600 file became 0644. A `mimeapps.list` that is a symlink, as dotfile managers keep it, ends up as a plain file (GIO's own write during `--make-default` replaces the link too). |
| Suggested fix | Keep the old mode with `g_file_set_contents_full`, and write through a symlink to its target. |

### LB-9: A non-interactive install adds the PPA, trusted for every package
| | |
|---|---|
| Found | 2026-12-07, by both security reviews (Low). |
| Where | `debian/templates`, `debian/postinst`. |
| Bug | The question `vermilion/add-ppa` defaults to `true` at priority high, so when nobody can answer (`DEBIAN_FRONTEND=noninteractive`, scripts, some installers) the PPA is added. In a Noble container, `dpkg -i` wrote the PPA's sources file with its key inline, and apt then gave the PPA priority 500 for every package. `Signed-By` correctly limits the key to this PPA, and the key matches Launchpad's fingerprint, but a taken-over Launchpad account could upload any package name with a higher version and a normal upgrade would install it. Qwen4-Max adds that Debian and Ubuntu policy discourage packages that add apt sources. |
| Suggested fix | An apt pin beside the sources file, so that only `vermilion` comes from the PPA (`Pin-Priority: 1` for every package from it, 500 for `vermilion`). Optionally, add nothing when debconf cannot ask. Qwen4-Max suggests a default of `false`; the default of `true` was Adam's decision in M2.9b. |

### LB-10: The package scripts recognise their own sources file loosely
| | |
|---|---|
| Found | 2026-12-07, by the Qwen4-Max security review (Low). |
| Where | `debian/postinst` (`remove_ours`), `debian/postrm`. |
| Bug | The scripts recognise the PPA's sources file by an exact match of its first line (`head -n 1`). The match fails if the file has CRLF line endings or a line was added at the top, and when it succeeds, `remove_ours` deletes the whole file, with any lines the user added to it. |
| Suggested fix | Look for the marker within the first few lines, and remove only the package's own entry. |

### LB-11: A pathological regular expression can freeze the window
| | |
|---|---|
| Found | 2026-12-07, by the Qwen4-Max security review (Low to Medium). |
| Where | `src/core/search_options.cpp`, `src/ui/search_session.cpp`, `src/core/manual_search.cpp`. |
| Bug | The patterns the user types are compiled with no match or depth limit of their own, and Replace All checks its time limit only between matches, so a single match with catastrophic backtracking blocks the window. PCRE2's default limit (about 10 million steps) bounds each attempt, so the user's own pattern can slow the editor badly but cannot hang it forever. |
| Suggested fix | An explicit match and depth limit, or heavy searches off the main loop under a watchdog, with the manual describing the behaviour. |

### LB-12: The recovery folder follows a symlinked directory
| | |
|---|---|
| Found | 2026-12-07, by the Qwen4-Max security review (Low). |
| Where | `src/core/recovery_store.cpp` (`write()`, `entries_of()`, `remove_leftovers()`). |
| Bug | Each recovery file is opened with `O_NOFOLLOW`, but the directories on the way to `.../recovery/light` are followed, so a symlink planted there redirects the copies of unsaved text, and their deletion, somewhere else. Planting it needs write access to the user's own `~/.local/state`, so it is a gap in consistency more than a boundary; `SECURITY.md` leaves out attacks that need control of the user's account. |
| Suggested fix | Refuse symlinked directories (`lstat` on the path), or open the directory with `O_NOFOLLOW \| O_DIRECTORY` and work relative to it with `openat`. |

### LB-13: The recovery read limit is looser than the write limit
| | |
|---|---|
| Found | 2026-12-07, by the Qwen4-Max security review (Low). |
| Where | `src/core/recovery_store.h` (`kRecoveryMaxFileBytes`, 1 GiB), against `src/core/recovery_schedule.h` (`kRecoveryCeilingChars`, 100 million characters, about 400 MB at most). |
| Bug | A damaged or crafted recovery file between about 400 MB and 1 GiB passes the size check and is read whole into memory, then copied into the text buffer, which may run a small machine out of memory. |
| Suggested fix | Bring the read limit down to the largest file the writer can make, plus its header. |

### LB-14: No limit on how many tabs reopen at start
| | |
|---|---|
| Found | 2026-12-07, by the Qwen4-Max security review (Low). |
| Where | `src/core/last_tabs.cpp` (`load_last_tabs`). |
| Bug | A `state.ini` with a very long list of files opens all of them at start: the recent list is capped at 6, the reopened tabs are not. Writing `state.ini` needs the user's own access. |
| Suggested fix | A cap on the reopened tabs (for example 50), with a message naming the files left closed. |

### LB-15: The GitHub Actions are pinned to tags, not commits
| | |
|---|---|
| Found | 2026-12-07, by both security reviews (information only). The M2 review left it here, so the pins and the move to the newest major versions are made together when it is fixed (Adam, 2026-12-07). |
| Where | `.github/workflows/ci.yml` (`actions/checkout@v5`, `actions/cache/restore@v5`, `actions/cache/save@v5`) and `.github/workflows/release.yml` (`actions/checkout@v5`, `actions/upload-artifact@v7`, `actions/download-artifact@v8`, `actions/attest@v4`). |
| Bug | A moved tag would run new code in CI or in the release workflow. In CI the impact is small: it has `contents: read`, no secrets, runs on `pull_request` rather than `pull_request_target`, and saves its cache only on a push. |
| Suggested fix | Pin each action to a full commit hash with its version in a comment. Dependabot stays off (M2.11, decision 17), so the pins are moved by hand. |

### LB-16: Recovery copies keep unsaved text on disk in plain form
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (information only). |
| Where | `src/core/recovery_store.cpp`; the manual's topic `docs/manual/crash-recovery.md`. |
| Bug | Unsaved text, untitled tabs included, is copied to `~/.local/state/vermilion/recovery/light` within seconds. The copies are handled soundly (0600 files in a 0700 folder, written with `mkstemp`, read with `O_NOFOLLOW`, deleted by Close Without Saving), but a document from an encrypted or removable volume gets a plain copy in the home folder, and Decide Later keeps it with no end date. |
| Suggested fix | Say so in the manual's crash-recovery topic. Optionally, a setting that turns copies off, or no copies for files on other file systems. |

### LB-17: A UTF-16 file with one bad unit will not open
| | |
|---|---|
| Found | 2026-12-07, by the Opus security review (information only; not a security problem). |
| Where | `src/ui/document_loader.cpp`. |
| Bug | A UTF-16 file with a lone surrogate fails with "Invalid byte sequence in conversion input", while bad UTF-8 opens read-only with the bytes shown escaped. |
| Suggested fix | Have the scanner flag invalid UTF-16 so the file opens read-only like bad UTF-8, or name the problem in the error. |

### LB-18: The keyboard focus ends on the menu bar after a menu command that opens nothing
| | |
|---|---|
| Found | 2026-12-03, in the audit of M2.7c step 2 (its focus log is in `Claude outputs/M2.7c_2_audit_hashes.md`); moved from the HANDOFF.md backlog. |
| Where | Not located yet; the case seen goes through the Open Recent menu (`src/ui/recent_menu.cpp`, `src/ui/main_window_recent.cpp`). |
| Bug | After an Open Recent pick of a file that no longer exists, the focus ended on the menu bar's File item instead of in the text, so typing did not reach the document. Other menu commands that open no window probably do the same. Seen in the cloud under Xvfb; not yet checked on Adam's desktop. |
| Suggested fix | Check on Adam's desktop first; if it shows there, give the focus back to the active editor after such a command. |

### LB-19: The Reopen as question says the changes will be lost, although it offers Save
| | |
|---|---|
| Found | 2026-11-12, in M2.2c; moved from the HANDOFF.md backlog. |
| Where | `src/core/save_messages.cpp` (`reopen_question`), used by `src/ui/format_commands.cpp`. |
| Bug | Reopening a changed document in another encoding asks whether to reopen it, with the detail "Your unsaved changes will be lost.", while its buttons are Save and Reopen, Discard Changes and Reopen, and Cancel. Only the second button loses the changes. |
| Suggested fix | A detail that matches the buttons, for example that discarding loses the unsaved changes; the test of the message changes with it. |

### LB-20: Unused `using` declarations in two recovery tracker tests
| | |
|---|---|
| Found | 2026-11-12, in M2.2c, in dictated test files; moved from the HANDOFF.md backlog. |
| Where | `tests/recovery_tracker_test.cpp` (`kCeiling`, `RecoveryEffects`, `RecoveryTracker`, `Ids`) and `tests/recovery_tracker_rules_test.cpp` (`kCopied`, `LineEnding`, `RecoveryJob`, `TextEncoding`). |
| Bug | Each of the eight names appears only in its own declaration at `f428a65`: dead lines that compile without a warning. Nothing behaves wrongly. |
| Suggested fix | Remove the eight declarations in a Qwen step, with a build and the tracker tests. |

### LB-21: Tests that wait on real time are slow, and one Help test failed once under heavy load
| | |
|---|---|
| Found | 2026-12-05, in the cloud, in the load check of M2.9 step 4c2 fix 1; moved from the HANDOFF.md backlog. The slow waits joined it at the M2 review (Adam, 2026-12-07). |
| Where | `tests/help_page_view_test.cpp` (`HelpPageViewTest.ShowScrollsToTheTop`) and the six other `tests/help_page_view_*_test.cpp` files; `tests/recovery_controller_test.cpp`, `recovery_controller_deleted_test.cpp` and `recovery_controller_adopt_test.cpp`. |
| Bug | The Help test failed once in three runs at `-j 14` on 2 cores, more jobs than cores. It has never failed on Adam's machine. A test that fails only sometimes usually waits a fixed time instead of waiting for what it checks. The same waits make tests slow: the 69 tests of `HelpPageViewTest` take about 56 s of processor time, and `RecoveryController.Timeline` takes 11 s, the floor of a full run (about 19 s on Adam's machine), with two other recovery tests at about 5 s. |
| Suggested fix | Reproduce the failure under the same load, then make the tests wait for what they check, as M2.6 step 6a3 did for the diff tests; where a test needs time to pass, a clock the test controls instead of the real one. |

### LB-22: Lintian reports two missing packaging details
| | |
|---|---|
| Found | 2026-12-06, by a Lintian run on the `0.1.0~rc2` packages in the cloud (Ubuntu 24.04), in the check of M2.9b step 7b; moved from the HANDOFF.md backlog at the M2 review (Adam, 2026-12-07). |
| Where | `src/apps/vermilion/io.github.adamjeremy_sk.Vermilion.desktop` and `debian/`. |
| Bug | Lintian gives no error or warning, only information: the desktop entry has no `Keywords` line, which would give a menu's search more words to match than the editor's name and description, and `debian/` has no `watch` file, which tools use to find a newer upstream release. Its third note, no translations of the debconf question, is left as it is, since the program is English only. |
| Suggested fix | A `Keywords` line in the desktop entry (checked by `DesktopEntry.Valid`), and a `debian/watch` file that reads the `v*` tags of the GitHub repository. |

## Fixed
Nothing has been fixed since the list began on 2026-12-07.
