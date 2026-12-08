# Plans
Vermilion ships as three programs over one code base, and only the first exists today. `vermilion`, the light editor, is what this repository builds now; `vermilion-ide` adds a folder and, release by release, the panels, the agent and the debugger: a first alpha, `0.2.0~alpha1`, brings the directory sidebar at the end of milestone M3, v0.2.0 adds build and run with the Output and Problems panes, v0.3.0 the agent and v0.5.0 the debugger; `ctxmon`, the model monitor, runs inside the IDE and on its own from v0.4.0. Each part's design is in the [feature designs](../feature-designs.md), under the section number given beside it, and the [roadmap](../roadmap.md) lists the gates that build it.

## The IDE window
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
One window holds one folder: the right-hand stack has the directory sidebar (Files), the Agent and ctxmon, while the bottom panel has the build output, the problems, the terminal and the debugger's views. As in the light editor, there is no toolbar, since every command is a menu item that shows its shortcut.

## The parts
- **Directory sidebar (v0.2.0, section 7.2):** a right-hand tree with folders first and lazy loading, a filter, hidden files on request, rename, delete to the trash, copy, move, drag and drop, and a refresh whenever files change on disk.
- **Build, Output and Problems (v0.2.0, section 7.3):** build and run commands kept per folder in `.vermilion/project.json`, with presets for CMake, Make, Ninja, Cargo, Gradle and Bazel, and the errors of gcc, clang, rustc and javac as a Problems list whose entries open each file at its line.
- **Terminal (v0.4.0, section 7.4):** a VTE terminal, built first inside ctxmon, while terminal tabs in the IDE's bottom panel follow only if using that terminal proves burdensome.
- **Debugger (v0.5.0, section 7.5):** the Debug Adapter Protocol with gdb's adapter first, for C, C++ and Rust, giving breakpoints in the gutter, continue and step, the call stack, locals and watches, though attaching, core dumps and remote debugging are left out at first.
- **Project file (v0.6.0, section 7.8):** a readable `PROJECT.md` that the agent reads first and helps keep current, beside `.vermilion/project.json` for the build, run and debug settings, both under names that may still change.

## The AI agent (v0.3.0, section 7.6)
The agent talks to a local llama.cpp server through its OpenAI-compatible API, and other servers with the same API work as well, reading a key from an environment variable whose name is all that Vermilion stores. It acts only through thirteen tools of the editor (read, search, edit, create, file operations, read-only git, build, tests, format, shell and asking you), and its edits stay unsaved and undoable until you save them. Every turn becomes a change set shown side by side, and a whole turn or a single hunk can be reverted from snapshots taken before the first edit, so reverting does not depend on git. The chat archives a conversation at `/clear`, keeps slash commands as Markdown templates, and offers `/gate` and `/audit`, which build a work prompt from the project file and check the report that comes back.

| Preset | Edits | Shell | Network |
|---|---|---|---|
| **Restricted** (default) | ask each time | ask each time | model endpoints only |
| **Balanced** | free inside the folder | not offered, though a Custom rule can allow it with a deny list (commit, push, destructive git, writes or deletes outside the folder, other network) | model endpoints only |
| **Unrestricted** | free | free | free |
| **Custom** | your JSON rules | your JSON rules | your JSON rules |

In every preset the agent can neither change its own preset nor read your API keys, and files such as `.env`, `*.pem`, `id_*` and `*secret*` never go to a remote endpoint. Unrestricted needs a confirmation and shows a red badge, while the status bar shows whether the endpoint is local, on your network or remote, and a request log records what was sent.

## ctxmon (v0.4.0, section 7.7)
ctxmon watches running llama.cpp servers, one card each, showing the context in use with a bar, the generation and prompt speeds, graphs of both over time, the latest requests, and warnings at 80% and 95% of the context. Beside the cards, one section shows the PC itself: the CPU, every GPU, the fans, the memory and the swap. Its logic is already built and tested in `src/ctxmon/core`, ported from a Python original that supplies the expected values of its tests, and the window comes later as the ctxmon tab of `vermilion-ide` and as the standalone program `ctxmon`.

## Versions
- 0.1.0: the light editor `vermilion` alone, at the end of milestone M2
- 0.2.0~alpha1: the IDE's first alpha, with the directory sidebar, at the end of milestone M3
- 0.2.0: the IDE with the directory sidebar, build and run, Output and Problems
- 0.3.0: the agent
- 0.4.0: ctxmon with the PC readings and the terminal
- 0.5.0: the debugger
- 0.6.0: the cost display, the project file and the gate framework
- 0.9.0: packaging and notices, then an eight-week beta and 1.0.0

The [roadmap's version table](../roadmap.md#versions) gives the full contents of each release, which is tagged when its last milestone closes.
