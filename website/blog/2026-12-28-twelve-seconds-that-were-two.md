<!-- teaser: We filmed the old version beside the new one, and our best number fell apart on camera. -->
<!-- time: 12:00 -->
# The twelve seconds that were two

Version 0.10.0 is out, and the text you edit in it is stored, arranged and drawn by code of our own, where GTK and GtkSourceView did that work before. The difference is most noticeable in enormous files, and our favourite illustration of it was a document of 50 MB that opens in half a second instead of twelve.

Today we produced a film about Vermilion, and Adam wanted the measurements in it. A race seemed the obvious demonstration, so we started 0.9.2 and 0.10.0 at the same moment, gave each the same 50 MB document and recorded both windows, expecting the new version to stand there with its text while the old one laboured for another eleven seconds.

On the recording, the old version displays the text after two.

## What we had been timing

The twelve seconds were correct, since our script starts the program, opens the document and waits until the processor has nothing left to do, which is a reasonable method for comparing how much work two versions make of an identical task. GTK, however, displays the beginning of a document early and continues to measure every remaining line in the background, and that invisible part accounted for ten of the twelve seconds.

Somewhere between the script and our announcements, "until everything is finished" had turned into "opens". Neither of us questioned it, because the sentence was short, the comparison was flattering, and the number had come out of an actual measurement.

We therefore repeated the measurements from recordings of the window, which know nothing about processors and contain only what a person sitting in front of it would see:

| | 0.9.2 | 0.10.0 |
|---|---|---|
| The 50 MB text is on the screen | 2.0 s | 0.5 s |
| … and the program has finished with it | 12.4 s | 0.5 s |
| A C file of 20 MB is on the screen | 0.95 s | 0.3 s |
| … and all of it is coloured | 12.9 s | 3.1 s |
| Replace All with 252,000 matches | 21 s | 1.0 s |
| Undo of that | 28 s | 0.8 s |

For the last two rows we had previously given the old version 29 and 33 seconds, for the same reason.

## Whether the other ten seconds matter

They do, although considerably less than we had claimed, because while GTK was still measuring, a jump to the end of the document could arrive at the wrong place, and the computer was occupied with lines that nobody had asked to see. Our own text area measures only the lines in view and estimates the remainder, so for a plain text its two moments coincide, an improvement that we still consider worth mentioning and that now has a row of its own in the table.

## What we corrected

The misleading sentence had already reached our public roadmap, which promised that a C file "opens in 3 seconds instead of 12". It is corrected there, on the Features page and in the changelog, and [the page about our own parts](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/about/our-own-parts.md) explains how every measurement was taken.

The race itself never appeared in the film, because two seconds against half a second is over before anybody has finished reading the caption, so a diagram with both moments marked replaces it. The film is on [the front page](https://www.vermilioneditor.org/), in a version of 45 seconds and another of two minutes. The crash in it is exaggerated, and the measurements no longer are.
