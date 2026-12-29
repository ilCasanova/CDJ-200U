# Frequently asked questions

*[Italiano](../it/faq.md)*

**Do CDs still work?**
Yes. In CD mode it is the usual player. You switch with TEXT MODE held for 1 second.

**Which version should I install?**
v1.01 has more functions and corrects many faults, but it has been tried only in simulation. v1.00 is closer to what ran on my player, with [more known faults](known-issues.md#if-you-use-v100). The exact files of v1.00 have not been on a real player yet either. Both are in the menu of the Patcher: see [installation](install.md#which-version).

**Do I have to solder?**
Not inside the player, if you power the board from outside. You do have to connect three wires to the RP2350 board. See [hardware](hardware.md).

**Can I go back to the original?**
Yes, it is designed for that: unplug the cable and put the original firmware back. Pioneer's 1.40 file is in the release. The steps have not been tried one by one yet: see [installation](install.md#going-back-to-the-original).

**Can I brick the player?**
The risk exists, and you take it yourself. **I ACCEPT NO RESPONSIBILITY WHATSOEVER for damage caused to the CDJ, to people or to property by the use of these tools.** Read the [disclaimer](../../DISCLAIMER.md). The factory firmware is never overwritten, and Pioneer's update from CD is there to recover the player.

**Will it damage my stick?**
It should not: the board writes only the play history. A fault that could damage files was found on a test version and fixed, but the fix has been checked only in simulation. **Use a copy and keep a backup.** Details in [known issues](known-issues.md#read-this-first-writing-to-the-stick).

**How much does it cost?**
The parts were chosen to stay under 20 euros, without the player and the tools.

**Does it work on other CDJs?**
No. The firmware is only for the CDJ-200. Do not try it on other models. The same approach and the same board should also be usable on the **CDJ-800MK2**, which is built on the same platform, but it would need its own patch: [details](how-it-works.md#other-players-the-cdj-800mk2).

**Why do I have to build the files myself?**
Because the player's firmware belongs to Pioneer: here I publish only my patch. The [Patcher](install.md#build-your-files) joins it with the original in a few seconds, on your computer.

**Can I use another RP2350 board?**
The files in the release are for the Waveshare RP2350-USB-A. For another board you would have to adapt the source and build it.

**Do I need rekordbox?**
No, folders with music are enough. With rekordbox you also get playlists, hot cues, memory cues, saved loops, beat grid and key.

**Can I save hot cues from the player?**
No. You prepare them in rekordbox.

**Which stick should I use?**
FAT32, with a decent reading speed. If tracks have gaps, try another stick first.

**Does it sound worse than a CD?**
44.1 kHz/16 bit files reach the player unchanged, and the compression used between the board and the player loses nothing. From there on the path is the same as for a CD.

**Can I play 96 kHz files?**
FLAC yes, confirmed. WAV and AIFF at 96 kHz/24 bit are at the limit. Everything goes out at 44.1 kHz/16 bit.

**Why does the title show question marks?**
The display shows Latin letters and, from v1.01, Cyrillic ones. Other alphabets appear as `?`. v1.00 shows only Latin letters. Cyrillic has been tried only in simulation.

**Can I use it to play out?**
It is an experimental project. Try it at home for a long time first, and always have a second way to play music.

**Can I put the board inside the player?**
Yes, with a hole for the USB-A port where you prefer. You can also power it from inside, but that part has only been worked out on the schematic, never tested. See [hardware](hardware.md).

**Is it an official Pioneer product?**
No. It is an independent project, with no connection to Pioneer, Pioneer DJ or AlphaTheta.

**Can I use it in my own project?**
Yes. Credit Andrea Casanova as the original creator: see [LICENSE](../../LICENSE) and [NOTICE](../../NOTICE).

**What does the U stand for?**
USB, Unlocked, Ultimate, or *"Uat"ever you want*.
