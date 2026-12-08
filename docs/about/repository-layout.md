# Repository layout
Each top-level directory has one responsibility, and the code keeps a strict dependency direction: the core libraries never include GTK, and the user interface is layered on top of them. Section 4 of [ARCHITECTURE.md](../ARCHITECTURE.md) lists every library and its contents in full detail.

| Path | Holds |
|---|---|
| `src/core/` | Logic without GTK: documents, encodings, search, settings, crash recovery, the diff, the manual's parser, the default programs |
| `src/ui/` | The editor base, the static library `vermilion_editor`: the windows, tabs, search windows, Settings, Help and Compare, with `gtkx/`, a small helper layer over GObject |
| `src/apps/` | One folder per program, with its thin `main()`, desktop entry, manual page and install rules; `vermilion/` so far |
| `src/ctxmon/core/` | The model monitor's logic, without GTK |
| `src/ctxmon/ui/` | The monitor's cards and graphs (planned, M6) |
| `src/agent/` | The agent's provider, loop and tools (planned, M5) |
| `tests/` | GoogleTest tests, one program per area; `tests/ctxmon/` adds sample llama.cpp logs and responses |
| `tools/` | The repository checks that `ctest` runs, the release scripts, and the ctxmon oracle until M6.1 |
| `.github/` | CI and the release workflow, the issue forms and the pull request template |
| `debian/` | The Debian packaging of the light editor |
| `res/vedt/`, `res/github/` | The artwork as SVG masters, and the README's images |
| `docs/` | The user manual (`manual/`), these pages (`about/`), the readability rule (`readability/`), the architecture, the feature designs, the roadmap, the contributor pages and the process documents |
| `reference/` | The Python original of ctxmon, which supplies the tests' expected values until M6.1, and the C code of the PC monitor pcmon, parked for M6; neither is built |
| `AGENTS.md`, `opencode.json` | The coding agent's rules, and its model and permissions |
| `GOVERNANCE.md`, `SECURITY.md`, `CODE_OF_CONDUCT.md`, `CONTRIBUTING.md`, `AUTHORS.md` | Who decides, how to report a security problem, the rules of conduct, the terms for contributions, and the further copyright holders |
| `CHANGELOG.md`, `REUSE.toml`, `LICENSES/` | The changes of each version, licence notes for files that cannot carry a header, and the licence texts |

The core holds every piece of logic that a test can verify without a display, which keeps the windows thin and lets most tests run on any machine, including a server without a screen.
