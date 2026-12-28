#!/usr/bin/env python3
"""CDJ-200 firmware in an emulator: press keys by name and read what the player does.

    python cdjsim.py --source cd  "PLAY 2000 PAUSE 500 TRACK+ 1000"
    python cdjsim.py --source usb "2000 PAUSE 500 PLAY 1000 TRACK+ 1500"

A script is a list of words: a number waits that many milliseconds, a key name presses the key,
KEY:800 holds it for 800 ms. The player starts in play as soon as the disc is read, as with
AUTO CUE off. In USB mode `unplug` and `plug` remove and put back the stick.
"""
import argparse, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
PATCH = os.path.join(HERE, '..', 'firmware', 'cdj-patch')
sys.path[:0] = [HERE, PATCH]
from board import make, start, go, attach_disc
from usbdisc import UsbDisc, TIME

ORIGINAL = os.path.join(PATCH, 'original', 'CDJ_200.HEX')
PATCHED = os.path.join(PATCH, 'CDJ_200_patch.HEX')
KEYS = {'EJECT': (0, 0x80), 'TEMPO_RANGE': (0, 0x40), 'MASTER_TEMPO': (0, 0x20), 'AUTO_CUE': (0, 0x10),
        'TIME_MODE': (0, 0x08), 'TEXT_MODE': (0, 0x04),
        'BEAT_LOOP': (1, 0x01), 'RELOOP': (1, 0x02), 'OUT': (1, 0x04), 'IN': (1, 0x08),
        'JET': (1, 0x10), 'ZIP': (1, 0x20), 'WAH': (1, 0x40), 'HOLD': (1, 0x80),
        'CUE': (2, 0x01), 'PLAY': (2, 0x02), 'PAUSE': (2, 0x02), 'SEARCH-': (2, 0x04), 'SEARCH+': (2, 0x08),
        'TRACK-': (2, 0x10), 'TRACK+': (2, 0x20), 'FOLDER-': (2, 0x40), 'FOLDER+': (2, 0x80)}
STATES = {2: 'loading', 3: 'play', 4: 'loop', 5: 'pause', 6: 'cue standby', 7: 'cue held', 8: 'search',
          9: 'end of disc', 11: 'eject', 14: 'error'}


class Player:
    """The whole player. `c` is the machine: c.r8/r32/w8/w32 for memory, c.uc for Unicorn hooks."""
    def __init__(s, hex_path, source='cd', tracks=(180, 200, 150)):
        s.c = make(hex_path); s.usb = None; s.scale = 1.0; s.servo = None
        if source == 'cd':
            from servo import Disc
            s.c.ipt_cfg = 60000
            s.servo = attach_disc(s.c, Disc(tracks))
        else:
            s.usb = UsbDisc(s.c, tracks); s.scale = TIME
        if not start(s.c): raise SystemExit('the firmware did not start: is it a CDJ-200 1.40 HEX file?')
        s.run_ticks(3000)
        if s.usb: s.usb.enter(go)
        s.wait_state((3, 5, 6), 4000)

    def run_ticks(s, n):
        r = go(s.c, int(n))
        if r: raise SystemExit('CPU stopped: %s, pc %08x' % (r, s.c.pc))
    def wait(s, ms): s.run_ticks(ms * s.scale)
    def wait_state(s, states, limit_ms):
        t = 0
        while s.state() not in states and t < limit_ms: s.wait(20); t += 20
    def press(s, key, ms=40):
        b, m = KEYS[key]
        s.c.panel.keys[b] |= m; s.wait(ms); s.c.panel.keys[b] &= ~m
        s.wait(20)

    def state(s): return s.c.r8(0x3005D81C)
    def track(s): return s.c.r8(0x3005D83F)
    def position(s): return s.c.r32(0x3005DA88)
    def status(s):
        p = s.position(); p = p if p < 450000 else 0
        t = '%-12s track %d  disc %02d:%02d.%02d' % (STATES.get(s.state(), 'state %d' % s.state()), s.track(), p // 4500, p // 75 % 60, p % 75)
        if s.usb:
            t += '  buffer %4.1f s' % s.usb.buffered()
            if s.usb.safe_text(): t += '  [%s]' % s.usb.safe_text()
        return t

    def do(s, word):
        key, _, hold = word.partition(':')
        if word.isdigit(): s.wait(int(word))
        elif key.upper() in KEYS: s.press(key.upper(), int(hold) if hold else 40)
        elif s.usb and word == 'unplug': s.usb.stick = 0
        elif s.usb and word == 'plug': s.usb.stick = 1
        else: raise SystemExit('unknown word: %s\nkeys: %s' % (word, ' '.join(KEYS)))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('script', nargs='?', default='')
    a.add_argument('--source', choices=('cd', 'usb'), default='usb')
    a.add_argument('--hex', help='firmware to run (default: the patched one; with --original the factory one)')
    a.add_argument('--original', action='store_true')
    o = a.parse_args()
    if o.original and o.source == 'usb': a.error('the original firmware has no USB mode: use --source cd')
    path = o.hex or (ORIGINAL if o.original else PATCHED)
    if not os.path.exists(path): a.error('%s not found: see README.md' % os.path.normpath(path))
    t0 = time.time(); p = Player(path, o.source)
    print('%-14s %s' % ('ready', p.status()), flush=True)
    if p.usb: p.usb.stick = 1; p.usb.heard.clear(); p.usb.starved = 0
    for w in o.script.split():
        p.do(w); print('%-14s %s' % (w, p.status()), flush=True)
    if p.usb: print('jumps in the audio: %s' % (p.usb.jumps() or 'none'))
    print('(%.0f s of computer time)' % (time.time() - t0))


if __name__ == '__main__': main()
