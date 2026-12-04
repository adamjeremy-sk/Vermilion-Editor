# Edit commands
The Edit menu works on the active document, also while the menu is open.

| Command | Shortcut | What it does |
|---|---|---|
| Undo | Ctrl+Z | Takes back the last change. |
| Redo | Ctrl+Y or Ctrl+Shift+Z | Makes an undone change again. |
| Cut | Ctrl+X | Moves the selected text to the clipboard. |
| Copy | Ctrl+C | Copies the selected text to the clipboard. |
| Paste | Ctrl+V | Inserts the clipboard's text at the cursor. |
| Select All | Ctrl+A | Selects the whole document. |

Undoing back to the last unchanged state removes the `*` from the tab.

## New lines
With **Auto-indent new lines** on (Settings → Editor; on by default), Enter starts the new line with the spaces and tabs
that begin the line above. Shift+Enter starts a new line at the left edge. Ctrl+Z right after Enter first takes back
the indentation, then the line break. Text that you paste, or that a file brings when it opens, is never indented. See
[Settings](settings.md).

Find, Replace and Go to Line are in the Search menu; see [Find, Replace and Go to Line](search-and-replace.md).
