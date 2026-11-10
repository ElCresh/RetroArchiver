# 3.5" floppy archiving procedure

What RetroArchiver (and `dskrun`, its console twin) does with each floppy,
and how to read what it reports. Machine setup is in [setup.md](setup.md).

## Before inserting a floppy

**Write-protect tab locked.** RetroArchiver only reads: the tab makes
sure nothing can write to the original.

## What happens for each floppy

1. **Scan** (`samdisk scan a:`), saved as `FLOPPY01.scan.txt`. It shows
   the geometry and, for each track, the sectors. SAMdisk marks bad
   sectors in square brackets (`5[dc]`, `9[ic,-512]`); `7d` is a sector
   with deleted data, which is normal and also used by copy protections.
2. **Reads** (`samdisk copy a: FLOPPY01.dsk`). Normally two reads, and a
   third if the first two disagree, up to the maximum set in the window
   (default 3).
   If the scan already found bad sectors, the disk is treated as
   **fragile**: one read only, with strong retries
   (`--retries=30 --rescans=5`), because every extra pass risks finishing
   it off.
3. **Comparison** of the reads, the same analysis as `dskdiff`, saved as
   `FLOPPY01.diff.txt`, with the outcome in the table.
4. At the end of the box, the BagIt package is closed: SHA-256 of every
   file in `manifest-sha256.txt`, re-checked before closing.

The outcomes, as `metadata.json` stores them (the window shows them in its language;
version 261017 stored the Italian words, which are still read):

| Outcome | When |
| --- | --- |
| clean (pulito) | the reads are identical, or differ only in the extra cylinders or the header |
| marginal (marginale) | after the last read the reads still differ in the data area (with three or more: tracks that change), or a read has no EDSK header and its tracks cannot be mapped |
| error (errore) | a read could not be compared (unreadable file) |
| fragile | the scan found bad sectors; read once with strong retries, not compared |
| read-failed (lettura fallita) | SAMdisk could not read the disk: retry or skip |

A disk that has to be read again keeps its earlier reads: the new ones
are added (`_b`, `_c`, ... up to six) and all of them are compared together.

## Why .dsk (EDSK) and not raw

A raw image is the bare concatenation of the sectors: no metadata, a fixed
size, a perfectly regular geometry taken for granted. EDSK keeps what
SAMdisk saw: the multiple copies of unstable sectors, the real size of
each track, unformatted tracks and extra cylinders. Images are archived as
`.dsk` and never converted.

SAMdisk 3.8.12 does not accept `.img` or `.raw` as output names.

## Reading the comparison

**Where the real disk ends.** In an EDSK of a standard 1.44 MB disk the
data of cylinders 0 to 79 take **1,515,776 bytes**: 256 bytes of header,
plus 160 tracks, each with a 256-byte Track Information Block and 9,216
bytes of data. Beyond that offset are the extra cylinders, where the disk
is not formatted and SAMdisk reads magnetic noise that differs at every
pass: differences there say nothing about the disk. Differences before it
are real data.

**Tracks that change size.** In an EDSK a track grows when SAMdisk saves
several copies of a sector that gave different data on successive
rereads: it means it met errors there and had to insist. Two reads of the
same track with different sizes show where that happened.

**Three or more reads.** `dskdiff` then counts, for each track, how many
different variants there are and whether one has a majority.

**Non-standard formats.** The number of cylinders is detected from the
formatted tracks and rounded down to the nearest standard geometry, so a
40-cylinder disk is not compared as if it had 80. `dskdiff -c N` forces
the number of cylinders when a disk really has a non-standard format.

## Checking a package later

After moving the archive, a package can be checked again with
`python3 tests/check_bag.py "D:\Archive\Monkey Island"` (any BagIt 1.0
validator works too).

## Editing a closed box

A closed box can be changed from the archive: select it and press
**Edit** (or Archive > Edit box...). The dialog has two tabs:

- **Box**: title, platform, publisher, year, language, edition, notes.
  Changing the title, the edition or the language renames the folder,
  "Title (Edition) [Language]";
  the line at the bottom shows the new name.
- **Media**: how many floppies, CDs and DVDs, and one row per medium with
  its outcome and how it was read. Tick the media to read again, or to
  read if they are missing. A lower number removes the **last** media of
  that kind; file names never change.

**Save** shows what will change and asks for confirmation; the package
is checked, changed and closed again in one step. **Save and read** then
reads the ticked media one at a time, with the usual flow (reads,
comparison, EDC/ECC, redump). Each medium is saved as soon as it is read:

- the new read is better: it is kept, the old one goes to
  `set-aside/NAME.replaced`;
- it is worse: the old one stays, the new one goes to
  `set-aside/NAME.rejected`, and the window offers Retry (clean the disc);
- as good but different: the window asks which one to keep;
- identical: nothing changes.

The order, from best: verified by redump, clean read with DiscImageCreator
`cd` (or a clean floppy), clean read with `data`, marginal or unstable,
fragile or read once, with errors, failed.

