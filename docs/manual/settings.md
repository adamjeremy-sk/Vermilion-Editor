# Settings

## Opening the Settings window
Tools → Settings… or Ctrl+Comma (Ctrl+,) opens the Settings window. It has three tabs, Appearance, Editor and Files,
and three buttons:

- **OK** applies the changes and closes the window.
- **Apply** applies the changes and keeps the window open. It is greyed out until something has changed.
- **Cancel** closes the window and throws the changes away. Esc and the window's close button do the same.

Nothing changes in the program until you press Apply or OK. After that the change shows within a moment, with no
restart. The three start settings (Start maximized, Starting window size and When Vermilion starts) are saved the same
way but act at the next start: the open window keeps its size. The window reads the settings file again every time it
opens.

## Appearance
- **Colour mode** is Light, Dark or Follow system. Follow system, the default, uses the desktop's own light or dark
  setting and follows it when it changes; on a desktop without one, a GTK theme whose name ends in "-dark" counts as
  dark. Light and Dark can always be chosen by hand. The colours of the editor text follow the mode.
- **Highlight the current line** shades the line the cursor is on. It is on by default.
- **Use the system monospace font** is on by default: the editor uses the desktop's monospace font. The font button is
  greyed out while the box is on, and shows Monospace 12, the system's generic monospace font. Turn the box off
  and that is the font you get first; choose another with the font button. Only fixed-width fonts are offered.
- The Compare window follows the colour mode and the editor font too, and uses the tab width of the Editor tab (see
  [Comparing with the file on disk](comparing-with-disk.md)).
- **Start maximized** opens the window maximized at the next start. It is off by default.
- **Starting window size** is the width and height in pixels that the window opens at, and returns to when you
  un-maximize it: 1100 x 700 by default, from 640 x 400 to 7680 x 4320. A size larger than the screen is made smaller to
  fit it. **Use current size** puts the window's present size in the two boxes; it is greyed out while the window is
  maximized. See [The window and tabs](window-and-tabs.md).

## Editor
- **Tab width** is 4 or 8. The Tab key inserts that many spaces. The status bar shows the width as "Tab Width".
- **Auto-indent new lines** is on by default: Enter starts the new line with the spaces and tabs that begin the line
  above. Shift+Enter starts a new line at the left edge. See [Edit commands](edit-commands.md).
- **Highlight matching brackets** is off by default. When it is on, the bracket beside the cursor and its partner are
  shaded. The Compare window never shades them.

## Files
- **Ask before reloading a large file (over 10 MB) from disk** is the same setting as "Do not ask again" in the
  question that File → Reload from Disk asks for a large file; see [Files changed on disk](files-changed-on-disk.md).
- **Ask before opening a file with a line longer than … characters** sets when Vermilion asks "Open Anyway" or "Cancel"
  before it opens a file; see [Opening and saving files](open-and-save.md). The number is from 10,000 to 5,000,000. The
  default is 350,000. The Compare window uses the same number: it does not compare a side with a longer line.
- **When Vermilion starts** is Open a blank page, the default (a new "Untitled 1"), or Reopen the tabs from last time
  (the files that were open in tabs when you last quit). See [The window and tabs](window-and-tabs.md).

## The settings file
The settings are kept in `~/.config/vermilion/settings.ini` (or under `$XDG_CONFIG_HOME`). Vermilion writes only the
keys that differ from the defaults, and keeps the keys and groups it does not know.

| Group | Key | Values | Default |
|---|---|---|---|
| `[appearance]` | `colour_mode` | `light`, `dark`, `system` | `system` |
| `[appearance]` | `highlight_current_line` | `true`, `false` | `true` |
| `[editor]` | `font` | a font name such as `DejaVu Sans Mono 11`; empty means the system monospace font | empty (the system monospace font) |
| `[editor]` | `tab_width` | `4`, `8` | `4` |
| `[files]` | `confirm_large_reload` | `true`, `false` | `true` |
| `[files]` | `long_line_limit` | 10000 to 5000000 | 350000 |
| `[files]` | `on_start` | `blank_page`, `reopen_tabs` | `blank_page` |
| `[window]` | `start_maximized` | `true`, `false` | `false` |
| `[window]` | `width` | 640 to 7680 | 1100 |
| `[window]` | `height` | 400 to 4320 | 700 |

A value that is not allowed is replaced by the default (a number outside its range is moved to the nearest end). A
settings file that cannot be read is ignored for that run and replaced by a new one the next time you apply a change
(the old one is kept as `settings.ini.bad`). If the file cannot be written, the status bar says "Could not save the
settings" and the program goes on with the new values until it is closed.

## What Vermilion remembers
The tabs of the last quit are not a setting. They are kept in `~/.local/state/vermilion/state.ini` (or under
`$XDG_STATE_HOME`), written at every quit whatever When Vermilion starts says, so choosing Reopen the tabs from last
time later brings back the tabs of the last quit.

The list of File → Open Recent is kept in the same file, saved every time it changes (see
[Opening and saving files](open-and-save.md)). If it cannot be saved, the status bar says "Could not keep the recent
files" and the reason, once while Vermilion runs; the menu still shows the list until Vermilion closes.

A state file that cannot be read reopens nothing and gives an empty recent list, and it is kept as `state.ini.bad`
the next time Vermilion writes the file. The window's size and place and the cursor's line are not remembered.
