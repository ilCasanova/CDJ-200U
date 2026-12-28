# Roadmap

*[Italiano](../it/roadmap.md)*

What is being worked on, and what may come later. No dates and no promises: something is finished when it works on a real player.

## v1.01, in progress

**Being worked on now**

- **Loading with AUTO CUE on**: no more stuck or wrong tracks. PLAY pressed during loading is remembered.
- **CUE pressed many times in a row** on a hot cue: no silences, and an exact return to the track. A few extreme cases are still open.
- **Freeze after a long SEARCH.**
- **Cyrillic characters** in titles, artists and folders. It is ready in simulation; the letters have never been seen on the real display.

**Already written, to be confirmed on the player**

- The board notices if its USB part stops responding when a stick is pulled out, and recovers.
- The player restarts by itself after an update, even if it has played before.
- VINYL backwards inside loops, and jog lights that turn backwards.
- CUE held for a long time, very short presses, PLAY right after CUE.
- Exact duration and positions for variable bit rate MP3.
- A MIDI mode reserved for the computer: only in CD mode, with the player no longer responding to its own buttons.
- A screen with the versions of the board and the player.
- More reserve sooner, with the track waiting on the cue.

These changes have been checked in simulation. Some have already run on my player, where they showed the three faults at the top of this list.

## Later, ideas

None of these has been started, unless it says so.

- **Linking players**: up to four CDJ-200U sharing one stick. It has to be checked whether the connection is fast enough.
- **CDJ-800MK2.** The same approach and hardware should apply to it: [what is known so far](how-it-works.md#other-players-the-cdj-800mk2). Its firmware has been studied, but there is no patch.
- **Waveform on the display.** An early version exists but is turned off. The display is very small.
- **A finished case.** The 3D models are a work in progress.
- **Power from inside the player**, measured and tested on hardware: today it is only on paper.
- **A real test of every file system and format**, on several sticks.

## How you can help

- Try it, and [tell me how it went](https://github.com/ilCasanova/CDJ-200U/issues), even if everything worked.
- Test what I have not: MIDI, exFAT, NTFS, HFS+, 48 and 88.2 kHz files.
- Share your own case or mounting solution.
