# Features of v1.01

*[Italiano](../it/features.md)*

For each function: what it does, how to use it, why it was made that way, and how it works inside. The full button tables are in the [user guide](user-guide.md), the technical details in [how it works](how-it-works.md), the limits in [known issues](known-issues.md).

> [!NOTE]
> v1.01 has been tried only in simulation. "Confirmed on the player" on this page is about v1.00 and earlier versions. What is marked **New in v1.01** has never been on a real player.

- [The virtual disc](#the-virtual-disc) · [CD and USB](#cd-and-usb-without-turning-off) · [Track search](#track-search) · [rekordbox playlists](#rekordbox-playlists) · [Text pages](#text-pages) · [Beat grid](#beat-grid)
- [Hot cues](#hot-cues-and-memory-cues) · [Cue and loops](#cue-loops-and-auto-cue) · [SEARCH](#search-with-audible-snippets) · [Tempo](#tempo-and-master-tempo) · [Effects](#jet-zip-and-wah) · [VINYL](#vinyl)
- [Safe buffer](#safe-buffer) · [Eject](#safe-eject) · [Lights](#lights) · [Formats](#audio-formats) · [File systems](#file-systems) · [History](#play-history) · [MIDI](#midi) · [Updates](#updates-over-usb) · [Lossless link](#lossless-compressed-link) · [Versions](#versions-screen)

## The virtual disc

- **What it does.** The player plays music from a USB stick as if it were a CD.
- **How to use it.** Nothing to turn on: USB mode always works this way.
- **The idea.** Rewriting play, cue and loops from zero would have meant making a different player. It was better to keep Pioneer's and change only where the disc comes from.
- **How it works.** The RP2350 board builds a table of contents with tracks and times. When the firmware asks for a point on the disc, a patch in the player passes the request to the board instead of the laser. The audio enters the same memory where the CD audio would go. From there on the original firmware does everything.

## CD and USB without turning off

- **What it does.** Switches between the CD and the stick in about a second.
- **How to use it.** Hold TEXT MODE for 1 second.
- **The idea.** Keeping the CD was the first rule. Having to turn the player off to use it would have been a way of losing it.
- **How it works.** When you enter USB mode, the CD is paused and its audio is muted. When you leave, the player reads the disc again and stops on the cue point.

## Track search

- **What it does.** Browses folders and tracks on the original display, while the music plays.
- **How to use it.** HOLD/RESET or FOLDER SEARCH opens it. FOLDER SEARCH changes folder, the jog wheel or TRACK SEARCH changes track, CUE loads.
- **The idea.** Use the buttons that are already there, with a meaning close to the printed one. While a track is playing you have to hold CUE to load, because one wrong press must not stop the music.
- **How it works.** Each folder with music becomes a disc of up to 99 tracks. The board reads titles and artists in the background and sends the text to the display.
- **New in v1.01.** If you press PLAY while the track is loading with AUTO CUE on, it starts as soon as it is ready.

## rekordbox playlists

- **What it does.** Shows the playlists of a stick exported from rekordbox, and uses its titles, key, BPM, beat grid, cues and loops.
- **How to use it.** In the folder list, load the last item, `REKORDBOX`. `USB FOLDERS` goes back.
- **The idea.** The preparation work is already done on the computer. You should not have to do it again just for this player.
- **How it works.** The board reads the rekordbox database and the analysis files directly from the stick. The library is only read. The only thing the board writes to the stick is the [play history](#play-history).

## Text pages

- **What it does.** Shows title, artist, key and BPM of the playing track.
- **How to use it.** Press TEXT MODE to go from page to page.
- **The idea.** The CDJ-200 already has a text line, made for CD-TEXT and MP3. It only needed something to show.
- **How it works.** The board prepares the text, removes accents and scrolls long titles.
- **New in v1.01.** Cyrillic letters. The player's character set had empty places, and the patch puts there the 21 letters that do not look like a Latin one. The board also recognises old Russian tags that do not say which alphabet they use. Other alphabets appear as `?`.

## Beat grid

- **What it does.** Shows the four beats of the bar, as eight blocks that move with the music.
- **How to use it.** It is the fourth page of TEXT MODE.
- **The idea.** See where the beat falls without needing a bigger screen. Four beats fit in the space there is.
- **How it works.** The position comes from the rekordbox grid. Without a grid, the beats are counted from the cue point with the measured BPM. It also works in pause and inside loops.

## Hot cues and memory cues

- **What it does.** Up to 8 hot cues (A to H) and the memory cues prepared in rekordbox, with their saved loops, launched while the track plays.
- **How to use it.** TIME MODE opens the pages, SEARCH or the jog wheel selects. CUE plays from the point while you hold it, then the track goes on from where it was. PLAY/PAUSE jumps there and stays.
- **The idea.** The CDJ-200 has no hot cue buttons. One page with a selection was the way to have them without adding hardware. CUE behaves like the temporary cue you already know.
- **How it works.** The first 0.56 seconds of six cues are kept in a part of the player's memory that USB mode does not need. At the launch the sound starts from there, while the board prepares what comes after. On release, the track resumes from the point where you left it.
- **New in v1.01.** While you hold CUE, the board keeps sending the track you will go back to, as long as it can. So the reserve does not run out when you press CUE many times in a row.

Hot cues are confirmed on the player with v1.00, apart from many launches in a row. The changes of v1.01 are still to be confirmed. Memory cues use the same code, but have no separate confirmation.

## Cue, loops and Auto Cue

- **What it does.** CUE, REALTIME CUE, loop IN/OUT, RELOOP/EXIT, BEAT LOOP and AUTO CUE, on USB tracks too.
- **How to use it.** Exactly as on CD.
- **The idea.** They were already done well. They had to work without being touched.
- **How it works.** They are the original functions, acting on the virtual disc. The BPM comes from rekordbox if the track is there.

## SEARCH with audible snippets

- **What it does.** Moves through the track while you hear short pieces of it.
- **How to use it.** Hold SEARCH. After 4 seconds the jumps become three times as long.
- **The idea.** With a CD you hear where you are going. Without sound it would have been a step back.
- **How it works.** At each step the board jumps in the file and sends a snippet. If more requests arrive together, only the last one counts, so the search does not fall behind. On release the music resumes at once. v1.01 corrects a freeze that could follow a long search, so far only in simulation.

## Tempo and Master Tempo

- **What it does.** Tempo ±6, ±10 and ±16 %, pitch bend and Master Tempo.
- **How to use it.** As on CD.
- **The idea.** At first the board calculated them. They were slower to respond and sounded worse. The player has a processor made for this, so I gave the job back to it.
- **How it works.** The board always sends the audio at normal speed. The player reads it faster or slower, as it does with a CD. Confirmed up to ±16 % on FLAC 96 kHz, apart from a possible short gap just after starting ([known issues](known-issues.md)).

## JET, ZIP and WAH

- **What it does.** The original effects, on USB tracks.
- **How to use it.** As on CD. Holding one of them for 2 seconds shows the credits.
- **How it works.** They come after the memory where the audio arrives, so they do not know whether it comes from a disc or a stick.

## VINYL

- **What it does.** The brake and the start of a turntable, scratch, and reverse playback.
- **How to use it.** Hold MASTER TEMPO for 1.5 seconds. PLAY/PAUSE brakes and starts, the jog wheel is the platter.
- **The idea.** The CDJ-200 never had this mode. The brake ramp was built by studying a higher player of the same family.
- **How it works.** A linear ramp of 0.37 seconds changes the reading speed, down to zero or up to normal. The jog wheel moves the reading point forward or backward, up to four times normal speed. This wheel has no touch sensor, so it is movement that counts.
- **New in v1.01.** Playing backwards works inside loops too, across the loop start and the loop end. The jog lights turn backwards when the music does.
- **Limits.** Backwards inside loops there is sound up to about 10 seconds of loop. In pause inside a loop the jog is silent.

## Safe buffer

- **What it does.** If the stick is pulled out, the music goes on and the display counts the seconds left. Put the stick back and it continues by itself.
- **How to use it.** `BUFFER` and a number appear by themselves.
- **The idea.** Sooner or later somebody will knock the stick. The music should not stop because of that.
- **How it works.** The player's memory holds up to 32 seconds of audio around the point you are at. On the player I saw a forward reserve of about 16-17 seconds after a long stretch of play. It is much shorter just after a jump, a load or a CUE on a hot cue. With AUTO CUE on it also fills while the track waits on the cue: on a test version I saw the count start from 13. The board recognises the same stick and resumes from where it was.

## Safe eject

- **What it does.** Closes the stick before you remove it.
- **How to use it.** In USB mode, hold EJECT for 1.5 seconds, then wait for `NO USB` and the red light. A short press does nothing in USB mode, so you cannot do it by accident.

## Lights

- **What it does.** The jog wheel lights can stay fixed or rotate. The light on the board shows the state of the stick.
- **How to use it.** Hold AUTO CUE for 1.5 seconds: `JOG FIXED` or `JOG ROTATE`.
- **How it works.** With fixed lights, the ring flashes at 30 and 15 seconds from the end. On the board: blue is ready, flashing blue is loading, red is no stick or an error, fading red is playing from memory.

## Audio formats

- **What it does.** Plays FLAC, WAV, AIFF and MP3.
- **The idea.** A file that is already in CD quality must reach the player exactly as it is.
- **How it works.** 44.1 kHz/16 bit files pass unchanged. The others are converted to that format, with a high quality filter. The limits are in the [user guide](user-guide.md#audio-formats).
- **New in v1.01.** With a variable bit rate MP3 the board scans the file while it plays. A hot cue waits for the exact point instead of starting from an estimate, and the duration is corrected at the end of the scan.

## File systems

- **What it does.** Reads FAT16, FAT32, exFAT, NTFS and HFS+. NTFS and HFS+ are read-only.
- **The idea.** Use the stick you have, whether it was prepared on Windows or on a Mac.
- **Status.** FAT32 is recommended. FAT16, exFAT, NTFS and HFS+ should work, but are still to be tested on the player.

## Play history

- **What it does.** Saves the list of tracks listened to for at least 30 seconds to the stick, in `PIONEER/CDJ200/HISTORY`.
- **How it works.** It writes after about 30 seconds in pause, or about 30 seconds after you go back to CD mode, so it does not disturb the music from the stick.
- **Warning.** Do not pull the stick out while the board may be writing: [known issues](known-issues.md#read-this-first-writing-to-the-stick).

## MIDI

- **What it does.** Sends the buttons and the jog wheel to a computer through the board's USB-C port.
- **How to use it.** In CD mode, hold TIME MODE for 1 second. `MIDI MODE` stays on the display. Hold it again to leave.
- **The idea.** When the player controls a program on the computer, it must not also react by itself.
- **How it works.** The patch hides buttons, jog wheel and slider from the player's firmware. If the board stops talking, the controls go back to the player after about 1.5 seconds. A CD that is playing goes on.
- **Status.** **Experimental, not yet tested on hardware.** The mode reserved for the computer is new in v1.01: in v1.00 the player keeps responding to its own buttons.

## Updates over USB

- **What it does.** Updates the player without burning a CD. You need the CD only the first time.
- **How to use it.** TEXT MODE + JET while turning on, then PLAY/PAUSE: [installation](install.md#later-updates-over-usb).
- **The idea.** One file for the board, with the player's firmware already inside, so the two always match. It takes two buttons and a confirmation, so it cannot start by accident.
- **How it works.** The board sends the new firmware through the serial port. Only one half of the memory is written: the factory firmware stays in the other half. The new version is marked as valid only at the end.
- **New in v1.01.** If the update is being read from the stick and you pull it out, the board starts again from its own copy. The player also restarts by itself if it had played before, which it did not always do.

## Lossless compressed link

- **What it does.** Carries the audio from the board to the player over a small serial port.
- **The idea.** Uncompressed audio passed with about 4 % to spare: too little to catch up after a delay, and nothing left for faster playback at +16 %.
- **How it works.** Each block is compressed without losing anything. On average it takes about three quarters of the space. What arrives is identical to what left. In v1.01 the board prepares a block while the previous one is still leaving, so a little more audio gets through.

## Versions screen

- **What it does.** Shows which player patch and which board firmware are installed.
- **How to use it.** With the tempo slider near zero, hold RELOOP/EXIT for about 10 seconds. HOLD/RESET goes from the patch to the board, RELOOP/EXIT closes.
- **The idea.** The player already has a screen like this for service, with Pioneer's numbers. It was the natural place for ours.
- **Status.** New in v1.01, never opened on a real player.
