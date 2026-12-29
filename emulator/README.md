# CDJ-200 emulator

*[Italiano](README.it.md)*

This runs the real CDJ-200 firmware, original or patched, on your computer. It is a **development and test tool only**. You do not need it to install or use CDJ-200U, it is not a DJ program, and **it plays no sound**.

## What it is for

- Check a change to the player patch **before** you write it into a real player.
- Look inside the firmware: read variables, stop at an address, see who writes to memory.
- Repeat the same test the same way every time.

It runs the main processor's code and simulates what is around it: keys and jog, display link, timers, serial ports, CD servo with a virtual disc, and the RP2350 board as the player sees it. In USB mode every sector carries its own number, so the emulator can tell if the audio skips, repeats or goes missing.

## What you need

- Python 3.8 or later and `pip install unicorn` (tested with version 2.1.4)
- Your own copy of the original 1.40 firmware as `firmware/cdj-patch/original/CDJ_200.HEX`. It is not included here: it is inside `CDJ-200_original_1.40_restore.iso`, in the release
- The patched firmware: run `python build.py` in `firmware/cdj-patch` ([details](../docs/en/build.md))

## How to use it

Open a terminal in this folder. First, the automatic check, which takes about a minute. It tests CD mode with the original firmware and USB mode with the patched one:

```sh
python selftest.py
```

Then write your own sequence of keys and pauses. Numbers are milliseconds:

```sh
python cdjsim.py --source usb "1000 PAUSE 300 PLAY 700 TRACK+ 700"
python cdjsim.py --source cd "2000 PAUSE 300"
python cdjsim.py --source cd --original "2000 PAUSE 300"
```

After each step you see what the player is doing:

```
ready          play         track 1  disc 00:02.00  buffer  0.3 s
1000           play         track 1  disc 00:02.68  buffer  0.8 s
PAUSE          pause        track 1  disc 00:02.69  buffer  1.0 s
```

| Word | What it does |
|---|---|
| `500` | Waits 500 ms |
| `PLAY`, `CUE`, `TRACK+`, `SEARCH-`, `JET`, `AUTO_CUE`... | Presses the key. A wrong name prints the full list |
| `CUE:800` | Holds the key for 800 ms |
| `unplug`, `plug` | USB only: removes the stick, puts it back |

There is no word for the jog wheel: move it from Python with `p.c.panel.jog`.

`disc` is the time from the start of the disc and includes the 2 seconds every CD has before track 1. `--hex file.HEX` runs another firmware.

On a normal Windows PC it starts in about 10 seconds, then one second of the player takes roughly 2 to 5 seconds. The fast part is for 64-bit Windows. On other systems a slower one is used: the results are the same, but expect it to take several times longer. The emulator has been tested on Windows only.

### From Python

```python
from cdjsim import Player, PATCHED
from unicorn import UC_HOOK_MEM_WRITE
import snap

p = Player(PATCHED, 'usb')
c = p.c                                   # the machine: c.r8, c.r32, c.w8, c.w32, c.uc
saved = snap.save(c)                      # snapshot of the whole player

def written(uc, access, address, size, value, data):
    print('state ->', value, 'from pc %08x' % c.pc)
c.uc.hook_add(UC_HOOK_MEM_WRITE, written, begin=0x3005D81C, end=0x3005D81C)
c.uc.ctl_flush_tb()                       # needed after adding a hook to a running machine

p.press('PAUSE'); p.wait(200); print(p.status())
snap.load(c, saved); print(p.status())    # back to where it was
```

### Good to know when you write tests

- **After adding a hook to a running machine, call `c.uc.ctl_flush_tb()`.** Without it Unicorn skips the code it has already translated, and your hook can stay silent even though that code runs.
- **Read the status register with `c.sr()`**, never with `reg_read(UC_M68K_REG_SR)`. In Unicorn 2.1.4 that read breaks the flags the firmware is about to use, and you see faults that do not exist.
- **Long tests are fine.** The translated code is cleared every 20 million instructions. Before v1.01 a test of more than about a minute of player time could crash Python.
- **Compare two versions.** Run the same test on the firmware you changed and on the one before it. If both do the same thing, your change is not the cause.
- `EMU_SLOW=1` turns off the fast counter, if you want to check that a result does not depend on it.

## What it does not tell you

A test that passes here **does not replace a test on a real player**.

| Not simulated | So you cannot check |
|---|---|
| The audio processor (DSP) | Sound, tempo, Master Tempo, JET, ZIP, WAH |
| Real processor speed and serial link timing | Glitches caused by load, exact delays. In USB mode the timers of the firmware run about twice as fast as on a real player, compared with the music |
| Letters on the display | How the text looks. The safe buffer text is read from memory |
| Writing to the flash memory | Firmware updates |
| The RP2350's own firmware and the USB stick | File formats, rekordbox, stick problems, hot cues prepared by the board |
| Mechanics of the CD drive | Discs that are scratched or slow to read |

Two things that look like faults and are not:

- After a pause in USB mode the list of jumps can show the same 12 or 13 sectors going back, such as `(71, 58)`. In pause the player keeps going round a small piece of the disc.
- After TRACK+ in CD mode, track 1 and its time can show for about a second before track 2 appears. It happens with the original firmware too. The long search of the laser is simplified here.

## Files

| File | Content |
|---|---|
| `cdjsim.py` | The command and the `Player` class |
| `selftest.py` | Automatic check |
| `core.py` | Processor, memory, interrupts |
| `periph.py` | Timers, serial ports, keys and display link, audio transfer |
| `servo.py` | CD servo and virtual disc |
| `board.py` | Puts the parts together |
| `usbdisc.py`, `rpsim.py` | The RP2350 as seen by the player, and the link's messages |
| `snap.py` | Saves and restores the whole state |

Comments inside the older files are in Italian.
