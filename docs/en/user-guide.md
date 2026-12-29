# User guide

*[Italiano](../it/user-guide.md)* · For v1.01

In CD mode the player works as it always has. This guide is about USB mode. Button names are the ones printed on the player.

> [!CAUTION]
> **Use a copy of your stick and keep a backup.** See [known issues](known-issues.md#read-this-first-writing-to-the-stick).

> [!NOTE]
> v1.01 has been tried only in simulation, never on a real player. If you use v1.00, some things on this page are different: each one says so.

## Quick start

1. Insert the stick in the board's USB-A port.
2. Hold **TEXT MODE** for 1 second: `USB MODE`. The search opens by itself.
3. **FOLDER SEARCH** picks the folder or playlist, the **jog wheel** or **TRACK SEARCH** picks the track.
4. **CUE** loads it. With AUTO CUE on it waits for **PLAY/PAUSE**; with AUTO CUE off it starts by itself.
5. Hold **TEXT MODE** for 1 second again to go back to the CD: `CD MODE`.

## All the buttons in USB mode

![Controls of the CDJ-200](../img/cdj200-top-labels-en.svg)

| Button | Short press | Long press |
|---|---|---|
| **TEXT MODE** | Next text page: title, artist, key and BPM, beat grid | 1 s: CD / USB |
| **TIME MODE** | Elapsed, remaining, hot cue page, memory cue page | In CD mode, 1 s: MIDI mode on / off (experimental) |
| **HOLD/RESET** | Opens and closes the track search, if JET, ZIP and WAH are off. With an effect on, it works on the effect | |
| **FOLDER SEARCH** | Previous / next folder or playlist | |
| **TRACK SEARCH** | Previous / next track. In the search: moves the choice | |
| **SEARCH** | Fast search with audible snippets. On a cue page: selects the cue | After 4 s: jumps three times as long |
| **CUE** | As on CD. In the search: loads. On a cue page: launches the cue | In the search, while a track plays: 1.5 s to load |
| **PLAY/PAUSE** | As on CD. On a cue page: jumps to the cue and keeps playing | |
| **Jog wheel** | Pitch bend; frame search in pause; moves the choice in the search and on cue pages; the platter in VINYL | |
| **MASTER TEMPO** | Master Tempo on / off | 1.5 s: VINYL on / off |
| **TEMPO range** | ±6, ±10, ±16 % | |
| **AUTO CUE** | Auto Cue on / off | 1.5 s: jog lights fixed / rotating |
| **EJECT** | Nothing | 1.5 s: releases the stick (`USB OUT`) |
| **IN/REALTIME CUE, OUT, BEAT LOOP** | As on CD | |
| **RELOOP/EXIT** | As on CD | About 10 s: [versions screen](#versions-screen) |
| **JET, ZIP, WAH** | Effects, as on CD | 2 s: credits |

Long presses of TEXT MODE, RELOOP/EXIT, JET, ZIP and WAH work in CD mode too. The one of TIME MODE works only in CD mode.

## Entering and leaving USB mode

![Entering and leaving USB mode](../img/steps-usb-mode-en.svg)

- Hold **TEXT MODE** for 1 second. The change happens while you are still holding.
- If a CD was playing, it is paused first.
- Without a stick, the display shows `NO USB`. Insert it and it is read.
- Going back to the CD takes about a second. The disc is read again and stops on the cue point. If there is no disc, `NO DISC`.
- VINYL is turned off when you leave USB mode.
- When you enter USB mode again, you load the track again.
- MIDI mode is turned off when you enter USB mode.

## Choosing a track

![Choosing a track](../img/steps-select-track-en.svg)

The search opens by itself when you enter USB mode. After that, **HOLD/RESET** (with the effects off) or **FOLDER SEARCH** opens it.

| To | Use |
|---|---|
| Change folder or playlist | FOLDER SEARCH |
| Move between tracks | Jog wheel (slowly: one at a time; quickly: faster) or TRACK SEARCH |
| Load | CUE |
| Load while another track is playing | Hold CUE for 1.5 s. A short press is ignored, so you cannot stop the music by accident |
| Start the track as soon as it is ready, with AUTO CUE on | PLAY/PAUSE while it loads. In v1.00 you have to wait until it is ready |
| Close without loading | HOLD/RESET, or wait 10 s if a track is already loaded |

**Folders.** Each folder that contains music becomes a "disc" with up to 99 tracks, in alphabetical order. Larger folders are split: `NAME`, `NAME (2)`, `NAME (3)`. The top level of the stick is called `ROOT`.

**rekordbox playlists.** If the stick was exported from rekordbox, the last item in the folder list is `REKORDBOX`. Load it to see the playlists. `USB FOLDERS` takes you back to the folders. A playlist shows its first 99 tracks.

**With AUTO CUE off**, a track that you load starts by itself. If you pick another track of the same folder or playlist while the player is in pause, it stays in pause.

**Titles** come from rekordbox, or from the tags in the file, or from the file name. Long ones scroll. Accented Latin letters appear without the accent. Cyrillic letters appear as capitals, from v1.01. Other alphabets appear as `?`.

## Display pages

**TEXT MODE** goes through:

1. **Title**
2. **Artist** (`NO ARTIST` if missing)
3. **Key and BPM** (`NO KEY/BPM` if missing)
4. **Beat grid**: four beats, as eight blocks that move with the music. `L` means a loop is on, `C` that you are on the cue point

**TIME MODE** goes through: elapsed time, remaining time, hot cues, memory cues, and back. The cue pages appear only if the track has them in rekordbox.

## Hot cues and memory cues

![Hot cues](../img/steps-hot-cue-en.svg)

You prepare them in rekordbox and export the stick. The player shows up to 8 hot cues (`A` to `H`) and up to 16 points on a page. You cannot save new ones from the player.

1. Press **TIME MODE** until the hot cue or memory cue page appears.
2. Choose a point with **SEARCH** or the **jog wheel**. The selected one flashes.
3. Launch it:

| Player is | CUE | PLAY/PAUSE |
|---|---|---|
| **Playing** | Plays from the cue while you hold it. On release, the track goes on from where it was | Jumps to the cue and keeps playing from there |
| **Paused** | Loads the cue and stops on it, silently. The page closes | Jumps to the cue and plays |

A cue saved with a loop starts its loop.

The first six cues of the page are kept ready in the player's memory, so they start at once. Just after loading, or with very heavy files, the first launch can be a little slower. In v1.00, leave a moment between one launch and the next: v1.01 corrects the silences that could follow, but this has not been confirmed on a real player yet.

## Cue, loops and Auto Cue

They work as on CD, because the original firmware is doing the work: CUE, IN/REALTIME CUE, OUT, RELOOP/EXIT, BEAT LOOP and AUTO CUE.

If the track is in rekordbox, its BPM is used instead of the one measured by the player.

## SEARCH

Hold **SEARCH** to move through the track while you hear short snippets. After 4 seconds the jumps become three times as long. Release and the music resumes from there. In v1.00, avoid very long searches, because the player can freeze. v1.01 corrects this in simulation: see [known issues](known-issues.md).

## Tempo and Master Tempo

Tempo, pitch bend and Master Tempo are made by the player's own sound processor, exactly as with a CD.

## VINYL

![Vinyl mode](../img/steps-vinyl-en.svg)

Hold **MASTER TEMPO** for 1.5 seconds: `VINYL ON` or `VINYL OFF`. USB mode only.

- **PLAY/PAUSE** brakes and starts like a turntable.
- **Jog forward** while playing: the track speeds up. It never slows below normal speed.
- **Jog backward** while playing: the track plays in reverse.
- **Jog while stopped**: scratch, in both directions, up to four times normal speed.
- **CUE** after moving the jog in pause sets the cue point where you are.

The jog wheel does not feel touch, only movement.

Inside a loop, playing backwards works in loops up to about 10 seconds. In pause inside a loop the jog is silent. In v1.00 there is no sound backwards in any loop.

## Lights

**Jog wheel.** Hold AUTO CUE for 1.5 seconds: `JOG FIXED` keeps all the lights on, `JOG ROTATE` is the classic rotation. Your AUTO CUE setting does not change. With fixed lights, the ring flashes near the end of the track (at 30 and 15 seconds). When the lights rotate and you play backwards in VINYL, they turn backwards too, from v1.01.

**Board.**

| Light | Meaning |
|---|---|
| Off | CD mode |
| Blue | Stick ready |
| Blue, flashing | Reading the stick or loading |
| Red | No stick, or stick error |
| Red, slowly fading | Stick removed: playing from memory |

## If the stick is pulled out

![Removing the stick safely](../img/steps-eject-usb-en.svg)

The music goes on from the player's memory. The display flashes `BUFFER` with the seconds left.

- **Put the same stick back** and it carries on by itself.
- **Memory finished**: `NO USB`. When the same stick comes back, the track restarts from there.
- **In pause**, the memory is kept.
- **A different stick** starts from the search.

The reserve fills up while you play. After a long stretch it is about 16-17 seconds. Just after loading, after a jump or after a cue launch it can be as low as 1 or 2 seconds. With AUTO CUE on, it also fills while the track waits on the cue.

It is a safety net, not a way to change sticks. To remove a stick, stay in USB mode and hold **EJECT** for 1.5 seconds. The display shows `USB OUT` while the stick is being released. Pull it out when `NO USB` appears and the light on the board is red.

## Play history

Tracks you listen to for at least 30 seconds are written to the stick, in `PIONEER/CDJ200/HISTORY`, as `.m3u8` lists. The writing happens after about 30 seconds in pause in USB mode, **or about 30 seconds after you go back to CD mode, even while a CD is playing**. So do not pull the stick out in CD mode: go back to USB mode and hold EJECT. If you turn off, eject or load another folder or playlist before the writing, the list is lost.

NTFS and HFS+ sticks are read-only, so they have no history.

## MIDI (experimental, not yet tested on hardware)

Connect the board's USB-C port to the computer: it appears as `CDJ-200 MIDI`, without drivers. **In CD mode**, hold **TIME MODE** for 1 second. The display shows `MIDI MODE` until you hold TIME MODE again. In USB mode there is no MIDI.

While it is on, buttons and jog wheel **go only to the computer** and the player does not react. Two things still work: TIME MODE held turns MIDI off, and TEXT MODE held goes to USB mode. A CD that is playing goes on. Notes sent by the computer do nothing.

In v1.00 it is different: the display shows `MIDI ON` or `MIDI OFF`, it works in USB mode too, the player keeps responding to its own buttons, and a note received from the computer presses the matching button.

| Control | Message, channel 1 |
|---|---|
| PLAY/PAUSE, CUE | Notes 11, 12 |
| TRACK SEARCH back, forward | Notes 13, 14 |
| SEARCH back, forward | Notes 15, 16 |
| FOLDER SEARCH back, forward | Notes 17, 18 |
| IN, OUT, RELOOP, BEAT LOOP | Notes 19, 20, 21, 22 |
| JET, ZIP, WAH, HOLD | Notes 23, 24, 25, 26 |
| AUTO CUE, TIME MODE, TEXT MODE | Notes 27, 28, 29 |
| MASTER TEMPO, TEMPO range, EJECT | Notes 30, 31, 32 |
| Jog wheel | CC 16, relative: 64 is still, above is forward, below is backward |
| TEMPO range chosen | Program Change 0 (±6), 1 (±10), 2 (±16) |

The tempo slider is not sent. If the board is powered from inside the player, read the USB-C warning in [hardware](hardware.md) before connecting a computer.

## Audio formats

| Format | Extension | Notes |
|---|---|---|
| FLAC | `.flac` | Confirmed on the player at 96 kHz |
| WAV | `.wav` | Confirmed at 44.1 kHz/16 bit. 96 kHz/24 bit is at the limit |
| AIFF | `.aif`, `.aiff` | Should work, still to be tested on a real player. 96 kHz/24 bit is at the limit |
| MP3 | `.mp3` | Confirmed. Constant bit rate is best: with variable bit rate, just after loading, a hot cue may have to wait until the file has been scanned |

- Files at 44.1 kHz/16 bit reach the player unchanged. The others are converted to 44.1 kHz/16 bit.
- Mono plays on both channels. With more than two channels, the first two are used.
- "Confirmed" is about v1.00 and earlier versions: v1.01 is still to be tried on a real player.
- 48 and 88.2 kHz should work, but are still to be tested on the player. Do not rely on anything above 96 kHz.
- WAV and AIFF at 96 kHz/24 bit need more data than the stick connection can give at +16%. The same can happen with a FLAC that compresses very little.
- M4A/AAC and OGG are not supported.
- A file that cannot be read plays as 4 seconds of silence.

## Sticks and file systems

| File system | Read | History | Notes |
|---|---|---|---|
| FAT16, FAT32 | Yes | Yes | **Recommended: FAT32.** FAT16 should work, still to be tested |
| exFAT | Yes | Yes | Should work, still to be tested |
| NTFS | Yes | No | Should work, still to be tested. Compressed or encrypted files cannot be read |
| HFS+ | Yes | No | Should work, still to be tested |
| APFS, ext4 | No | | |

Limits: up to 1024 folders, 8 levels deep, 99 tracks for each disc or playlist; up to 255 playlists and 4096 tracks from rekordbox.

## Versions screen

With the TEMPO slider near zero, hold **RELOOP/EXIT** for about 10 seconds. It works in CD mode and in USB mode, but not in MIDI mode.

- The display shows the version of the player's patch. With v1.01 it is `CDJpatch Ver 2.44`, and it scrolls.
- **HOLD/RESET** shows the version of the board: `RP Ver 2.66`.
- **RELOOP/EXIT** closes it.

It is one of Pioneer's service screens, and v1.00 shows Pioneer's numbers there. With the slider beyond about half of its travel, other service screens of the player open, so keep it near zero. This has never been tried on a real player.

## Messages on the display

| Message | Meaning |
|---|---|
| `USB MODE` / `CD MODE` | Change of mode |
| `NO USB` | No stick |
| `USB ERROR` | The stick is there but cannot be read, or has no supported music |
| `USB OUT` | The stick is being released: wait for `NO USB` |
| `LOADING` | Loading |
| `READ ERROR` | The track could not be read. Load it again |
| `BUFFER` + number | Stick removed: seconds left |
| `REKORDBOX` / `USB FOLDERS` | Go to playlists / go to folders |
| `NO ARTIST`, `NO KEY/BPM` | Not available for this track |
| `VINYL ON` / `VINYL OFF` | VINYL mode |
| `JOG FIXED` / `JOG ROTATE` | Jog wheel lights |
| `MIDI MODE` | The controls go to the computer. In v1.00: `MIDI ON` / `MIDI OFF` |
| `CDJpatch Ver`, `RP Ver` | [Versions screen](#versions-screen) |
| `DOWNLOAD`, `COMPLETE`, `ERROR` | Install from CD: see [installation](install.md#3-install-from-cd-first-time-only) |
| `PLAY=START`, `UPDATING`... | Update: see [installation](install.md#later-updates-over-usb) |
