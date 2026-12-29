# Installation

*[Italiano](../it/install.md)* · Read the [disclaimer](../../DISCLAIMER.md) first.

The order is: build your files, load the board, connect it to the player, install the firmware on the player from a CD, try it. You need the CD only the first time.

> [!WARNING]
> - **I ACCEPT NO RESPONSIBILITY WHATSOEVER for damage caused to the CDJ, to people or to property by the use of these tools.**
> - **Unplug the player from the mains before you open it**, and keep it unplugged while it is open. There is dangerous voltage inside, and **turning it off is not enough**: the mains still reaches the socket, the fuse and the filter.
> - **Never cut the power while firmware is being written.**
> - **Use a copy of your USB stick.** See [known issues](known-issues.md#read-this-first-writing-to-the-stick).

## Which version

The Patcher has a menu with two versions. **Neither of these exact versions has been on a real player yet.**

| | v1.01 | v1.00 |
|---|---|---|
| What it is | The latest: more functions and many corrections | The version I used on my player, plus one last fix for writing to the stick |
| Tried on a real player | **Never.** Only in simulation. A test version with part of its changes ran on my player on 26 December | The version just before it, yes. The last fix only in simulation |
| Known faults | [Known issues](known-issues.md) | [If you use v1.00](known-issues.md#if-you-use-v100) |

You can change version later, over USB. Always load both parts, the board and the player, from the same version. Going from v1.01 back to v1.00 has been done only in simulation.

## What has been tested, and what has not

| Step | Status |
|---|---|
| Building the files with the Patcher | Tested in a Chromium-based browser with both versions: the two files are identical, byte by byte, to the ones I prepared |
| Installing from CD | Done successfully on a real player with a disc made from an earlier version. **The discs of v1.01 and v1.00 have not been tried yet** |
| Loading the RP2350 board | Tested with many earlier versions, up to the one just before v1.00. **The v1.01 file has never been on a real player.** The v1.00 file adds the [fix for the stick](known-issues.md#read-this-first-writing-to-the-stick) and has not been on one yet either |
| Updating over USB | Tested with earlier versions. Sometimes the player did not restart by itself, see [below](#if-something-goes-wrong). The update from v1.00 to v1.01 has been done only in simulation |
| Version A wiring (external power) | Tested |
| Version B wiring (power from inside) | **Never tested**, derived from the schematic |
| Going back to the original firmware | **Not tested step by step** |

The modification is based on Pioneer firmware 1.40 for the CDJ-200. Do not install it on any other model.

## What you need

- A CDJ-200 that works, with a CD drive that reads discs well
- A Waveshare RP2350-USB-A board and a 4-pin JST PH cable, 2.0 mm pitch
- A 5 V USB power supply and a USB-C cable that also carries data
- A blank **CD-R** and a computer with a CD burner
- A USB stick, better if FAT32, exported from rekordbox or with folders of music
- Screwdriver, soldering iron (for the board, not for the player), multimeter

The full list, with connector names and drawings, is in [hardware](hardware.md).

From the release, download:

| File | For |
|---|---|
| `CDJ-200U_Patcher.html` | Building the files to install, for any version |
| `CDJ-200_original_1.40_restore.iso` | Pioneer's original firmware 1.40, to give to the Patcher. Keep it: you also need it to go back |

If you already have your own `CDJ_200.HEX` 1.40 from Pioneer, that works too.

## Build your files

The release has no ready-made files to install. It has the patch, inside a tool that joins it with the original firmware on your computer. It needs no internet, and the file is not sent anywhere.

1. Double-click `CDJ-200U_Patcher.html`: it opens in your browser. The page is in English, Italian, Portuguese and Russian. v1.01 is already selected in the menu: choose v1.00 there if you prefer it.
2. Drop `CDJ-200_original_1.40_restore.iso` on the box. There is nothing to extract.
3. Read the disclaimer and accept it.
4. Save the two files:

| Created file | For |
|---|---|
| `CDJ-200U_v1.01_CD-update.iso` | The CD |
| `CDJ-200U_v1.01_RP2350.uf2` | The board. It also contains the player's firmware, for later updates |

If you choose v1.00, the names say `v1.00`.

The tool checks both the file you give it and the files it creates. If a single byte is different it tells you what is wrong and does not let you save anything.

Always use two files of the **same version**.

## 1. Load the board

1. Hold the **BOOTSEL** button on the board and connect its USB-C port to the computer.
2. Release the button. A disk called `RP2350` appears.
3. Copy the `.uf2` file onto that disk. The board restarts by itself and the disk disappears.
4. Disconnect the board.

You cannot brick the board this way: BOOTSEL always works, so you can start again whenever you like.

## 2. Connect the board to the player

1. **Unplug the player from the mains.** Wait a few minutes, so the capacitors can discharge. Touch some grounded metal before you handle the boards, and hold them by the edges: static electricity can damage them.
2. Open it and find **CN106** on the MAIN board.
3. Solder three wires to the board and plug the connector into CN106, following [hardware](hardware.md#the-connection-cn106). In short: pin 1 to GP1, pin 2 to GP0, pin 4 to GND. **Leave pin 3 unconnected.**
4. Check with a multimeter that no wire touches its neighbour.
5. Route the cable away from the CD mechanism, the transformer and the mains side.
6. **Close the player before you plug it in again.**

## 3. Install from CD (first time only)

![First install from CD](../img/steps-first-install-cd-en.svg)

1. Burn the ISO to the CD-R **as a disc image**. If you see an `.iso` file when you open the finished disc, it was burned the wrong way. You should see `CDJ_200.HEX`.
2. Power the board from its USB-C port. Do not insert a stick yet.
3. With the player off, hold **TEXT MODE + WAH** and turn it on.
4. The display shows `DOWNLOAD`. Release the buttons and insert the CD.
5. **Wait, and do not touch the power.** At the end the display shows `COMPLETE` and the CD comes out.
6. Turn the player off and on again.

If the display shows `ERROR`, the disc comes out: turn the player off and start again from point 3. If it happens again, burn a new CD-R.

## 4. Try it

1. Insert a normal audio CD and check that it plays.
2. Turn the player off and on, with no CD inside.
3. Insert the stick into the board's USB-A port.
4. Hold **TEXT MODE** for 1 second. The display shows `USB MODE`, then the track search opens.
5. Choose a track with the jog wheel or TRACK SEARCH, load it with **CUE**. If it does not start by itself, AUTO CUE is on: press **PLAY/PAUSE**.

The light on the board is off in CD mode and blue in USB mode when the stick is ready. From here on, go to the [user guide](user-guide.md).

## Later updates, over USB

![Update over USB](../img/steps-update-usb-en.svg)

No CD needed. Two parts have to be updated, always together: the board and the player. This is also how you go from v1.00 to v1.01.

**The board**

1. Open the Patcher you already have, with a connection: the new version appears in its menu. Create the new `.uf2`. The Patcher of v1.00, `CDJ-200U_v1.00_Patcher.html`, cannot do this: download the new one once. Put the player in CD mode, then load it with BOOTSEL as in step 1. If the board is powered from inside the player (version B), read the warning about USB-C in [hardware](hardware.md) first. Then connect the board to its power supply again: it must be on for the next part.

**The player**

1. If there is an old `CDJ_200.HEX` in the root of the stick, **delete it**: it would be used instead of the version inside the board.
2. Turn the player off and go straight to the next step. The update must start from power-on, before the player has played anything.
3. Hold **TEXT MODE + JET** *before* you turn it on, and keep holding for at least 2 seconds.
4. The display shows `PLAY=START`. Press **PLAY/PAUSE** within 30 seconds. Any other button cancels (`CANCELLED`).
5. The display shows `UPDATING`. **Do not cut the power, and do not remove the stick.** From v1.01, if the stick is pulled out while the update is being read from it, the board starts again from its own copy, but this has been checked only in simulation. It usually takes about a minute; erasing alone can take up to two.
6. The player and the board restart. In earlier versions the player did not always do it by itself; v1.01 corrects this in simulation. If the display stays dark, do not switch off yet: read [this](#if-something-goes-wrong).

> [!IMPORTANT]
> The buttons are different on purpose. **TEXT MODE + JET** is the update over USB. **TEXT MODE + WAH** is Pioneer's own update from CD.

| Display | Meaning |
|---|---|
| `PLAY=START` | Ready to update: press PLAY/PAUSE |
| `PLAY=ORIG` | The `CDJ_200.HEX` on the stick is an original firmware, without CDJ-200U |
| `UPDATING` | Writing: do not touch anything |
| `UPDATE OK` | Finished. It may not appear, because the board restarts at once |
| `UPD ERROR` | Not completed: see below |
| `CANCELLED` | Cancelled, nothing was written |
| `NO FILE` / `FILE ERROR` | The file is missing or not valid |

## Going back to the original

**The hardware (version A).** Unplug the player from the mains, open it, unplug the cable from CN106, close it. Nothing else was changed.

**The firmware.** The release has `CDJ-200_original_1.40_restore.iso`, a disc image with Pioneer's original 1.40 file, `CDJ_200.HEX`, unmodified. Use it as it is, **without** passing it through the Patcher. Then either:

- burn the image to a CD-R and repeat [step 3](#3-install-from-cd-first-time-only), or
- copy the `CDJ_200.HEX` inside it to the root of the stick and follow the update over USB. The display shows `PLAY=ORIG`.

Neither way has been tried step by step on a real player yet. The first one is Pioneer's own procedure.

This file belongs to Pioneer and is not covered by the licenses of this project: see [NOTICE](../../NOTICE).

## If something goes wrong

**The Patcher refuses the file**: read the message, it says what is wrong. The safest file is `CDJ-200_original_1.40_restore.iso`, from the release. An ISO or UF2 that is already modified does not work.

**The Patcher does not open, or its buttons do nothing**: download the page again and open it with an up-to-date browser (Chrome, Edge, Firefox or Safari).

The update writes one half of the player's program memory. The factory firmware is in the other half and is never touched, and the new firmware is marked as valid only at the very end. If the write is interrupted, the player should start with the factory firmware. This was checked in the code and in simulation. In the one real update that failed, the player still turned on, without CDJ-200U, and was recovered from the CD.

**The display stays dark after an update**

1. Do not turn it off right away: it may still be writing. An update usually takes about a minute. Wait at least five from when you pressed PLAY.
2. Turn the player off, wait a few seconds, turn it on again. If it is still dark, try once more.
3. If it does not come back, install from the CD again (step 3).

**The player does not start, or behaves strangely**: install from the CD again. TEXT MODE + WAH does not need the board.

**`DOWNLOAD` does not appear**: hold both buttons before you turn the player on, and keep holding them.

**The CD is not accepted**: check that `CDJ_200.HEX` is in the root of the disc, and try another CD-R.

**`NO USB` with the stick inserted**

- Check that the board has power and that its light is not red.
- Try another stick, FAT32.
- `USB ERROR` means that the stick was found, but it cannot be read or has no supported music.

**Holding TEXT MODE does nothing**: the board and the player are not talking. Unplug from the mains, open the player and check that pin 1 goes to GP1, pin 2 to GP0 and pin 4 to GND.

**Still stuck?** Open an issue: say which step, which version, what the display shows, and which files you used.
