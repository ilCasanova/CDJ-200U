# Roadmap

*[Italiano](../it/roadmap.md)*

What is still to be confirmed, and what may come later. No dates and no promises: something is finished when it works on a real player.

## To be confirmed on a real player

[v1.01](../../CHANGELOG.md) is out, but it has been tried **only in simulation**. My player will be the first test, unless yours is faster. These are the things to check, starting from the most important.

**Faults seen on my player with a test version, corrected in v1.01**

- Loading with AUTO CUE on: the right track, always, and never stuck
- CUE pressed many times in a row on a hot cue: no silences, and an exact return to the track
- No freeze after a long SEARCH, with the buttons or with the jog wheel

**Faults seen earlier, corrected in v1.01**

- The board recovers if the stick is pulled out while it is being read
- The player restarts by itself after an update, even if it has played before
- No short silence while CUE is held on a hot cue
- Writing to the stick. This fix is in v1.00 too

**New functions**

- Cyrillic letters: are they easy to read on the real display?
- VINYL backwards inside loops, and jog lights that turn backwards
- PLAY remembered while a track loads
- Exact duration and positions for variable bit rate MP3
- MIDI mode with a real computer
- The versions screen

**Installing**

- The disc for the first install, made with the files of a release
- The update from v1.00 to v1.01
- The way back to the original firmware, step by step

The simulation cannot hear the audio and has no real stick, so playing itself has to be tried again too: a cold start with no CD inside, long listening, tempo at +16%, switching between CD and USB.

The limits that remain are in [known issues](known-issues.md).

## Later, ideas

None of these has been started, unless it says so.

- **Linking players**: up to four CDJ-200U sharing one stick. It has to be checked whether the connection is fast enough.
- **CDJ-800MK2.** The same approach and hardware should apply to it: [what is known so far](how-it-works.md#other-players-the-cdj-800mk2). Its firmware has been studied, but there is no patch.
- **Waveform on the display.** An early version exists but is turned off. The display is very small.
- **A finished case.** The 3D models are a work in progress.
- **Power from inside the player**, measured and tested on hardware: today it is only on paper.
- **A real test of every file system and format**, on several sticks.

## How you can help

- Try it, and [tell me how it went](https://github.com/ilCasanova/CDJ-200U/issues), even if everything worked. Say which version you used.
- Test what I have not: everything in the list above, MIDI, exFAT, NTFS, HFS+, 48 and 88.2 kHz files.
- Share your own case or mounting solution.
