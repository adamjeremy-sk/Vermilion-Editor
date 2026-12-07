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

> **Status, per program:**
> - **`vermilion`**, the light editor: pre-alpha. Release candidates of 0.1.0 are on the PPA, and v0.1.0, the first
>   release, comes at the end of milestone M2.
> - **`vermilion-ide`**, the IDE with folders, build, agent and debugger: planned, from 0.2.0.
> - **`ctxmon`**, the model monitor: its logic is built and tested; its window is planned for 0.4.0.
>
> 2258 tests. Now: M2.10, this README and the pages in [`docs/about/`](docs/about/index.md). Next: M2.11, governance,
> security reporting and contributions.

<p align="center">
  <img src="res/github/vermilion-light.png" width="800" alt="Vermilion Editor 0.1.0~rc1: the main window, the Help window, the About dialog showing version 0.1.0~rc1, and the Compare window with its Find window">
  <br><em>The editor with its Help window, About, and the Compare window.</em>
</p>

## What it is
A text and source-code editor for Linux, written in C++17 on GTK 4 and GtkSourceView 5, for people who want one native
window for editing and, later, for the whole loop of an AI agent, a build, a debugger and the model behind it.

- **Native.** GTK 4 and GLib through their C APIs, with no Electron and no language bindings; the window shows in about
  0.2 s.
- **Careful with your files.** Edited documents are copied after you stop typing and offered back after a crash; a save
  never leaves half a file; a file changed on disk reloads by itself, or shows a bar when you have edits.
- **Compare.** A document beside its file on disk, or two files with `vermilion --diff`, side by side.
- **Local first.** The planned agent talks to a local llama.cpp server, and ctxmon watches that server.
- **Linux only.** Wayland and X11 through GTK, an English interface, no telemetry.

The [user manual](docs/manual/index.md) describes everything the editor does today, and the
[comparison](docs/about/comparison.md) sets it beside gedit, Mousepad, Notepad++, Crimson Editor, Zed and Notepatra.

## Installing
On Ubuntu 24.04, 26.04 or 26.10 (amd64), from the PPA, which also brings every update:

```bash
sudo add-apt-repository ppa:adamjeremy-sk/vermilion
sudo apt install vermilion
```

From the `.tar.gz` of a GitHub release, unpack it and run `install.sh` in its folder. `vermilion --make-default` makes
Vermilion your default program for text and source files. The manual's topic
[Installing and updating](docs/manual/installing-and-updating.md) also covers the `.deb` and removing Vermilion.

## Building
On Ubuntu 24.04, the reference system:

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

[Building](docs/about/building.md) covers the repository checks, CI, removing an install and logging.

## How it is developed
Adam decides, builds, tests and commits; an orchestrator (Claude) plans and audits every step, and a local coding agent
(Qwen3.8-27B) writes the code, one audited step at a time. [Development](docs/about/development.md) describes the
process.

## More
- [User manual](docs/manual/index.md): every feature built so far, also inside the program (Help → Index, F1).
- [About Vermilion Editor](docs/about/index.md): the comparison, the plans, files and folders, building, the repository
  layout and the development process.
- [Roadmap](docs/roadmap.md): every gate and version, with the progress figures.
- [Changelog](CHANGELOG.md): the changes of each version.

## Feedback
Bug reports, ideas and questions are welcome as [GitHub issues](https://github.com/adamjeremy-sk/Vermilion-Editor/issues).
The project is at its very beginning and not yet organised for outside code contributions.

## Licence
Vermilion Editor is free software under the **GNU General Public License, version 3 or (at your option) any later
version** (GPL-3.0-or-later). See [`LICENSE`](LICENSE).

Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)

Every source file carries an SPDX licence header. REUSE certification (https://reuse.software) is an objective: files
created from 2026-11-17 on carry their licence information, and older files are brought into line at M9. The model
monitor began as a port of ctxmon from [llm-suite-test](https://github.com/adamjeremy-sk/llm-suite-test), also by the
author. Vermilion bundles no third-party code: it uses the system's libraries (GTK, GtkSourceView, GLib, json-glib,
libsoup and VTE, all LGPL), and its tests use GoogleTest (BSD-3-Clause).
