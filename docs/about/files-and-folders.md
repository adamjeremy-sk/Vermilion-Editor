# Files and folders
Vermilion follows the XDG base directory specification, so every file it writes lives in your home directory and nothing is ever written beside the executable. The paths below are the defaults, which the environment variables `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_STATE_HOME` and `XDG_CACHE_HOME` move to another location whenever they are set.

## Written today
| What | Where |
|---|---|
| Settings, shared by both editors | `~/.config/vermilion/settings.ini` |
| The tabs of the last quit, the recent files, and the defaults that `--make-default` replaced | `~/.local/state/vermilion/state.ini` |
| Crash-recovery copies, readable by you alone | `~/.local/state/vermilion/recovery/light/` |
| The editor's colour schemes, copied there on first use | `~/.cache/vermilion/styles/` |
| Your default program for each file type, which only `--make-default` and `--revert-default` change | `~/.config/mimeapps.list` |

A damaged `state.ini` reopens no tabs and produces an empty recent list, and Vermilion preserves the damaged copy as `state.ini.bad` the next time it writes the file.

## Planned
| What | Where |
|---|---|
| The agent's endpoints, presets and rules | `~/.config/vermilion/agent.json` |
| Settings of one project | `<folder>/.vermilion/project.json` and `<folder>/PROJECT.md` |
| The chat archive | `~/.local/share/vermilion/chats/` |
| Snapshots for reverting the agent's edits | `~/.cache/vermilion/snapshots/` |
| The request log | `~/.local/state/vermilion/requests.log` |

No API key is ever stored, because `agent.json` records only the name of the environment variable that holds it, and the names of the planned files may still change at the development gates that introduce them. The complete list, with every settings key, is in section 8 of [ARCHITECTURE.md](../ARCHITECTURE.md).
