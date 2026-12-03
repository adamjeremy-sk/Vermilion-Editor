# Command-line options

## Opening files from a terminal
`vermilion file1 file2 ...` starts the editor and opens each file in its own tab, in the order given. A relative name
is taken from the folder the command was typed in. A file that is already open just becomes the active tab. `vermilion`
without a name starts as Settings say: with a blank page, or with the tabs of the last quit (see
[The window and tabs](window-and-tabs.md)). Files named on the command line open instead of those tabs. Each file
that opens goes to the top of File → Open Recent (see [Opening and saving files](open-and-save.md)).

If the editor is already running, the files open as new tabs in that window and the window comes forward. A blank
document that has not been touched is replaced by the first file that opens; text you have typed is never replaced.

## Files that do not exist
For each name that does not exist, the terminal asks `'name' does not exist. Create it? (Y/n)`. Y, yes or just Enter
creates an empty file and opens it; n or no skips the name. Anything else asks again. The editor stays usable while a
question waits in the terminal, and Ctrl+C in that terminal ends only that command, not the running editor.

When there is no terminal to ask (the command was started from a launcher, or its input is redirected), nothing is
created and the status bar says "name does not exist".

A name whose folder does not exist cannot be created: the terminal and the status bar say "Could not create name" and
give the reason.

## What is refused
A folder ("name is a directory, not a file"), a device or another entry that is not a regular file, and a location that
is not on this computer are not opened. The reason is printed in the terminal and, once the other files are done, shown
in the status bar.

## Comparing two files
`vermilion --diff FILE1 FILE2` shows FILE1 against FILE2 in the Compare window (see
[Comparing with the file on disk](comparing-with-disk.md)) instead of opening them in tabs. FILE1 is on the left and
FILE2 on the right. `--diff` may stand before, between or after the two names, and relative names are taken from the
folder the command was typed in.

- When Vermilion is not running, only the Compare window opens, in the colours, font and tab width of your settings.
  The command ends when you close the window, and any editor window opened in the meantime.
- When Vermilion is already running, the two files are shown in its Compare window: the one already open, or a new one
  over the editor. The command ends as soon as both files have been read.
- Refresh (F5) reads both files again. A file that is gone by then gives "Cannot compare: 'name' is missing."
- Nothing opens, nothing is asked or created, and the command ends with exit status 1 when the files cannot be
  compared: not exactly two names ("--diff needs exactly two files: vermilion --diff FILE1 FILE2"), a name that does
  not exist ("name does not exist"), a folder, another entry that is not a regular file, or a location that is not on
  this computer. The reason is printed in the terminal.
- A file that is too large, looks binary or has a line that is too long still opens the window, which says why it
  cannot compare.
- It is not a replacement for `git difftool`: when Vermilion is already running, the command does not wait until you
  have looked at the files, and every comparison is shown in the same window.

## Options
- `--help` or `-h` prints a short usage text and exits without opening a window. To open a file that is really named
  like an option, write it with a folder, for example `./--help`.
- `--diff` compares two files, as described above.

Every later option is described on this page.
