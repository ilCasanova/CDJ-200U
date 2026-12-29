# Known issues in v1.01

*[Italiano](../it/known-issues.md)*

> [!WARNING]
> **v1.01 has never been on a real player.** Everything new in it, functions and fixes, has been checked only in simulation. The simulation runs the player's firmware on a computer: it plays no sound, and it has no real stick, jog wheel or serial line. What is still to be confirmed is in the [roadmap](roadmap.md#to-be-confirmed-on-a-real-player).
>
> **v1.00 can still be downloaded**, and you can choose it in the menu of the Patcher. It is the version I used on my player, plus one last fix. Its exact files have not been on a real player yet either. Its faults are [at the bottom of this page](#if-you-use-v100).

This page lists what is wrong or limited in v1.01, and what you can do about it. Each item says how it was found:

- **Seen**: it happened on a real player, with v1.00 or with a test version.
- **Simulated**, **read in the code**, **calculated**: not seen on a real player, where it may be rarer or different.

On 26 December a test version halfway between v1.00 and v1.01 ran on my player. Playing from a cold start, normal searches and the reserve of a track waiting on its cue were fine. It also showed three faults: loading with AUTO CUE, a long silence after many CUE presses, and a freeze after a long SEARCH. v1.01 corrects all three, so far only in simulation.

## Read this first: writing to the stick

> [!CAUTION]
> **Use a copy of your stick, and always keep a backup of your music and of your rekordbox library.**

The board writes only one thing to the stick: the list of the tracks you played, in `PIONEER/CDJ200/HISTORY`. After a track that you listened to for at least 30 seconds, it writes when the player has been in pause for about 30 seconds, **or about 30 seconds after you go back to CD mode, even while a CD is playing**.

**A fault found and fixed before v1.00.** If the stick missed an answer at the wrong moment, the board could write back wrong data. **Seen** once, on a test version: the start of the `HISTORY` folder was damaged, and all the tracks were still listed. Now every answer must match its request. If it does not, the board drops the stick and reconnects it instead of trusting the data. The fix is in v1.00 and in v1.01. It was checked in **simulation** and is not confirmed on a real player yet.

- **Do not pull the stick out in CD mode**: a write may be in progress, and a write cut short can damage any stick. Go back to USB mode and hold EJECT.
- **To prevent the write**: hold EJECT for 1.5 seconds in USB mode, before 30 seconds of pause have passed and before going back to CD. The list is lost and nothing is written.
- If the computer reports errors on the stick, copy what you need, format it and export it again.
- NTFS and HFS+ sticks are read-only for the board, so it never writes there.

## Playing and cues

| Problem | Found | What to do |
|---|---|---|
| CUE pressed many times in a row on a hot cue with the reserve almost empty: when you let go, the track can stop for about 0.1 to 0.4 s, and up to 0.1 s of it can be heard twice | Simulated | Let the track play for a few seconds after loading |
| CUE **held for more than about 24 s** on a hot cue: the exact return to the track has been checked only up to there | Simulated | To stay on that point, use PLAY/PAUSE |
| **TRACK SEARCH tapped just after CUE**: if you hold CUE on a hot cue and tap TRACK SEARCH within about 0.4 s, the tap is lost | Simulated | Press it again, or hold it a little longer |
| The first launch of a hot cue is slower (about 0.2 to 0.4 s) if the cue is not ready yet: heavy files, high tempo, track just loaded | Simulated | Wait a few seconds after loading |
| PLAY/PAUSE pressed within about 0.2 s of a hot cue: the player pauses, but there can be up to 0.1 s of silence when it starts again | Simulated | Usually not a problem |
| **In CD mode**, PLAY pressed while a track is loading with AUTO CUE on, or right after CUE, can be ignored. It is the original behaviour and it was not touched. In USB mode PLAY is remembered | Simulated | Press PLAY again |

## Gaps in the audio

| Problem | Found | What to do |
|---|---|---|
| A short gap can occur soon after starting, mostly with heavy files (FLAC 96 kHz/24 bit) and the tempo turned up. v1.01 sends the audio a little faster, and in simulation the gap is gone | Seen, earlier version | Until it is confirmed, wait a few seconds on the cue before pressing PLAY |
| One gap at the start after going back to USB mode a second time. Not known if v1.01 still has it | Seen, earlier version | It did not repeat during the track |
| WAV and AIFF at 96 kHz/24 bit are at the limit of what the board can read from a stick. At +16% they do not keep up. The same can happen with a FLAC that compresses very little, or with a very slow stick. Then many CUE presses in a row can leave silences too | Calculated and simulated | Convert them to FLAC, or to 44.1 kHz. Use a faster stick |
| If about nine or more pieces of audio in a row are lost between the board and the player, while the reserve is under about 0.3 s, the music stops for about 0.1 s | Simulated | Check the cable if you hear it often |
| If the stick sends nothing for several seconds while you hold CUE, there is silence until it answers | Simulated | Try another stick |

## Safe buffer (stick removed)

| Problem | Found | What to do |
|---|---|---|
| The reserve is short after a load, a jump or a resume, and after every CUE on a hot cue. If you pull the stick out then, `BUFFER` can start from 1 or 2 seconds | Seen and simulated | After a long stretch of play it reaches about 16-17 s. With AUTO CUE on it also fills while the track waits on the cue |

## Formats and names

| Problem | Found | What to do |
|---|---|---|
| **Cyrillic letters have never been seen on the real display.** Some may be hard to read, for example Ш, Щ, Й and Ы. Є, Ґ and Ў appear as E, Г and У | Simulated | Tell me how they look |
| Old tags that do not say which alphabet they use are guessed. A few can come out wrong, above all very short ones. The KOI8-R and CP866 encodings are not recognised | Simulated | Save the tags again as Unicode |
| Greek, Asian and other scripts appear as `?`. Accented Latin letters lose the accent | Seen | |
| A file name longer than 127 Cyrillic letters cannot be read | Read in the code | Use a shorter name |
| **Variable bit rate MP3**, long and just loaded: a hot cue waits until the board has scanned the file up to that point. If the track is playing, it goes on until then. If the player is stopped, it stays silent. With tracks over five minutes it can take 5 to 20 s. SEARCH can still land slightly off during that time | Simulated | Wait a few seconds, or use constant bit rate or FLAC |
| AIFF files and FAT16, exFAT, NTFS and HFS+ sticks should work, but are still to be tested on a real player. FAT32 is the safe choice | | |

## VINYL

- **Turning the jog backwards inside a loop** now has sound, in simulation, for loops up to about 10 seconds. In longer loops the sound stops when you reach the loop start. Over 15 seconds it is silent backwards.
- **In pause inside a loop** the jog is silent in both directions.
- The jog wheel of the CDJ-200 does not feel touch. The player reacts to *movement*, so resting your hand on the wheel does not stop the music.

## Updating

| Problem | Found | What to do |
|---|---|---|
| After an update **the player may not restart by itself**: the display stays dark. v1.01 corrects the cause that was found, in simulation | Seen twice, earlier versions | Until it is confirmed, update a player that has just been switched on and has not played anything. If it stays dark, follow [these steps](install.md#if-something-goes-wrong) |
| `UPDATE OK` may not appear, because the board restarts immediately | Read in the code | Normal: check that USB mode works |

## Never tested on a real player

- **All of v1.01**: the board file, the disc for the first install and the update from v1.00.
- **The exact files of v1.00**: the version just before was used on my player. They add the fix for writing to the stick.
- **MIDI**, in all its parts, and the **versions screen**.
- **Power from inside the player** (version B in [hardware](hardware.md)).
- **Going back to the original firmware**, step by step.
- AIFF files, 48 and 88.2 kHz files, FAT16, exFAT, NTFS and HFS+: they should work, but are still to be tested. FLAC 96 kHz, WAV 44.1 kHz/16 bit and MP3 are confirmed with earlier versions.

The first install from CD was done successfully with a disc made from an earlier version.

## By design

- A folder or playlist shows up to 99 tracks, like a CD. Larger folders are split in parts; playlists stop at 99.
- The up to 16 cues on a page come from rekordbox. You cannot save cues from the player.
- No M4A/AAC and no OGG.
- The audio always goes out at 44.1 kHz/16 bit, because that is what the player works with.
- MIDI works only in CD mode, and the tempo slider is not sent.

## If you use v1.00

v1.00 has the limits above, unless they are about something new, and also the faults in this table. v1.01 corrects them, **so far only in simulation**. If you see one of them in v1.01 too, please tell me.

"Seen, later version" means that it happened on a test version made after v1.00.

| Problem in v1.00 | Found | What to do |
|---|---|---|
| **CUE pressed many times in quick succession** on a hot cue while the track plays: short silences (about 0.1 to 0.6 s) or a return to the track slightly off. On a later test version the silence lasted 10 s or more | Seen and simulated | Leave a moment between launches |
| CUE **held** on a hot cue: there can be a short silence (about 0.1 s) about half a second in, with heavy FLAC files | Seen | To jump to that point and stay there, use PLAY/PAUSE |
| CUE tapped for less than about 0.2 s on a hot cue: a fragment of the cue can be heard in the track about 3 s later | Simulated | Hold CUE a little longer |
| CUE **held for more than about 20 s** on a hot cue: the return can be wrong, or the track may not restart | Simulated | Press PLAY/PAUSE, or load the track again |
| PLAY pressed right after CUE on a stopped player can be ignored for up to about 2 s | Simulated | Press PLAY again |
| PLAY pressed **while a track is loading** with AUTO CUE on is ignored | Simulated | Wait until the track is ready |
| Loading with AUTO CUE on: the track can get stuck, or the wrong track can load | Seen, later version | Load the track again. If the player does not react, turn it off and on |
| After a **long SEARCH**, above all with the jog wheel, the player can freeze when it resumes. v1.00 has the same fault in simulation | Seen, later version | Turn the player off and on. Use shorter searches, or TRACK SEARCH |
| PLAY/PAUSE may not pause within about 0.3 s of a hot cue, or inside a very short loop | Simulated | Press it again |
| After a pause inside the loop of a hot cue, the old loop can come back when you set a new cue point or press EXIT | Simulated | Load the track again |
| Rarely, `READ ERROR` when moving between FLAC files made with different encoders, with the board just switched on | Simulated | Load the track again, or restart the board |
| Files that are not 44.1 kHz: tiny level error for an instant after a jump. The change between two tracks at different sample rates can cut a few hundredths of a second | Simulated | Usually not audible |
| If the stick is pulled out while the player is reading it, the board can stop responding: no `BUFFER`, and it does not see the stick again. Same fault in the v1.00 code | Seen, later version | Disconnect and reconnect the board's power |
| **Cyrillic** appears as `?` | Seen | |
| Very long rekordbox paths (over 159 bytes; Cyrillic letters count double) lose cues and grid, or do not open from the playlist | Read in the code | Use shorter folder and file names |
| **Variable bit rate MP3**: just after loading, duration, SEARCH and hot cues can be slightly off, until the file has been scanned | Seen and simulated | Wait a few seconds, or use constant bit rate or FLAC |
| SEARCH moves in steps of up to about 0.4 s on some FLAC files | Simulated | |
| VINYL: turning the jog backwards inside a loop is silent, and the jog lights do not turn backwards | Seen | |
| If the player reads the update from the stick and you pull the stick out, it restarts with the factory firmware | Simulated | Do not touch the stick. If it happens, install from the CD again |

Found something else? Please open an issue with the template. Say which version you use and whether the player had just been switched on: it often matters.
