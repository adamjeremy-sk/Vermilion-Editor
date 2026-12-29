# Edit commands
Every command of the Edit menu operates on the active document, even while the menu itself is visible, and the menu
displays every command's shortcut beside it.

| Command | Shortcut | What it does |
|---|---|---|
| Undo | Ctrl+Z | Takes back the last change, or while you type, a word at a time. It also reaches behind a reload (see [Files changed on disk](files-changed-on-disk.md)). The steps are kept until the tab closes. |
| Redo | Ctrl+Y or Ctrl+Shift+Z | Makes an undone change again, until something else is written: then the undone steps are gone for good. |
| Cut | Ctrl+X | Moves the selected text to the clipboard. |
| Copy | Ctrl+C | Copies the selected text to the clipboard. |
| Paste | Ctrl+V | Inserts the clipboard's text at the cursor, or in the place of the selected text: where that was when you pressed the key, even if the text arrives later. When the program that holds the text does not answer within five seconds, when only a part of the text arrives, when something else is copied meanwhile, or when the document is just being read again, the status bar says so and nothing is inserted. |
| Select All | Ctrl+A | Selects the whole document. |
| Move Line Up | Alt+Up | Exchanges the cursor's line, or the selected lines, with the line above. |
| Move Line Down | Alt+Down | Exchanges them with the line below. |
| Insert Page Break | Ctrl+Enter | Makes the text behind the cursor begin a new page when it is [printed](printing.md). |

An undo that returns the document to its last unmodified state, as originally opened or last saved, removes the `*`
from its tab.

## Tabs and new lines
The Tab key inserts either a tab character or spaces, as many as it takes to the next multiple of the tab width in
Settings, which at the start of a line is the whole width, and the
status bar displays which of the two the active document receives, for example "Spaces: 4" or "Tabs: 4":

- A makefile always receives tab characters, because the language requires them.
- A document that is already indented receives what the majority of its indented lines begin with, as Vermilion found
  them when it opened the file.
- Every other document receives what **Indent with** specifies (Settings → Editor; spaces by default).

With whole lines selected, Tab indents all of them and Shift+Tab takes one level away; the lines stay selected, so that
you can press the key again.

With **Auto-indent** on (Settings → Editor; on by default), Enter automatically begins the new line with the identical
spaces and tabs that begin the previous line, as far as they stand before the cursor, whereas Shift+Enter always starts
the new line at the left edge, without indentation. Whatever follows the cursor, blanks included, moves down unaltered.
Ctrl+Z immediately after Enter takes back the indentation first and the line break second, and text that
you paste, or that a file already contains when it opens, is never indented; see [Settings](settings.md).

## Completing a word
Ctrl+Space opens a list, beneath the cursor, of the words that begin with the letters you have typed, gathered from every
open document. Down and Up choose a word, Enter or Tab inserts the chosen one, and Escape closes the list; as long as you
have not chosen anything, Enter begins a new line as usual, and one Undo takes an inserted word back.
- With **Suggest words while typing** on (Settings → Writing; off by default), the list also opens by itself after the
  second letter of a word.
- Words with the capital letters that you typed come first, and those that differ only in their capitals follow.
- A word consists of letters, digits and underscores, has at least three characters and does not begin with a digit.
- The words come from every open document, so a password in an open settings file may be offered too. A document of more
  than 10 MB contributes none.

Find, Replace and Go to Line reside separately in the Search menu; see [Find, Replace and Go to
Line](search-and-replace.md).
