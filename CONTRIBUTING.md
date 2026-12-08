<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# Contributing

Vermilion Editor accepts outside code contributions from its first release, v0.1.0, onwards, under the terms on this page. Bugs and feature requests go in [issues](https://github.com/adamjeremy-sk/Vermilion-Editor/issues/new/choose), questions and early ideas in [Discussions](https://github.com/adamjeremy-sk/Vermilion-Editor/discussions), and security problems in a private report as the [security policy](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/SECURITY.md) describes. The [governance](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/GOVERNANCE.md) page explains how decisions are made, and the [code of conduct](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/CODE_OF_CONDUCT.md) applies to every conversation.

## What is welcome

Fixes are welcome at any time, whether they repair a defect, correct the documentation or add a missing test. Known bugs that do not block a release are listed in [docs/ladybug.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/ladybug.md), each with the files involved and a suggested fix, which is a starting point rather than a settled design. A new feature starts as an issue instead: once the maintainer accepts it, its design is agreed in the issue, with the options set out before their decision, and the pull request then builds that design. Features the maintainer dropped or parked in [docs/ideas.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/ideas.md), and translations, take the same path, since these are features the maintainer has no plans to build, which is not the same as refusing them; a translation first needs the program's strings marked for translation, which is an accepted issue of its own.

What cannot fit the project stays closed: telemetry, support for systems other than Linux, any layer over the plain GTK 4 C API such as gtkmm or libadwaita, C++ exceptions, a look that comes from anywhere but the one CSS stylesheet, and any new dependency the maintainer has not approved. The [architecture document](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/ARCHITECTURE.md) gives these rules with their reasons.

Contributions touch only the parts built in milestones that the [roadmap](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/roadmap.md) shows as finished, so at v0.1.0 the parts of M0 to M2 are open, and while M5 is under way those of M0 to M4 will be.

## Where a pull request goes

A fix to a released part targets the branch of the newest release line, which is made from that line's first tag: `release/0.1` from `v0.1.0`, and `release/0.2` from the IDE's first alpha, `v0.2.0-alpha1`. The fix ships in the next release of that line, and the maintainer later merges the branch upward into their work in progress, so it reaches `main` as well.

A feature gets a gate of its own: once the maintainer's open gate has merged, they create a branch `gate/<name>` from `main` and retarget the pull request to it. They audit the change as they audit every step of their own work, against its tests, the rules of AGENTS.md, `clang-format`, `SourceCheck.Repo` and the sign-off, then build and try it themselves before merging it on GitHub with a merge commit, which keeps your commits and their sign-offs. The gate then closes like any other, with the documentation brought up to date and a merge into `main`, and the feature ships with the next minor version, since release branches carry fixes only. Contributed gates are listed in [docs/addendum.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/addendum.md) rather than in the roadmap, so they never count in its progress figure.

## Licence and sign-off

Every contribution comes in under the project's licence, GPL-3.0-or-later, and every commit in it carries a `Signed-off-by:` line, which `git commit -s` adds. That line certifies the [Developer Certificate of Origin](https://developercertificate.org/): that you wrote the change, or otherwise have the right to submit it under that licence. It must match the commit's author, name and email alike, and the project's `Sign-off` check fails any commit that lacks it; `git rebase --signoff` adds the line to commits already made, and GitHub adds it to edits made on its website. You keep the copyright in your work, so moving the project away from the GPL would need the consent of every contributor, while the words "or later" already allow later versions of the GPL.

## Copyright lines

Every file starts with its licence line and the maintainer's copyright line, in the file's own comment syntax, and a file you create starts with them too. Markdown files carry the two lines as HTML comments, and a file that cannot hold a comment gets a sidecar named after it with `.license` added, unless the root `REUSE.toml` covers its path.

When your change to a file is legally significant, which the [GNU maintainers' guide](https://www.gnu.org/prep/maintain/html_node/Legally-Significant.html) puts at about 15 lines of original code or text, you may add your own copyright line after the existing ones, in exactly this form (here in a C++ file):

```
// Copyright (C) <year> <name> (@<GitHub handle>)
```

The year is that of your first change to the file, given as a single year, the name contains no parentheses and no `@`, and the name and handle both match your `Signed-off-by` line and the pull request's author; a sidecar takes the same fields as `SPDX-FileCopyrightText: <year> <name> (@<GitHub handle>)`.

A file holds five copyright lines at most, the maintainer's first, and after the fifth comes the fixed line `Further copyright holders: see AUTHORS.md`, while each later contributor to that file is listed in [AUTHORS.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/AUTHORS.md). The file's purpose comment follows the last of these lines, and no copyright line is ever removed. Smaller changes are credited in the history of git and, if you wish, in `AUTHORS.md`, while small changes that together pass the bar earn the line. `SourceCheck.Repo`, part of every test run, enforces the form in the `.cpp`, `.h` and `.sh` files under `src`, `tests` and `tools`, and review covers every other file.

## Code

Before writing code, read [AGENTS.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/AGENTS.md), whose rules bind every change, whether a person or an AI makes it; the following matter most frequently:

- The code is C++17 on the plain C interfaces of GTK 4 and GLib, with no C++ exceptions: a function that can fail returns `std::optional` or a result type, `GError` is used at the GTK boundary, and resources are owned through RAII.
- `src/core`, `src/agent` and `src/ctxmon/core` never include GTK, Pango, GtkSourceView or VTE headers, so their logic stays testable without a display, and the user interface lives in `src/ui` and `src/ctxmon/ui`.
- Every change that adds code adds its tests, and the full test run passes with no fewer tests than before.
- Every `.cpp` and `.h` file you create or change is formatted by `clang-format` with the repository's `.clang-format`, which also puts braces around every `if`, `else`, `for` and `while` body; the `Format.Check` test fails otherwise.
- Each file has one responsibility, stated in its purpose comment; a `.cpp` or `.h` file over 300 lines is reviewed and one over 500 is split before anything is added, tests and data tables have limits of 500 and 800, and functions over 50 lines are flagged.
- Configuration keys, file formats, command names and identifiers keep their names when only the text shown to the user changes.

The [Building](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/README.md#building) section of the README lists the development packages, `clang-format` among them, and a change is ready when these commands pass:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Keep each commit to one logical change, sign it off, and leave out tool and attribution lines such as `Co-Authored-By`.

## Documents

The user manual and the manual page, the roadmap, the README, the pages under `docs/about/`, the community files, the two pages for contributors and the bug tracker follow a readability rule, a Gunning fog index of 14 to 16 for their running prose, which [docs/readability/fi.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/readability/fi.md) defines together with the script that measures it; a change to any of them keeps it in that range. The same folder holds the skill that afterwards checks these documents for wording typical of AI-written text.

## AI help

AI help is welcome, and the pull request says which tools you used and for what, mentioning autocomplete too, which otherwise counts as your own typing, while commits carry no tool lines. An AI never adds a `Signed-off-by` line, since the person who signs off has reviewed every line and answers for it, and a copyright line covers only that person's own significant work, never text an AI produced alone. An AI that writes code from instructions, in a chat or as an agent, is used under the project's own protocol of a human, an orchestrator and a coder working one audited step at a time, and the files of every step go with the pull request; [docs/contributing-with-ai.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/contributing-with-ai.md) describes both.

## The pull request

The pull request template lists what to give: the accepted issue for a feature, the target branch, the sign-off, the AI line with its files, the build and the test count you ran, and any copyright lines you added. Continuous integration runs on a contributor's pull request only after the maintainer approves the run.