Nothing is ever deleted: removed media go to `set-aside/NAME.removed`,
damaged files of a medium read again to `.damaged`, and the old manifests
and `metadata.json` to `set-aside/previous-DATE/`. The `history` list in
`metadata.json` says what changed, when, why (the optional Reason) and,
for a CD, with which drive and method. Stopping in the middle leaves the
medium in hand as it was; those already saved keep their new reads.

The change goes through a journal in the bag's `editing/` folder: after a
power cut the archive finishes it or puts the old box back when it opens,
never a mix. Boxes made by 261017 must be converted before they can be
edited.

From the console: `dskrun --reread cd1,cd2 -t "Windows 2000 Server"`
(or `--reread missing` to complete a closed incomplete box).

## Converting boxes made by 261017

Boxes closed by the first release (261017) are read as they are, but they
must be converted before they can be edited. When the archive holds some,
the window asks once at start: **Convert**, **Later** (asked again at the
next start) or **Don't ask again**. Tools > Convert the boxes...
does it at any time, and Edit on an old box offers to convert it first.

Each box is checked against its manifests first: a damaged one is not
touched and is listed with the reason. Converting rewrites
`metadata.json` in schema `retroarchiver-3` (outcomes in English, a
`convert` entry in its history), `bag-info.txt` and the manifests, and
moves `messi-da-parte/` to `set-aside/` (`.danneggiato` becomes
`.damaged`, `.duplicato` `.duplicate`). Nothing in `data/` changes, the
folder keeps its name, and the old `metadata.json`, `bag-info.txt` and
manifests stay in `set-aside/previous-DATE/`. A box of 261017 left open is
converted when it is resumed and closed.

From the console: `dskrun --convert -o DIR` (all the old boxes of DIR) or
`dskrun --convert -t TITLE`; exit code 1 if one was not converted.

## Moving, renaming and refreshing the archive

The archive is the folder: there is no index to keep in step, and
`archive.csv` is only a log. A box is its title, edition and language in
`data/metadata.json`; the folder name is a label. Box folders can be
copied to another PC or renamed by hand, and Resume, Edit and `dskrun -t`
still find them.

- **Two folders with the same box** (a copy made by hand): both rows are
  marked in the list, and Resume, Edit and `dskrun` stop naming the two
  folders and how many media each has read. Keep one, move the other out
  of the archive folder or delete it.
- **An empty archive** says why: the folder does not exist, it holds no
  box, or the boxes are in one of its subfolders, and **Use that folder**
  switches to it.
- **Archive > Refresh** (F5) reads the folder again. The list also
  refreshes by itself when you come back to the window from another
  program.

## A big archive, a network drive, long paths

- **The scan.** The window keeps in memory what it read of each box, and
  the next reading (when you come back to the window, after a save) reads
  again only the boxes whose folders list something different: the box's
  own folder, `data/`, `uploads/`, `editing/` and `set-aside/`, each
  entry with its size and time. Nothing is written to disk for this, and
  **Archive > Refresh** (F5) reads every box again.
- **Renaming on a network drive.** Windows XP speaks only SMB1: a box's
  folder is renamed without the "replace" flag, and when the server
  answers "access denied" or "in use" the rename is tried again every
  half second for about twelve seconds. A rename that still fails
  reports Windows' error code.
- **Long paths.** Paths over Windows' 260 characters are read and
  written. The programs RetroArchiver does not control cannot follow,
  and it says so instead of failing halfway: a read does not start (and
  a new box is not created) if the paths of the reads would pass 259
  characters, because SAMdisk and DiscImageCreator could not write
  there; Delete and Free space stop if something in the folder is too
  deep for the Recycle Bin; **Open with Windows** in the image viewer
  says the path is too long. An image whose path is too long shows its
  placeholder instead of a thumbnail.

## One archive, two computers

The archive can sit on a network share opened by more than one PC. While
a PC reads, edits, converts or uploads a box, or attaches images to it,
the box's folder holds a small file, `.in-use`: the computer's name, the
process and when the work began. That PC writes it again every minute
(the file's modification time is its sign of life) and removes it when
the work ends. It is outside the manifests and is never uploaded.

On the other PC the box shows as **in use on NAME** in the list and in
the detail pane, and Resume, Edit, Images, Delete, Free space, the upload
and `dskrun` stop with a message that names the computer and since when.
Above all, the half-done edit they see in `editing/` is not treated as an
interruption: it is neither finished nor undone from there.

If the PC at work crashes or loses the network, the mark goes stale: ten
minutes after its last sign of life any PC takes the box over and the
interrupted change is finished or undone as usual. On the same PC that
happens at once, because the process that wrote the mark no longer runs.
The ten minutes are measured on the file server's clock (the mark's time
against that of a file written at that moment in the same folder), so the
clocks of the two PCs need not agree.

## Images of the box

A closed box can hold the scans of what it is made of: the box itself
(front, back, spine, top, bottom), each medium (front and back) and the
inserts (manual, cards, illustrations). Scan and crop them with your own
tools; RetroArchiver takes the files as they are and never converts them.
JPEG, PNG, TIFF, BMP and GIF are accepted, and PDF as an insert.

