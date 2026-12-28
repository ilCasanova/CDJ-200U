# Known issues in v1.00

*[Italiano](../it/known-issues.md)*

This page lists what is wrong or limited in v1.00, and what you can do about it. Each item says how it was found:

- **Seen**: it happened on a real player.
- **Seen, later version**: it happened on a test version made after v1.00.
- **Simulated**, **read in the code**, **calculated**: not seen on a real player, where it may be rarer or different.

What is being fixed is in the [roadmap](roadmap.md).

## Read this first: writing to the stick

> [!CAUTION]
> **Use a copy of your stick, and always keep a backup of your music and of your rekordbox library.**

The board writes only one thing to the stick: the list of the tracks you played, in `PIONEER/CDJ200/HISTORY`. After a track that you listened to for at least 30 seconds, it writes when the player has been in pause for about 30 seconds, **or about 30 seconds after you go back to CD mode, even while a CD is playing**.

**A fault found and fixed before v1.00.** If the stick missed an answer at the wrong moment, the board could write back wrong data. **Seen** once, on a test version: the start of the `HISTORY` folder was damaged, and all the tracks were still listed. Now every answer must match its request. If it does not, the board drops the stick and reconnects it instead of trusting the data. The fix was checked in **simulation**, not yet on a real player.

- **Do not pull the stick out in CD mode**: a write may be in progress, and a write cut short can damage any stick. Go back to USB mode and hold EJECT.
- **To prevent the write**: hold EJECT for 1.5 seconds in USB mode, before 30 seconds of pause have passed and before going back to CD. The list is lost and nothing is written.
- If the computer reports errors on the stick, copy what you need, format it and export it again.
- NTFS and HFS+ sticks are read-only for the board, so it never writes there.

## Playing and cues

| Problem | Found | What to do |
|---|---|---|
| **CUE pressed many times in quick succession** on a hot cue while the track plays: short silences (about 0.1 to 0.6 s) or a return to the track slightly off | Seen and simulated | Leave a moment between launches |
| CUE **held** on a hot cue: there can be a short silence (about 0.1 s) about half a second in, with heavy FLAC files | Seen | To jump to that point and stay there, use PLAY/PAUSE |
| CUE tapped for less than about 0.2 s on a hot cue: a fragment of the cue can be heard in the track about 3 s later | Simulated | Hold CUE a little longer |
| CUE **held for more than about 20 s** on a hot cue: the return can be wrong, or the track may not restart | Simulated | Press PLAY/PAUSE, or load the track again |
| PLAY pressed right after CUE on a stopped player can be ignored for up to about 2 s. The original firmware does this too | Simulated | Press PLAY again |
| PLAY pressed **while a track is loading** with AUTO CUE on is ignored. The original firmware does this too | Simulated | Wait until the track is ready |
| Loading with AUTO CUE on: the track can get stuck, or the wrong track can load. Seen on a later test version; still being checked on v1.00 | Seen, later version | Load the track again. If the player does not react, turn it off and on |
| After a **long SEARCH**, above all with the jog wheel, the player can freeze when it resumes. Seen on a later test version; v1.00 has the same fault in simulation | Seen, later version | Turn the player off and on. Use shorter searches, or TRACK SEARCH |
| PLAY/PAUSE may not pause within about 0.3 s of a hot cue, or inside a very short loop | Simulated | Press it again |
| The first launch of a hot cue is slower (about 0.2 to 0.4 s) if the cue is not ready yet: heavy files, high tempo, track just loaded | Simulated | Wait a few seconds after loading |

## Gaps in the audio

| Problem | Found | What to do |
|---|---|---|
| A short gap can occur soon after starting, mostly with heavy files (FLAC 96 kHz/24 bit) and the tempo turned up | Seen | Wait a few seconds on the cue before pressing PLAY |
| One gap at the start after going back to USB mode a second time | Seen | It did not repeat during the track |
| WAV and AIFF at 96 kHz/24 bit are at the limit of what the board can read from a stick. At +16% they do not keep up | Calculated | Convert them to FLAC, or to 44.1 kHz |
| Rarely, `READ ERROR` when moving between FLAC files made with different encoders, with the board just switched on | Simulated | Load the track again, or restart the board |
| Files that are not 44.1 kHz: tiny level error for an instant after a jump. The change between two tracks at different sample rates can cut a few hundredths of a second | Simulated | Usually not audible |

## Safe buffer (stick removed)

| Problem | Found | What to do |
|---|---|---|
| The reserve grows slowly after a jump or a resume, while hot cues are being prepared. If you pull the stick out then, `BUFFER` can start from 1 or 2 seconds | Seen | After a long stretch of play it reaches about 16-17 s |
| If the stick is pulled out while the player is reading it, the board can stop responding: no `BUFFER`, and it does not see the stick again. Same fault in the v1.00 code, seen on a later test version | Seen, later version | Disconnect and reconnect the board's power |

## Formats and names

| Problem | Found | What to do |
|---|---|---|
| **Cyrillic, Greek, Asian and other scripts** appear as `?`. Accented Latin letters lose the accent | Seen | Cyrillic is in progress for v1.01 |
| Very long rekordbox paths (over 159 bytes; Cyrillic letters count double) lose cues and grid, or do not open from the playlist | Read in the code | Use shorter folder and file names |
| **Variable bit rate MP3**: just after loading, duration, SEARCH and hot cues can be slightly off, until the file has been scanned | Seen and simulated | Wait a few seconds, or use constant bit rate or FLAC |
| SEARCH moves in steps of up to about 0.4 s on some FLAC files | Simulated | |
| AIFF files and FAT16, exFAT, NTFS and HFS+ sticks should work, but are still to be tested on a real player. FAT32 is the safe choice | | |

## VINYL

- **Turning the jog backwards inside a loop is silent.** In pause inside a loop it is silent in both directions. Outside loops it works.
- The jog lights do not turn backwards when you turn the jog backwards.
- The jog wheel of the CDJ-200 does not feel touch. The player reacts to *movement*, so resting your hand on the wheel does not stop the music.

## Updating

| Problem | Found | What to do |
|---|---|---|
| After an update **the player may not restart by itself**: the display stays dark | Seen twice | Update a player that has just been switched on and has not played anything. If it stays dark, follow [these steps](install.md#if-something-goes-wrong) |
| If the player reads the update from the stick and you pull the stick out, it restarts with the factory firmware | Simulated | Do not touch the stick. If it happens, install from the CD again |
| `UPDATE OK` may not appear, because the board restarts immediately | Read in the code | Normal: check that USB mode works |

## Never tested on a real player

- **MIDI**, in all its parts.
- **Power from inside the player** (version B in [hardware](hardware.md)).
- **The v1.00 disc for the first install.** The same procedure was used successfully with a disc made from an earlier version.
- **Going back to the original firmware**, step by step.
- AIFF files, 48 and 88.2 kHz files, FAT16, exFAT, NTFS and HFS+: they should work, but are still to be tested. FLAC 96 kHz, WAV 44.1 kHz/16 bit and MP3 are confirmed.

## By design

- A folder or playlist shows up to 99 tracks, like a CD. Larger folders are split in parts; playlists stop at 99.
- The up to 16 cues on a page come from rekordbox. You cannot save cues from the player.
- No M4A/AAC and no OGG.
- The audio always goes out at 44.1 kHz/16 bit, because that is what the player works with.

Found something else? Please open an issue with the template. Say whether the player had just been switched on: it often matters.
