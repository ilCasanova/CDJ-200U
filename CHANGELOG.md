# Changelog

*[Italiano](CHANGELOG.it.md)*

Each release has two parts that go together: the firmware of the RP2350 board and the firmware of the player.

## v1.01, 29 December 2026

Board 2.66t135, player patch 244. Still based on Pioneer firmware 1.40.

> [!WARNING]
> **This version has never been on a real player.** Everything below has been checked only in simulation. v1.00 can still be downloaded, and you can choose it in the menu of the Patcher. What has to be confirmed is in the [roadmap](docs/en/roadmap.md#to-be-confirmed-on-a-real-player).

**New**

- Cyrillic letters in titles, artists, folders and playlists
- VINYL: reverse and a gradual brake inside loops too. The jog lights turn backwards when the music does
- MIDI mode reserved for the computer: only in CD mode, with `MIDI MODE` fixed on the display. The player no longer responds to its own buttons while it is on. Notes sent by the computer no longer press buttons
- A screen with the versions of the player and of the board: hold RELOOP/EXIT for about 10 seconds
- PLAY pressed while a track is loading with AUTO CUE on is remembered: the track starts as soon as it is ready
- Variable bit rate MP3: hot cues start from the exact point, and the duration is corrected once the file has been scanned
- rekordbox playlists with very long file paths now open

**Fixed**

- Loading with AUTO CUE on: no more stuck or wrong tracks. *The fault was seen on a real player with a test version*
- Hot cue launched many times in a row with CUE: no more long silences, and the return to the track is exact. *The fault was seen on a real player*
- Freeze after a long SEARCH. *The fault was seen on a real player with a test version*
- CUE held on a hot cue: no short silence after half a second. *The fault was seen on a real player*. Correct return up to about 24 seconds
- Very short presses of CUE, and quick changes from one hot cue to another: the track goes on from the right point
- PLAY right after CUE on a stopped player, and PLAY/PAUSE close to a hot cue or in a very short loop, are no longer ignored
- The old loop of a hot cue no longer comes back after a pause. TRACK SEARCH works while CUE is held. A button still held when the cue page closes by itself no longer pauses or moves the track
- A disturbance of about 3 thousandths of a second, heard only when going back over the point where a hot cue was released
- The board no longer stops responding if the stick is pulled out while it is being read. *The fault was seen on a real player with a test version*
- After an update the player restarts by itself, even if it has played before. *The fault was seen on a real player*
- If the stick is pulled out during an update that reads from it, the update starts again from the copy inside the board
- `READ ERROR` between FLAC files made with different encoders, a wrong level just after a jump and a small cut between tracks with different sample rates
- Shorter SEARCH steps on FLAC files, slightly faster link between board and player, and a reserve that starts to grow earlier

**Still limited**

- A tap on TRACK SEARCH within about 0.4 seconds of holding CUE on a hot cue is lost
- With CUE held for more than about 24 seconds on a hot cue, the exact return to the track is not guaranteed
- If many pieces of audio in a row are lost on the line while the reserve is almost empty, the music stops for about 0.1 seconds
- With a reserve that is almost empty, CUE pressed many times can still stop the track for 0.1 to 0.4 seconds when you let go
- VINYL: backwards sound inside loops up to about 10 seconds. In pause inside a loop the jog is still silent
- In long variable bit rate MP3 files that have just been loaded, a hot cue waits for the scan

**Patcher**

- One page for all versions, `CDJ-200U_Patcher.html`: with a connection it finds the new ones by itself, and it still works offline

**Emulator**

- About five times faster on Windows, and long tests no longer crash
- More faithful: reading the processor status from outside no longer disturbs the firmware. Notes for writing tests in its [README](emulator/README.md)

**Read before use**: play from a copy of your stick. All the limits, and the faults of v1.00, are in [known issues](docs/en/known-issues.md).

## v1.00, 24-28 December 2026

First public version, based on Pioneer firmware 1.40. Board 2.66t125b, player patch 235.

**Main functions**

- Play from a USB stick with the CD still working, and switching without turning off
- FLAC, WAV, AIFF and MP3; FAT16, FAT32, exFAT, NTFS and HFS+ ([what has been tested on a real player](docs/en/user-guide.md#audio-formats))
- rekordbox: playlists, hot cues, memory cues, saved loops, beat grid, key and BPM
- Original tempo, Master Tempo, loops and effects on USB tracks
- VINYL mode with brake, scratch and reverse
- Music that goes on if the stick is pulled out, and resumes when it comes back
- Updates over USB, with a CD only for the first install
- MIDI over USB-C, experimental and not tested on hardware

- Checked writes to the stick: a fault of the test versions that could damage files is fixed. Tried in simulation only

**Read before use**: play from a copy of your stick. All the limits are in [known issues](docs/en/known-issues.md).

## Before publication

The versions before v1.00 were never public. These were the milestones.

**The first contact (until 15 December).** The board and the player talk: buttons, texts, lights. The first update of the player through the board. The serial port is brought to the speed needed for CD audio.

**The virtual disc (16-19 December).** The decision to make the player believe there is a CD inside. The first sound, first as noise and then as music. The first usable version.

**The hunt for the gaps (19-21 December).** Many different causes, removed one at a time. A first attempt at compression is abandoned because it slows the player down. The second one, lossless, works: tempo and Master Tempo go back to the player's own processor. SEARCH with snippets.

**CD and USB together (21 December).** Switching between the two without a restart, with the CD coming back in order.

**Safe buffer, beat grid and hot cues (22 December).** The music goes on without the stick. Six hot cues are kept ready in memory. A gap that appeared only on a player just switched on is found and fixed.

**VINYL (21-23 December).** Brake, start, scratch in both directions, reverse. CUE on hot cues works like the temporary cue, and then the track goes on from where it was.
