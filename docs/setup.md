# RetroArchiver: requirements and setup guide

How to prepare the PC that archives floppies and CDs/DVDs. Each item says
whether it is **verified** (tested on the XP VM or on the PC) or **to be
verified**.

Status at 17 October 2026: floppies work and are tested on the physical
PC. CDs and DVDs are in the program and tested on the VM with a fake
DiscImageCreator; the real DIC starts on XP and reads the disc's table of
contents, but dumping a real CD still has to be tested on the physical PC.

**Everything is installed with `RetroArchiver-Setup.exe`** (see
[Installation](#installation)): RetroArchiver, SAMdisk, fdrawcmd.sys and
DiscImageCreator, whose `DiscImageCreator.exe` and `EccEdc.exe` are our
static builds: no Visual C++ runtime is needed (since 2026-12-15 the setup
no longer installs one). Nothing to install by hand.

**Space for a CD:** DiscImageCreator saves the tracks, a single image, the
subchannel and the C2 data: an 80-minute CD needs about 1.6 GB.
RetroArchiver checks the free space before reading.

## In short

| What | Needed for | Status |
|---|---|---|
| PC with Windows XP SP3, 32-bit | everything | verified (VM and PC) |
| Floppy controller on the motherboard | floppies | required by fdrawcmd.sys |
| fdrawcmd.sys | floppies | in the setup; verified (PC) |
| SAMdisk 3.8.12 (3.x series) | floppies | in the setup; verified (PC) |
| CD/DVD drive | CDs/DVDs | present on the PC, model still to be read |
| DiscImageCreator 20260101 | CDs/DVDs | in the setup, with our static builds of `DiscImageCreator.exe` (20260101-w2k2) and `EccEdc.exe` (20250115-w2k1): no Visual C++ runtime |
| Administrator account | DiscImageCreator | to be verified |
| NTFS disk for the archive | DVDs over 4 GB | recommended |
| redump DAT "IBM PC compatible" | verifying CDs | optional |
| RetroArchiver-Setup.exe | everything | verified (VM and PC): install, update, uninstall (VM) |

## The PC

- **Windows XP SP3, 32-bit.** The RetroArchiver programs are static Win32
  executables: they run from XP to Windows 11 without installing anything.
- **Floppy controller on the motherboard.** USB floppy drives do not give
  the control that is needed (retries, non-standard formats), and
  fdrawcmd.sys needs a native controller. Reference machine: Gigabyte
  GA-EP45-DS3LR.
- **BIOS:** `Legacy Diskette A` set to `1.44M, 3.5 in`; `SATA RAID/AHCI
  Mode` set to `Disabled` (XP has no AHCI driver of its own: in IDE mode
  it installs without extra drivers). The archiving procedure is in
  [procedure.md](procedure.md).
- **Administrator account.** DiscImageCreator talks to the optical drive
  with direct SCSI commands, which on XP need administrator rights (to be
  verified at the first test).
- **Space and file system.** A floppy is about 1.5 MB per read, a CD up to
  ~800 MB, a DVD up to 8.5 GB. The archive goes on **NTFS**: FAT32 cannot
  hold files over 4 GB.
- **No Internet.** XP has had no updates since 2014: the files it needs
  are downloaded on another PC and carried over on a USB stick.

## Installation

1. Carry `RetroArchiver-Setup.exe` (about 13 MB) to the XP PC on a USB
   stick.
2. Double-click `RetroArchiver-Setup.exe` (an administrator account is
   needed). First it asks for the language, English or Italian (the one
   of Windows is proposed; an update proposes the previous choice): the
   pages, the final summary and `install-check.txt` are in that language,
   and RetroArchiver starts in it too. The pages: welcome, third-party
   programs (credits and licenses, in English in both languages,
   to read only: Next goes on), components (all selected), folder (Program
   Files: `C:\Programmi\RetroArchiver` on Italian XP,
   `C:\Program Files\RetroArchiver` on English XP), progress, finish.
   `<folder>` below is the chosen one.

   | Component | Where | |
   |---|---|---|
   | RetroArchiver | `<folder>\` | required: `RetroArchiver.exe`, `dskrun.exe`, `dskdiff.exe`, `README.txt`, the guides in `docs\`, the third-party notices and licenses in `licenses\` |
   | SAMdisk 3.8.12 | `<folder>\tools\samdisk\` | with its license |
   | fdrawcmd.sys 1.0.1.11 | Windows driver | runs Simon Owen's `FdInstall.exe /S` |
   | DiscImageCreator 20260101 | `<folder>\tools\DIC\` | the whole `Release_ANSI` folder, with `LICENSE` and `README.md` from the zip; then, on every Windows, our static `DiscImageCreator.exe` (20260101-w2k2, with `NOTICE.w2k.txt`, `CHANGES.w2k.txt`, `README.w2k.md`) and `EccEdc.exe` (20250115-w2k1, its notices in `EccEdc-w2k\`) over the official ones |

   It creates the archive folder `C:\RetroArchive` (on the system drive),
   the Start menu shortcuts (RetroArchiver, Read me, Third-party notices,
   Uninstall RetroArchiver) and the desktop one, and the RetroArchiver
   entry in Add or Remove Programs.
3. At the end the setup tests the programs and reports on the last page
   (and in `<folder>\install-check.txt`, written by the setup as
   administrator: it applies to the whole installation and any user can
   read it): the SAMdisk version, whether fdrawcmd.sys is installed and
   running, the full DiscImageCreator version (`20260101T000004` is our
   static build), whether EccEdc is there, and the archive folder.
4. **Restart** if the last page asks: a freshly installed fdrawcmd.sys
   usually starts only after a restart.

**The default RetroArchiver.ini.** Next to `RetroArchiver.exe` the setup
writes the defaults: `ArchiveFolder=C:\RetroArchive`, `MaxReads=3` and
`UILanguage` (the language chosen at its start) in `[General]`;
`SAMdisk=<folder>\tools\samdisk\samdisk.exe`, `ReadFrom=a:` and
`FileName` in `[Floppy]`; `DiscImageCreator=<folder>\tools\DIC\DiscImageCreator.exe`,
`Drive=` the first CD drive it finds (otherwise `D:`), `CDFileName` and
`DVDFileName` in `[Optical]`. If the file already exists its values stay:
only missing keys are added. RetroArchiver only reads it; each user's
choices go into their own `Application Data` (see
[RetroArchiver](#retroarchiver)).

Version 261017 wrote the keys in Italian (`[Archiviazione]` with
`Cartella`, `LeggiDa`...; `[Finestra]` with `X`, `Larghezza`...). An update
converts the defaults ini and the ini of the user who installs: each value
moves to its English key and the Italian keys go; `install-check.txt` says
how many were moved. The other users' ini are converted by the window the
first time they open it. Until then RetroArchiver still reads the Italian
keys where the English ones are missing.

**Updating.** Run the same setup again, or a newer one: if RetroArchiver
is open it asks to close it (with a box in progress the window asks
whether to leave it open: it can be resumed later from the archive), then
it replaces the programs. Settings and archive stay as they are. An
installation made by the earlier setup in `C:\RetroArchiver` is updated
in place: its `RetroArchiver.ini` becomes the defaults ini, so the earlier
choices stay (`ArchiveFolder=C:\RetroArchiver\Archivio` too). SAMdisk and
DiscImageCreator, which that setup had put in `C:\samdisk` and `C:\DIC`,
move to `tools\`: their old files are removed (only the ones the setup put
there). An old ini that still says `C:\samdisk\samdisk.exe` is not a
problem: if nothing is there RetroArchiver uses the one in `tools\` and
says so in the status bar. Files with the earlier names (`Disinstalla.exe`,
`LEGGIMI.txt`, `verifica-installazione.txt`, `docs\procedura.txt` and
their shortcuts) are removed.

**Uninstalling.** From Add or Remove Programs (or the Start menu): it
removes the programs, SAMdisk and DiscImageCreator, the defaults ini, the
licenses and the shortcuts. **It does not touch the archive**; for the
settings of the user who uninstalls (`Application Data\RetroArchiver`) it
asks (the suggested answer is to keep them). It does not remove
fdrawcmd.sys, which has its own *Fdrawcmd.sys 1.0.1.11* entry in Add or
Remove Programs, nor a Visual C++ runtime that an older setup installed.

**Silently.** `RetroArchiver-Setup.exe /S` installs everything without
questions (`Uninstall.exe /S` removes it, keeping the user's settings);
the summary is in `install-check.txt`.

The sections below say what each program does and how it would be
installed by hand.

## Floppies

1. **fdrawcmd.sys** from <https://simonowen.com/fdrawcmd/> (`FdInstall.exe`,
   in the setup): it installs as a filter under the floppy controller.
   After installing, restart the PC (or disable and re-enable the
   controller in Device Manager).
2. **SAMdisk 3.8.12** from <https://simonowen.com/samdisk/>
   (`SAMdisk3812.zip`, in the setup): it is not installed, `samdisk.exe`
   is extracted to `<folder>\tools\samdisk\` (the setup does it). The
   **3.x series** is needed: the 4.0 alphas do not read real floppies on
   Windows.
3. **Check**, with an expendable floppy in the drive:

   ```
   "C:\Programmi\RetroArchiver\tools\samdisk\samdisk.exe" rpm a:
   ```

   It should report about 300 RPM. `samdisk list` does not list floppies.

## CDs and DVDs

1. **Drive.** DiscImageCreator recommends non-OEM PLEXTOR drives (in its
   documentation, `Doc\TestedDrive.txt`): they can read in "scrambled"
   mode, the lead-in and the lead-out, which full dumps and copy
   protections need. With other drives DIC works with the `swap` command
   or with limits. DIC reports your drive's model at the first test.

   A drive that cannot read the lead-in or the lead-out (for example the
   ASUS DRW-08D6MT) makes DIC's `cd` command fail at LBA -1. RetroArchiver
   then reads a **data CD of a single track** again by itself with DIC's
   `data` command, from sector 0 to the lead-out, and writes the `.cue`
   and the `.dat` that `data` does not write. Every sector of such a read
   carries its own EDC/ECC: if they all match and there are no C2 errors,
   one read is enough (outcome "clean", `"read_method": "dic-data"` in
   `metadata.json`); otherwise a second read is compared as usual. One
   read is enough only when EccEdc's result ("[NO ERROR] ... match all")
   is in DIC's console of that read: if EccEdc did not run, EDC/ECC is
   "not checked" (`"edc_errors": null`) and a second read follows. It is a
   faithful copy of the data, but not a redump-grade dump. The window
   remembers the drive in the user's `RetroArchiver.ini`
   (`[Optical] NoLeadInDrives`, vendor, product and firmware) and from then
   on reads its data CDs with `data` straight away; the status bar says so.
   Audio and mixed-mode CDs still need a drive that reads the lead-in.
2. **No Visual C++ runtime.** The official `DiscImageCreator.exe` and
   `EccEdc.exe` need the Visual C++ 2015-2019 x86 runtime (14.27 is the
   last one that installs on XP, none installs on Windows 2000). The setup
   replaces both with our static MinGW builds, which need nothing: the
   forks <https://github.com/ElCresh/DiscImageCreator> and
   <https://github.com/ElCresh/EccEdc>, branch `w2k`, releases
   `20260101-w2k2` and `20250115-w2k1`. Of the other programs of the
   package, DIC runs `i6comp.exe` and `E_WISE_W.EXE` (only kernel32 and
   user32: they start everywhere) while it looks for protections, and
   `DVDAuth.exe` (for the key of a CSS-protected DVD) and `unscrambler.exe`
   (raw DVD reads, not used by RetroArchiver), which do need the runtime.
   Without it `DVDAuth.exe` does not start: Windows would show its "a DLL
   is missing" box and DIC, which runs it with `system()`, would wait until
   someone clicks. RetroArchiver starts DIC with that box turned off
   (`SetErrorMode`, which the children inherit), so `DVDAuth.exe` exits at
   once (0xC0000135; 128 on Windows 2000) and DIC goes on without the
   DVD's CSS key. Seen with a test program that lacks a DLL on the Windows
   2000 VM: started by hand it stops on the box, started by RetroArchiver's
   runner it exits with no box; not yet tried with a CSS DVD.
3. **DiscImageCreator 20260101** (in the setup) from
   <https://github.com/saramibreak/DiscImageCreator/releases>
   (`DiscImageCreator_20260101.zip`, 546 KB, SHA-256
   `f8e4814fca491f0f713b346fb406ed6807ae514507d494d1caea0718dea06ffc`):
   the `Release_ANSI` folder is extracted to `<folder>\tools\DIC\`, then
   the two exes of step 2 go over the official ones. The `zlib1.dll` of
   the package is no longer used: our build has zlib inside.
   From a folder with spaces (`C:\Program Files\...` on English Windows)
   DIC starts: `/v` and `ls` were tested on a Windows 11 host with DIC in
   `...\Program Files prova\RetroArchiver\tools\DIC\` (RetroArchiver
   quotes the path). Actually reading a disc from there, which also uses
   `EccEdc.exe` and the files next to DIC, is still to be tested.
   Started by hand without arguments, DIC ends with "Press any key to
   continue": that is normal. RetroArchiver starts it without a console
   and it does not hang.
4. **redump DAT** (optional) from <http://redump.org/downloads/>, system
   "IBM PC compatible": download it on another PC and put it in
   `<folder>\`, next to `RetroArchiver.exe`. With the DAT, a CD that is in
   the database is "verified by redump"; without it, two reads are made
   and compared. The window shows the DAT's date and warns when it is old.
5. **Check:** `<folder>\tools\DIC\DiscImageCreator.exe /v` should print
   the version (`32 bit, AnsiBuild, 20260101T000004` and "RetroArchiver
   build for Windows 2000 and later (MinGW, static), w2k2"; the official
   build says `20260101T233129`). If "VCRUNTIME140.dll was not found"
   appears instead, that is the official build, not the setup's. In
   RetroArchiver's box preparation the status bar
   shows the version when it finds the program.

## RetroArchiver

1. The setup puts it in Program Files (`<folder>`): `RetroArchiver.exe`
   (the window), `dskrun.exe` and `dskdiff.exe` (console),
   `RetroArchiver.ini` with the defaults, and the window's languages in
   `lang\` (`it.lng`, `en.lng`). By hand, copying the three `.exe` files
   to a folder is enough: they need nothing else, and without `lang\` the
   window speaks the English built into it.
2. Settings live in two `RetroArchiver.ini` files, both UTF-16 with a BOM
   (paths with accented letters survive):

   - **the defaults**, next to `RetroArchiver.exe`: the setup writes them,
     the window only reads them (in Program Files a normal user cannot
     write);
   - **the user's choices**, in `%APPDATA%\RetroArchiver\RetroArchiver.ini`
     (on XP `C:\Documents and Settings\<user>\Application Data\RetroArchiver\`,
     `Dati applicazioni` on Italian XP): the only file the window writes,
     by itself, and only with the values that differ from the defaults.
     The folder is created at the first choice.

   For each key the user's value wins, otherwise the default, otherwise
   the value built into the program. This way a new default brought by an
   update reaches whoever had not changed it. The window's Tools >
   Settings (Strumenti > Impostazioni) edits them in four tabs, General,
   Floppy, CD and DVD, Automatic, checks them on OK and applies them at
   once (the language too); it is greyed out while a box is being read.
   The keys:

   | Section | Key | Setup default | Without any ini | What |
   |---|---|---|---|---|
   | `General` | `ArchiveFolder` | `C:\RetroArchive` | `C:\RetroArchive` (system drive) | where the boxes go |
   | `General` | `MaxReads` | `3` | `3` | maximum reads per disk |
   | `General` | `Sounds` | | `0` | 1 = Windows sounds instead of beeps |
   | `General` | `UILanguage` | the setup's language | empty | the window's language, see below |
   | `Floppy` | `SAMdisk` | `<folder>\tools\samdisk\samdisk.exe` | `samdisk` | the program for floppies |
   | `Floppy` | `ReadFrom` | `a:` | `a:` | floppy drive, or a `.dsk` file for tests |
   | `Floppy` | `FileName` | `FLOPPY{nn}` | the same | file names |
   | `Optical` | `DiscImageCreator` | `<folder>\tools\DIC\DiscImageCreator.exe` | `DiscImageCreator` | the program for CDs and DVDs |
   | `Optical` | `Drive` | the first CD drive | `D:` | the CD/DVD drive letter |
   | `Optical` | `CDFileName`, `DVDFileName` | `CD{nn}`, `DVD{nn}` | the same | file names |
   | `Optical` | `DatFolder` | | empty | where the redump DATs are; empty = the program's folder |
   | `Optical` | `DriveOffset` | empty | empty | the CD drive's read offset in samples (`+6`), for DIC's question |
   | `Optical` | `NoLeadInDrives` | | empty | drives learned not to read the lead-in, `;` between them |
   | `Automatic` | `Enabled` | | `0` | 1 = the Automatic checkbox, the last choice in the box preparation |
   | `Automatic` | `CountdownSeconds` | | `5` | seconds between the label and the read, 1 to 60 |
   | `Automatic` | `FloppyCheckSeconds` | | `2` | how often the empty floppy drive is asked, 1 to 30 (twice as often while the disk just read is in) |
   | `Box` | `Platform`, `Language` | | empty | the last choice in the box preparation |
   | `Window` | `X`, `Y`, `Width`, `Height`, `Maximized` | | | the window position, only in the user's ini |

   The keys of 261017 and the ones that replaced them: `[Archiviazione]`
   `Cartella` → `[General] ArchiveFolder`, `LettureMax` → `MaxReads`,
   `Suoni` → `Sounds`; `SAMdisk`, `LeggiDa` → `[Floppy] SAMdisk`,
   `ReadFrom`; `NomeFloppy` → `[Floppy] FileName`; `DiscImageCreator`,
   `LettoreCD`, `NomeCD`, `NomeDVD` → `[Optical] DiscImageCreator`, `Drive`,
   `CDFileName`, `DVDFileName`; `AutoMode` → `[Automatic] Enabled`;
   `Piattaforma`, `Lingua` → `[Box] Platform`, `Language`; `[Finestra]`
   `X`, `Y`, `Larghezza`, `Altezza`, `Massimizzata` → `[Window] X`, `Y`,
   `Width`, `Height`, `Maximized`. `NomeFile` is dropped. A key in English
   wins over its Italian one; the window converts the user's ini by itself
   at its first start, the setup the defaults.

   `UILanguage` is the window's language: `it`, `en` (the name of a file in
   `lang\`) or empty to follow the language of Windows. The setup writes
   the language chosen at its start in the defaults; Program language
   (Lingua del programma) in Settings writes the user's
   choice, and the window changes at once. Windows in Italian gives
   Italian, any other language English, unless `lang\` has a file for it.
   If
   `SAMdisk` or `DiscImageCreator` cannot be found (an older ini with
   `C:\samdisk`), the window uses the ones in `tools\` next to the
   executable.

   The redump DAT goes next to `RetroArchiver.exe` (in Program Files this
   needs an administrator), or in the folder chosen in Settings
   (`DatFolder`): the window finds it by itself and shows its date in the
   status bar.

   The language files, `lang\<code>.lng`, are UTF-8 text with one
   `key=text` per line (`en.lng` explains the format at its top). A new
   language is a copy of `en.lng` with the texts translated, saved as
   `lang\de.lng`, `lang\fr.lng`...: it appears in Program language by
   itself. A text that is missing, or whose `%` placeholders differ from
   the English ones, stays in English. The setup removes only `it.lng`
   and `en.lng`.
3. **Check:** open `RetroArchiver.exe`. It opens on the Archive (empty the
   first time). With New box (Nuovo cofanetto), the status bar at the
   bottom left should say "SAMdisk 3.8.12"; once title, platform and media
   are filled in, "Pronto" (ready) appears at the bottom right.

## Recommended folders

The setup's ones, on Italian XP:

```
C:\Programmi\RetroArchiver\RetroArchiver.exe
C:\Programmi\RetroArchiver\RetroArchiver.ini      (the defaults, read-only)
C:\Programmi\RetroArchiver\lang\                  (the window's languages: it.lng, en.lng)
C:\Programmi\RetroArchiver\<redump DAT>.dat
C:\Programmi\RetroArchiver\licenses\              (third-party notices and licenses)
C:\Programmi\RetroArchiver\tools\samdisk\samdisk.exe
C:\Programmi\RetroArchiver\tools\DIC\DiscImageCreator.exe   (with its files)
C:\Documents and Settings\<user>\Dati applicazioni\RetroArchiver\RetroArchiver.ini
C:\RetroArchive\                                  (the archive: better a large NTFS disk)
```

The archive is moved from the window (the Folder field, or the one at
the top of the Archive): the choice goes into the user's ini.

## Credits and licenses

RetroArchiver bundles and installs, unmodified, SAMdisk 3.8.12 and
fdrawcmd.sys 1.0.1.11 by Simon Owen (MIT) and DiscImageCreator 20260101 by
sarami (Apache 2.0), with our static builds of DiscImageCreator (Apache
2.0) and EccEdc (GPL 3 or later), whose sources are in the forks named
above. Authors, sites, licenses and what
RetroArchiver does with each program are in
[THIRD-PARTY-NOTICES.txt](../THIRD-PARTY-NOTICES.txt); the original license
texts in `installer/licenses/`. The setup shows the notices before the
components and installs them in `<folder>\licenses\`, with each program's
license also next to it in `tools\`; the Start menu has *Third-party
notices*. redump DATs have their own terms and the setup does not include
them.

Third-party files are not in the repository: `make setup` takes them from
a separate folder and checks their checksums (`installer/third-party.txt`,
which also names each component's license file).
