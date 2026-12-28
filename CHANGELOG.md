# Changelog

*[Italiano](CHANGELOG.it.md)*

Each release has two parts that go together: the firmware of the RP2350 board and the firmware of the player.

## v1.01, in progress

Not released yet. Details in the [roadmap](docs/en/roadmap.md).

- Fixes for loading with AUTO CUE, CUE pressed many times in a row, and the freeze after a long SEARCH
- Cyrillic characters on the display
- VINYL backwards inside loops, exact positions for variable bit rate MP3, a MIDI mode reserved for the computer, a versions screen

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