**Archive > Images...** on a closed box, or the **Images...** button among
the actions of the selected box (under Edit):

- **Add...** takes one or more files from any folder, a network path
  included. What each one shows is proposed from its name (`front`,
  `back`, `fronte`, `retro`, `cd2`): check it, and set kind, medium, side
  and description under the list.
- **Remove**, **Up** and **Down** change the list; **View** opens an image.
- **Save** lists what changes and asks. The files are copied into
  `data/images/` (`box-front.jpg`, `cd02-front.png`, `insert-01.tif`; a
  second front is `box-front-2`), the package is closed and checked again.
  The copy can be stopped: the box then stays as it was. A file already
  attached is not added twice.

Nothing is deleted: an image removed goes to `set-aside/` as
`NAME.removed`, and removing a medium with Edit sets its images aside with
it. The strip of thumbnails in the detail pane opens a window that shows
the images one by one (arrow keys; **Open with Windows** for the real
zoom). The thumbnails are cached in `%APPDATA%\RetroArchiver\thumbs`,
never in the archive; at startup those not shown for 180 days go, and
the least recently shown ones beyond 200 MB.

A box with images is written as schema `retroarchiver-4`; versions up to
261104 refuse to open it ("update the program") rather than lose the
description of the images at their first edit. Without images a box stays
`retroarchiver-3`, exactly as before. On Archive.org the images go up with
the package, and a box that gets images after its upload is marked *to
update*.

From the console:

```
dskrun --add-image FILE --as WHAT [--note TEXT] [--reason TEXT] -t TITLE [-o DIR]
dskrun --images -t TITLE
dskrun --remove-image NAME -t TITLE
```

`WHAT` is `box-front`, `box-back`, `box-spine`, `box-top`, `box-bottom`,
`box-other`, `case-front`... `case-other` (the jewel case or sleeve, apart
from the outer box, with the same sides), `cd2-front`, `floppy3-back` or
`insert`.

## Freeing space

Reads that were set aside stay in `set-aside/` next to `data/`. **Archive
> Free space...** on a closed box removes only what is superseded:

- `.identical`: a re-read equal to the one kept;
- `.duplicate` and `.failed` of a medium that later ended `clean` or
  `redump-verified`. Of a `.failed` folder the `.txt` logs stay.

Everything else stays: `.damaged`, `.replaced`, `.rejected`, `.removed`,
`previous-DATE/`, and any read of a medium that did not end well, since it
may be the only one. `data/`, the manifests and `metadata.json` are never
touched, so the package stays valid and its state on Archive.org does not
change.

The window lists the entries with their size and asks for confirmation;
they go to the Recycle Bin, so the space comes back when it is emptied.
The same question is offered when a box closes with every medium read
well.

From the console: `dskrun --free-space -o DIR` (all the closed boxes) or
`dskrun --free-space -t TITLE`. It lists, asks Y/N and deletes for good:
the console has no Recycle Bin.

## Uploading to Archive.org

**Archive.org...** on a closed box opens the upload window (the IA-S3
keys go in Tools > Settings > Archive.org first).

- **Upload** sends the package, file by file with its MD5, and resumes
  where it stopped if interrupted. Each file goes up in one request:
  with a file of 2 GB or more the window first says which one, and that
  a lost connection sends that file again from its first byte.
- After the upload the item is read back and compared (size, MD5, SHA-1,
  fields). RetroArchiver no longer waits up to ten minutes for
  Archive.org's tasks: with tasks still queued it looks at the item at
  once, and verifies it if the files and fields are there; otherwise it
  tries again every 10 seconds for one minute, and then the box stays
  *to verify*.
- **Verify** on a box already uploaded reads the item and compares it
  with what the last upload sent. Nothing is sent, no field is written,
  no "I understand" is asked. Outcomes: *verified*; *failed* (a file or
  a field differs: the window says which); *still to verify* (Archive.org
  has tasks and the item is not complete: press Verify again later). If
  the item is no longer on Archive.org the window says so and nothing
  changes here: Upload sends the box again from the start. Verify is not
  available while an upload is half done.
- A box in use on another computer is not uploaded; a box being uploaded
  is in use for the other computer.

## SAMdisk traps already met

Verified by hand on the target PC.

- SAMdisk **3.x** is needed: the 4.0 alphas lost access to real floppy
  drives on Windows.
- `samdisk list` does not list floppies: to check that the drive answers,
  use `samdisk rpm a:` (about 300 rpm).
- The short form `-R5` is rejected ("unknown option -- 5"): the number of
  rescans only works in the long form, `--retries=30 --rescans=5`.
- `samdisk scan` also works on a `.dsk` file: that is how the scan of a
  test image is made without a floppy.
- The progress of `copy` (`Reading Cyl 3  Head 0`) is written only to a
  real console, never to a pipe: RetroArchiver runs SAMdisk in a hidden
  console for this reason.
