<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# Features
This is what Vermilion does today, in brief. The [manual](manual/index.md) explains all of it, and the [roadmap](roadmap.md) has what comes next.

## It hangs on to your work
- **After a crash, you get your text back.** At the next start, Vermilion offers [what you hadn't saved](manual/crash-recovery.md), up to the last few seconds.
- **Saves are careful.** The old file is only replaced once the new one is whole, and where it has to be written over, your text is put aside first. Then Vermilion reads it back, to make sure your words are really in it.
- **Your files stay as they were.** Nothing gets tidied behind your back.

- **Undo goes further back.** A file was [reloaded](manual/files-changed-on-disk.md), and you want your text from before? One Undo.

## It keeps up with large files
Up to 0.9.2, two libraries, GTK and GtkSourceView, held the text, drew it and coloured it. In 0.10.0 our own code does, made for large files.

| | 0.9.2, with GTK's text | 0.10.0, with our own |
|---|---|---|
| A text of 50 MB is on the screen | 2 seconds | **half a second** |
| … and the program has done with it | 12 seconds | **half a second** |
| A C file of 20 MB has all its colours | 13 seconds | **3 seconds** |
| Memory for that C file | 433 MB | **105 MB** |
| Replace 252,000 words | 21 seconds | **1 second** |
| Undo that | 28 seconds | **under a second** |

Regression tests hold the new part to the old one: both get the same keys, and we compare what comes out. The faults that our tests found in the version with GTK's text are tried again on ours before a release, so that they don't come back.

[What we replaced, and how it was measured](about/our-own-parts.md).

## You choose what stays
- **When another program changes your file,** Vermilion [notices](manual/files-changed-on-disk.md). Merge puts its changes and yours together, and where you both changed the same line, you decide.
- **Two texts, [side by side](manual/comparing-with-disk.md).** Compare your text with the file on disk, another tab or the clipboard. One click takes a change over.

## Everything is in the menus
- **Each command has a name and a place.** Its shortcut stands beside it, so you learn the [keys](manual/shortcuts.md) as you go.
- **It has four looks.** Light and Dark are flat and rounded. Classic Light and Classic Dark have the raised buttons of twenty years ago.
- **The whole manual is inside.** Press F1. It works without the internet.
- **It speaks seven languages:** English, German, Spanish, French, Indonesian, Brazilian Portuguese and Russian. The manual is in English.

## For code and for prose
- **The [scope lens](manual/settings.md)** lights up the function or the loop you're in, and dims the rest.
- **[Replace All](manual/search-and-replace.md) works in every open tab.** You see how many matches each has, and tick the ones you want.
- **The [spell checker](manual/spell-checking.md) knows what code is.** In a program it checks only the comments and the strings. In a letter it checks everything.
- **It counts and completes words.** [Statistics](manual/window-and-tabs.md) has the words of the text and of what you've selected, and Ctrl+Space lists the [words you've already used](manual/edit-commands.md).
- **[Typewriter mode](manual/settings.md)** keeps the line you're writing in the middle of the window. The text moves, and your eyes don't have to.
- **It colours more than 150 kinds of files,** from Ada to YAML. A file of your own [adds one more](manual/settings.md).

## It minds its own business
- **No account, and no reports.** Vermilion never tells anybody what you do with it.
- **No browser inside.** It's a small, native Linux program.
