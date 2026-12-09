<h1 align="center">This is an archive of the old repository</h1>
<p align="center">[Visit the new repo](https://github.com/adamjeremy-sk/vermilion) for up-to-date builds</p>
<p align="center">
  <img src="https://raw.githubusercontent.com/adamjeremy-sk/Vermilion-Editor/main/res/vedt/vermilion-icon.svg" width="160" alt="Vermilion Editor icon">
</p>

<h1 align="center">Vermilion Editor</h1>

<p align="center"><em>A small IDE for small people</em></p>

<p align="center">
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/roadmap.md"><strong>Progress</strong></a>: <code>███████░░░░░░░░░░░░░</code> 35%
</p>

<p align="center">
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml"><img src="https://github.com/adamjeremy-sk/Vermilion-Editor/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/tree/main/tests"><img src="https://img.shields.io/badge/Tests-2260-brightgreen" alt="Tests: 2260"></a>
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/roadmap.md#versions"><img src="https://img.shields.io/badge/Light_editor-alpha-orange" alt="Light editor: alpha"></a>
  <a href="https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/plans.md"><img src="https://img.shields.io/badge/IDE-planned-lightgrey" alt="IDE: planned"></a>
  <a href="https://hub.xerj.org/contributors/adamjeremy-sk"><img src="https://hub.xerj.org/contributors/adamjeremy-sk/badge.svg" alt="XERJ Corpus Hub contributor"></a>
</p>

---

<p align="center">
  <img src="https://raw.githubusercontent.com/adamjeremy-sk/Vermilion-Editor/main/res/github/vermilion-light.png" width="800" alt="Vermilion Editor 0.1.0: the main window, the Help window with its list of topics, the About dialog showing version 0.1.0, and the Compare window with its Find window">
  <br><em>The editor with its Help window, About, and the Compare window.</em>
</p>

## What it is
- **Native:** a text and source-code editor written in C++17 directly on GTK 4 and GtkSourceView 5, whose window
  appears about 0.2 seconds after the launch.
- **Careful with your files:** every edited document is copied a moment after you stop typing and offered back after
  a crash, and saving never leaves a damaged file behind.
- **Aware of the disk:** a file that another program changes reloads automatically or, when you have unsaved edits,
  offers to reload, and the status bar shows each file's encoding and line endings, which a save writes back unchanged.
- **Built to compare:** a side-by-side view compares a document with its file on disk, or two separate files with
  `vermilion --diff`, and F3 moves between the differences.
- **Documented inside:** the [user manual](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/manual/index.md)
  describes everything the editor does today and opens inside the program under Help → Index (F1), with a search of
  its own.

## What it isn't
- **Not a web app:** it contains no Electron, no browser engine and no language binding, since it calls the C interfaces
  of GTK 4 and GLib directly.
- **Not cross-platform:** it runs on Linux alone, under Wayland or X11, and its interface is available in English only.
- **Not a platform:** no plugin system or extension store is planned, and its appearance is one classic style, in a
  light or a dark palette.
- **Not a cloud client:** it sends no telemetry and requires no account, and the planned agent is designed for a local
  llama.cpp server.
- **Not an IDE yet:** version 0.1.0 is the light editor alone, and the IDE, with a directory sidebar, a build, a local
  AI agent and a debugger, follows from version 0.2.0 onwards.

The [pages about the project](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/index.md) compare it
with six other editors and cover its plans, files and building, while the
[changelog](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/CHANGELOG.md) records every version.

## Installing
On Ubuntu 24.04, 26.04 or 26.10, the PPA installs Vermilion and then delivers every later version together with the
rest of your updates:

```bash
sudo add-apt-repository ppa:adamjeremy-sk/vermilion
sudo apt install vermilion
```

On other systems, download the `.tar.gz` file of a
[GitHub release](https://github.com/adamjeremy-sk/Vermilion-Editor/releases), extract it, and run the installer in the
extracted folder, which checks that Vermilion runs on your system and copies it into your home folder without a
password:

```bash
./install.sh
```

Optionally, after either installation, the first of these commands makes Vermilion your default text editor, and the
second restores the programs you had chosen before:

```bash
vermilion --make-default
vermilion --revert-default
```

The manual's topic
[Installing and updating](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/manual/installing-and-updating.md)
gives more detail, including the `.deb` file and removing Vermilion.

## Building
```bash
sudo apt install git build-essential cmake pkg-config libgtk-4-dev libgtksourceview-5-dev libjson-glib-dev \
  libsoup-3.0-dev libvte-2.91-gtk4-dev libgtest-dev librsvg2-bin clang-format desktop-file-utils appstream
git clone https://github.com/adamjeremy-sk/Vermilion-Editor.git
cd Vermilion-Editor
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix ~/.local
```

These commands build, test and install Vermilion on Ubuntu 24.04, the reference system, and the
[Building](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/building.md) page describes the
repository checks of the test run, the continuous integration on three Ubuntu releases, removing an installation, and
the logging switches.

## Feedback and contributions
Bug reports and feature requests are welcome as [GitHub issues](https://github.com/adamjeremy-sk/Vermilion-Editor/issues/new/choose), questions in
[Discussions](https://github.com/adamjeremy-sk/Vermilion-Editor/discussions), and a security problem goes through private reporting, as the
[security policy](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/SECURITY.md) describes. From the v0.1.0 release onwards the light editor also accepts
outside code contributions on the terms of [CONTRIBUTING.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/CONTRIBUTING.md), while
[GOVERNANCE.md](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/GOVERNANCE.md) explains how decisions are made and the
[code of conduct](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/CODE_OF_CONDUCT.md) applies to every conversation.

## Licence
Vermilion Editor is free software under the GNU General Public License, version 3 or (at your option) any later
version (GPL-3.0-or-later), whose text is in
[`LICENSE`](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/LICENSE).

Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
