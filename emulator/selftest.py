#!/usr/bin/env python3
"""Quick check of the emulator and of a patched firmware. Exit code 0 = everything passed.

    python selftest.py          both parts
    python selftest.py cd|usb   one part (run them in two terminals to save time)
"""
import os, sys
from cdjsim import Player, ORIGINAL, PATCHED

BAD = []
def check(name, ok, info=''):
    print('OK  ' if ok else 'FAIL', name, info, flush=True)
    if not ok: BAD.append(name)


def cd(path, name):
    p = Player(path, 'cd')
    check(name + ', CD: plays track 1', p.state() == 3 and p.track() == 1, p.status())
    a = p.position(); p.wait(1000); b = p.position()
    check(name + ', CD: time advances', b > a, '%d -> %d sectors' % (a, b))
    p.press('PAUSE'); p.wait(200)
    check(name + ', CD: PAUSE', p.state() == 5, p.status())
    mt = p.c.r8(0x3005D8AB); p.press('MASTER_TEMPO'); p.wait(60)
    check(name + ', CD: MASTER TEMPO key', p.c.r8(0x3005D8AB) != mt)


def usb(path):
    p = Player(path, 'usb'); u = p.usb; u.stick = 1; u.heard.clear()
    p.wait(1000)
    check('patch, USB: plays without jumps', p.state() == 3 and len(u.heard) > 50 and not u.jumps(), '%d sectors, jumps %s' % (len(u.heard), u.jumps()))
    p.press('TRACK+'); p.wait(700); u.heard.clear(); p.wait(400)
    first = u.heard[0][1] if u.heard else -1
    check('patch, USB: TRACK+ reaches track 2', p.state() == 3 and p.track() == 2 and first >= u.starts[1] and not u.jumps(), p.status())
    n = u.lba; u.stick = 0; u.heard.clear(); p.wait(250)
    check('patch, USB: stick removed, music goes on', p.state() == 3 and u.lba == n and len(u.heard) > 10 and not u.jumps(), p.status())


if __name__ == '__main__':
    part = sys.argv[1:] or ['cd', 'usb']
    for f in (ORIGINAL, PATCHED):
        if not os.path.exists(f): sys.exit('%s not found: see README.md' % os.path.normpath(f))
    if 'cd' in part: cd(ORIGINAL, 'original')
    if 'usb' in part: usb(PATCHED)
    print('all passed' if not BAD else '%d failed' % len(BAD)); sys.exit(bool(BAD))
