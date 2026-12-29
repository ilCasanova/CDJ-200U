# How it works

*[Italiano](../it/how-it-works.md)*

![Block diagram](../img/block-diagram-en.svg)

The idea in one sentence: **the player keeps thinking it is reading a CD**. Pioneer's firmware stays in charge of play, pause, cue, loops, tempo and display. What changes is where the audio comes from.

## The RP2350 side

The board has two cores with separate jobs.

- **Core 1** talks to the stick: USB host, file systems, rekordbox library, FLAC/MP3/WAV/AIFF decoding.
- **Core 0** talks to the player. It builds a *virtual disc* with a table of contents and 1/75 s sectors, exactly like an audio CD, then compresses each sector and sends it.

From v1.01, core 0 also keeps an eye on core 1. If the stick is pulled out at a bad moment and core 1 stops, core 0 starts it again.

## The link

The two sides talk through CN106, a serial port that was already inside the player. In USB mode it runs at 1.8432 Mbaud, with DMA on both sides.

That is only just enough. Uncompressed, the line carries about 78 sectors per second. Normal playback needs 75, but at +16% you need 87. So the board compresses the audio **without loss** and the player unpacks it. The player also grants *credit*, telling the board how much it can receive, so nothing is ever overwritten.

From v1.01 the board prepares a sector while the previous one is still leaving, so the line has fewer pauses. And while you hold CUE on a hot cue, it keeps sending the track you will go back to, and looks for the rest of the cue as late as it can.

## The player side

The patch adds code to the original firmware and hooks into it at a small number of points:

- **Virtual drive.** Requests that would go to the laser and the motors get the answers a real disc would give.
- **Audio.** Incoming sectors go into the same memory ring the CD fills. It holds many seconds of music, which is what makes the safe buffer possible.
- **Keys, jog and display.** The board sees what you press and can write on the original display.
- **Extra functions** the player never had: hot cues, vinyl mode, beat grid, Cyrillic letters, updates from USB.

From the ring onwards the path is the original one: Pioneer's DSP does tempo, Master Tempo and the effects, then the audio goes to the original converter and outputs.

In CD mode the hooks step aside and the original code runs. The exception is MIDI mode: the patch then hides buttons, jog wheel and slider from the original code, as long as the board keeps asking for it.

## What is touched and what is not

| | Status |
|---|---|
| CD mechanism, servo, audio converter, output stage | Untouched |
| Factory firmware in flash bank 0 | Untouched: the update is written only in bank 1 |
| Player settings | Untouched |
| Main firmware (update bank) | Original 1.40 with the patch added |
| DSP program | Original, with a small addition for very low speeds in vinyl mode |
| Characters of the display | Original, with 21 Cyrillic letters in places that were empty (from v1.01) |
| Display microcontroller firmware | Untouched |
| CN106 | The factory service protocol is replaced by ours |

## Other players: the CDJ-800MK2

The same approach, with the same RP2350 board, **should also work on the CDJ-800MK2**. Nobody has built it yet, me included: this comes from reading its firmware (version 2.10), not from tests on a real player.

What it shares with the CDJ-200:

- the same processor family (ColdFire) and the same operating system (ThreadX), with the program laid out in memory in the same way
- the same way of talking to the sound processor: that routine is identical in the two firmwares
- the same kind of update: a CD with a single HEX file

What is different, and has to be worked out:

- a chip that the CDJ-200 does not have. It reads the jog wheel and its touch sensor, and holds an audio memory that can play backwards
- the connector for the board: a free serial port has to be found, with its pins and voltages measured
- the patch: every hook and every address has to be found again, because they belong to one firmware version

> [!WARNING]
> **Do not install the CDJ-200U files on a CDJ-800MK2.** They are only for the CDJ-200. It would need its own patch.

## Updates

The board's UF2 file contains the matching player patch. Before an update starts, the board checks the model, a marker, the sums and the CRC of the file. When the writing is finished the player checks the CRC and the sums again, and only then writes the signature that makes the new version valid. From v1.01, if the update is being read from the stick and the stick disappears, the board starts again from the copy inside itself. So an interrupted update should leave the player starting from its factory firmware. In practice, one update that failed during development needed a recovery from CD: never cut the power while it is writing.

## Building blocks

| Folder | Content |
|---|---|
| `firmware/cdj-patch/patch2.asm` | Link, virtual drive, keys, cue, display, update |
| `firmware/cdj-patch/pcmz.asm` | Audio decompression, scratch, hot cue timing |
| `firmware/cdj-patch/build.py` | Places the code in the original firmware, checking every byte it replaces |
| `firmware/cdj-patch/cfasm.py` | A small ColdFire assembler written for this project |
| `firmware/rp2350/src` | Board firmware in C |
| `emulator` | Runs the player's firmware on a computer, for tests only |
