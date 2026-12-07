<p align="center">
  <img src="https://raw.githubusercontent.com/adamjeremy-sk/Vermilion-Editor/main/res/vedt/vermilion-icon.svg" width="160" alt="Vermilion Editor icon">
</p>

<h1 align="center">Vermilion Editor</h1>

<p align="center"><em>A small IDE for small people</em></p>

<p align="center">
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml"><img src="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://hub.xerj.org/contributors/adamjeremy-sk"><img src="https://hub.xerj.org/contributors/adamjeremy-sk/badge.svg" alt="XERJ Corpus Hub contributor"></a>
</p>

<p align="center">
  <strong>Progress</strong>: <code>██████░░░░░░░░░░░░░░</code> 34% of the work to 1.0 · M0 and M1 done · M2 (Editor) 97% done, 2 gates to go (<a href="https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/roadmap.md">roadmap</a>)
</p>

<p align="center">
  A native Linux code editor with a built-in AI agent, build and debug support, and a live model monitor.<br>
  C++17 &middot; GTK 4 &middot; GtkSourceView 5 &middot; GPL-3.0-or-later
</p>

> **Status by program**
> - `vermilion`, the light editor, is pre-alpha: release candidates of 0.1.0 are on the PPA, and v0.1.0, the first release, follows at the end of milestone M2.
> - `vermilion-ide`, the IDE with folders, builds, the agent and the debugger, is planned from version 0.2.0 onwards.
> - `ctxmon`, the model monitor, already has its logic built and tested, while its window is planned for version 0.4.0.
>
> The test suite holds 2258 tests, the current gate is M2.10 (this README and the pages in `docs/about/`), and the next one is M2.11, on governance, security reporting and contributions.

<p align="center">
  <img src="https://raw.githubusercontent.com/adamjeremy-sk/Vermilion-Editor/main/res/github/vermilion-light.png" width="800" alt="Vermilion Editor 0.1.0~rc1: the main window, the Help window, the About dialog showing version 0.1.0~rc1, and the Compare window with its Find window">
  <br><em>The editor with its Help window, About, and the Compare window.</em>
</p>

## What it is
A text and source-code editor for Linux, written in C++17 on GTK 4 and GtkSourceView 5, for people who want one native
window for editing and, later, for the whole loop of an AI agent, a build, a debugger and the model behind it.

- **Native:** GTK 4 and GLib are used directly through their C interfaces, with no Electron and no language bindings,
  and the window appears about 0.2 seconds after the launch.
- **Careful with your files:** edited documents are copied a moment after you stop typing and offered back after a
  crash, saving never leaves a damaged file behind, and a file changed on disk reloads automatically or, when you have
  edits, offers to reload.
- **Compare:** a side-by-side view sets a document beside its file on disk, or two files beside each other with
  `vermilion --diff`, and F3 moves between the changes.
- **Local first:** the planned agent talks to a local llama.cpp server through its OpenAI-compatible interface, and
  ctxmon, the planned model monitor, watches that server's context and speed.
- **Linux only:** Wayland and X11 are supported through GTK, the interface is in English, and the program sends no
  telemetry.

The [user manual](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/manual/index.md) describes everything the editor does
today, also inside the program under Help → Index (F1). The [pages about the project](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/index.md)
compare it with six other editors and cover its plans, files, building and repository, while the
[roadmap](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/roadmap.md) and the [changelog](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/CHANGELOG.md) record every
gate, version and change.

## Installing
On Ubuntu 24.04, 26.04 or 26.10 for 64-bit computers, the PPA installs Vermilion and then delivers every later version
together with the rest of your updates:

```bash
sudo add-apt-repository ppa:adamjeremy-sk/vermilion
sudo apt install vermilion
```

A GitHub release's `.tar.gz` installs into your home folder instead, without a password: unpack it and run the
`install.sh` in its folder. Afterwards `vermilion --make-default` makes Vermilion your default program for text and
source files, and the manual's topic
[Installing and updating](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/manual/installing-and-updating.md)
also covers the `.deb` file and removing Vermilion.

## Building
On Ubuntu 24.04, the reference system, these commands install the development packages, build the editor, run every
test and install the result in your home folder:

```bash
sudo apt install build-essential cmake pkg-config libgtk-4-dev libgtksourceview-5-dev libjson-glib-dev \
  libsoup-3.0-dev libvte-2.91-gtk4-dev libgtest-dev librsvg2-bin clang-format desktop-file-utils appstream
git clone https://github.com/adamjeremy-sk/Vermilion-Editor.git
cd Vermilion-Editor
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix ~/.local
```

The page [Building](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/building.md) describes the
repository checks that the test run includes, the continuous integration on three Ubuntu releases, removing an
installation, and the logging switches.

## How it is developed
Adam decides, builds, tests and commits every change, while an orchestrator, Claude, plans and audits each step, and a
local coding agent, Qwen3.8-27B, writes the code one audited step at a time, as the page
[Development](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/development.md) describes in more detail.

## Feedback and contributions
Bug reports, ideas and questions are welcome as
[GitHub issues](https://github.com/adamjeremy-sk/Vermilion-Editor/issues), and from the v0.1.0 release onwards the light
editor also accepts outside code contributions, under terms that a contribution guide will set out before that release.

## Licence
Vermilion Editor is free software under the GNU General Public License, version 3 or (at your option) any later
version (GPL-3.0-or-later), whose text is in
[`LICENSE`](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/LICENSE).

Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)

Every source file carries an SPDX licence header, and REUSE certification (https://reuse.software) is an objective:
files created from 2026-11-17 onwards carry their licence information, while older files are brought into line at
milestone M9. The model monitor began as a port of ctxmon from
[llm-suite-test](https://github.com/adamjeremy-sk/llm-suite-test), also by the author. Vermilion bundles no third-party
code, since it uses the system's own libraries (GTK, GtkSourceView, GLib, json-glib, libsoup and VTE, all under the
LGPL), and its tests use GoogleTest under BSD-3-Clause.
