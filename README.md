<p align="center"><img src="docs/img/cdj200u-render.jpg" alt="CDJ-200 with the blue jog ring lit and CDJ-200U on the display" width="100%"><br><sub>3D render made from scratch for this project</sub></p>

<h1 align="center">CDJ-200U</h1>
<p align="center"><b>Your Pioneer CDJ-200, now with USB. The CD still works.</b></p>
<p align="center"><a href="README.it.md">Italiano</a> · <a href="docs/en/install.md">Install</a> · <a href="docs/en/user-guide.md">User guide</a> · <a href="docs/en/features.md">Features</a> · <a href="docs/en/known-issues.md">Known issues</a> · <a href="CHANGELOG.md">Changelog</a></p>

> [!WARNING]
> **I ACCEPT NO RESPONSIBILITY WHATSOEVER for damage caused to the CDJ, to people or to property by the use of these tools.** Experimental project: you open a mains-powered device and replace its firmware, entirely at your own risk. Read the [disclaimer](DISCLAIMER.md) before you start.
>
> **v1.01 has never been on a real player: it has been tried only in simulation.** v1.00 can still be downloaded, and you can choose it in the menu of the Patcher. It is the version I used on my player, plus one fix for writing to the stick that has been checked only in simulation. The exact files of v1.00 have not been on a real player yet either. See [known issues](docs/en/known-issues.md).
>
> **Play from a copy of your USB stick.**

## Why

I have a CDJ-200 and I love it, but nobody burns CDs anymore. I wanted to play from a USB stick without ruining the player, so I gave myself a few rules:

- **The CD keeps working.** It is still a CDJ-200, and you switch between CD and USB without turning it off.
- **No soldering inside the player**, if you power the board from outside. You plug a cable into a connector that is already there.
- **Reversible by design.** Unplug the cable, put Pioneer's 1.40 firmware back, and it is original again. The file is in the release, and I have not tried the way back step by step yet: [details](docs/en/install.md#going-back-to-the-original).
- **As cheap as possible.** A used CDJ-200 is not worth much, so the parts had to stay under €20.

Other ways to modernise an old player replace what is inside, or turn it into a computer controller. Here the player keeps doing its own job.

I called it **CDJ-200U**. U for *USB*, *Unlocked*, *Ultimate*, or *"Uat"ever you want*.

The whole story is [here](docs/en/story.md).

## What it does

- Plays **FLAC, WAV and MP3** from **FAT32** sticks. AIFF, FAT16, exFAT, NTFS and HFS+ should work too, but are still to be tested on a real player
- Reads your **rekordbox** stick: playlists, hot cues, memory cues, loops, beat grid, key and BPM on the original display
- Keeps **Tempo, Master Tempo, JET, ZIP and WAH**, still processed by the player's own DSP (its sound processor)
- **Vinyl mode**: scratch, brake and reverse with the jog wheel
- **Cyrillic titles**, not only Latin ones: new in v1.01, never seen on a real display yet
- **Safe buffer**: pull the stick out by mistake and the music keeps going while you put it back
- Updates the player **from USB**: you need a CD only the first time

Every function, how it was designed and how it works: [features](docs/en/features.md).

## How it works

![Block diagram](docs/img/block-diagram-en.svg)

The player thinks it is still reading a CD. An RP2350 board, a small microcontroller board, reads the stick, decodes the music and builds a *virtual disc*. The audio travels, compressed without loss, over a serial port that was already inside the player. A patch to the original firmware takes it from there instead of from the laser. Play, cue, loops, tempo and effects are still Pioneer's own. [More details](docs/en/how-it-works.md).

## Get started

1. **Get the parts**: a Waveshare RP2350-USB-A, a 4-pin JST PH cable, a 5 V USB supply and a blank CD-R. You also need a CD burner, and a soldering iron for three wires on the board. [Hardware](docs/en/hardware.md)
2. **Download the [latest release](https://github.com/ilCasanova/CDJ-200U/releases) and build your files**: open the Patcher in your browser, choose the version, drop the original firmware on it, save the ISO for the CD and the UF2 for the board.
3. **Connect and flash**: [step-by-step guide](docs/en/install.md)
4. **Play**: [user guide](docs/en/user-guide.md), also as a [PDF](docs/CDJ-200U_User_Guide_EN.pdf)

| Release file | What it is for |
|---|---|
| `CDJ-200U_Patcher.html` | The tool: one page for all versions, which also works offline. It joins the patch with the original firmware and creates the files to install. It holds v1.01 and v1.00, and finds later versions by itself when there is a connection |
| `CDJ-200_original_1.40_restore.iso` | Pioneer's original firmware, unmodified: give it to the Patcher, and use it to go back |

## Build it yourself

All the source is in [`firmware/`](firmware): the player patch, with its own assembler, and the RP2350 firmware. The tool of the release is in [`patcher/`](patcher). [How to build](docs/en/build.md)

There is also an [emulator](emulator/README.md) that runs the player's firmware on your computer. It is only for testing changes: it plays no sound and you do not need it to use the project.

## Help the project

Tried it on your player? Tell me how it went, even if everything worked. For bugs, open an issue with the template. For changes, see [CONTRIBUTING](CONTRIBUTING.md). What comes next is in the [roadmap](docs/en/roadmap.md).

## License and credits

Created and developed by **Andrea Casanova** ([@ilCasanova](https://github.com/ilCasanova)).

Code: [Apache License 2.0](LICENSE). Documentation, drawings and 3D models: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). You can use, change and share everything, but **you must credit the original author**: see [NOTICE](NOTICE), which also lists the third-party components.

Not affiliated with Pioneer, Pioneer DJ or AlphaTheta. Trademarks belong to their owners.
