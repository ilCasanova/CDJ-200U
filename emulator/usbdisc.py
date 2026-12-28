"""The RP2350 side, reduced to what the player sees: a virtual disc sent over CN106.

Every sector carries its own number in the first audio sample, so the emulator can tell exactly which
sectors reach the audio processor, and spot skips, repeats and silence.
"""
import struct
from periph import OutDMA, DSPReq
from rpsim import RP

R0 = 0x307F0000                 # variables of the patch
FIFO_IN, FIFO_OUT = R0 + 0x381C, R0 + 0x3820
SAFE_ON, SAFE_TEXT = R0 + 0xB84, R0 + 0xB90
RING_IN, RING_OUT, RING_LEN = 0x3005DA68, 0x3005DA74, 2400
RING_MEM, SLOT = 0x30065A28, 2352
TIME = 85 / 45                  # emulator ticks per millisecond of the real player in USB mode


def block(tag):
    """One compressed sector: silence, except for the first left/right sample that holds the number."""
    bits = '00'
    for v in (tag >> 16, tag & 0xFFFF):
        v = v - 65536 if v > 32767 else v
        u = ((v << 1) ^ (v >> 31)) & 0x1FFFF
        bits += '00'
        for j, n in enumerate((74, 73) * 4):
            k = 12 if tag and not j else 0
            bits += format(k, '05b')
            for i in range(n):
                x = u if not i and not j else 0
                bits += '0' * (x >> k) + '1' + (format(x & (1 << k) - 1, '0%db' % k) if k else '')
    bits += '0' * (-len(bits) % 8)
    return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits), 8))


SILENCE = block(0)


class UsbDisc:
    def __init__(s, c, tracks_sec=(180, 200, 150), rate=105):
        """rate = sectors per second the link can carry (75 are needed at normal speed)."""
        s.c, s.rate = c, rate / TIME
        s.starts, t = [], 0
        for d in tracks_sec:
            s.starts.append(t); t += d * 75
        s.lead_out = t
        s.on = False; s.lba = s.seq = s.seen = 0; s.hold = 0; s.credit = 0.0
        s.stick = None                              # None: status not sent yet; 1 present, 0 removed
        s.starved = 0; s.heard = []; s._last = None
        s.rp = RP(c)
        c.odma = OutDMA(c, 176.4 / TIME)
        c.dspreq = DSPReq(c, c.gpi, c.odma)
        c.devices += [c.odma, c.dspreq]
        poll = c.dspreq.poll

        def request(c):                             # empty ring: the DSP waits, and the wait is counted
            w, r = c.r32(RING_IN), c.r32(RING_OUT)
            if w <= RING_LEN and r < RING_LEN and ((w - r) % RING_LEN < 2 or (w - r) % RING_LEN > 1300):
                s.starved += 1; return
            poll(c)
        c.dspreq.poll = request
        wdcr = c.odma.wdcr

        def to_dsp(a, sz, v):                       # block handed to the DSP: read the sector number back
            wdcr(a, sz, v)
            if v & 0x40000000:
                o = c.odma.src - RING_MEM; k = o // SLOT
                if 0 <= o < RING_LEN * SLOT and k != s._last:
                    s._last = k
                    s.heard.append((c.ticks, struct.unpack('>I', bytes(c.uc.mem_read(RING_MEM + k * SLOT, 4)))[0] - 1))
        c.wr_handlers[c.odma.BASE + 8] = to_dsp

    def enter(s, go):
        """Handshake and USB mode, then the table of contents. Call it with the player already started."""
        c = s.c
        c.on_tick.append(lambda c: s.rp.poll())
        go(c, 400); s.rp.send(0x80, b'\x01\x02'); go(c, 100); s.rp.send(0x83, b'\x01'); go(c, 500)
        c.on_tick.append(s._pump)
        toc = bytes([len(s.starts)]) + struct.pack('<I', s.lead_out) + b''.join(struct.pack('<I', x)[:3] for x in s.starts)
        s.rp.send(0x85, toc)

    def _gap(s, lba): return any(0 < x - lba <= 76 for x in s.starts[1:])

    def _pump(s, c):
        for _, kind, p in s.rp.frames[s.seen:]:     # requests of the virtual drive
            if kind == 4:
                if p[0] == 3:
                    s.lba = struct.unpack('<I', p[1:5])[0]; s.on = True; s.hold = c.ticks + 30
                if p[0] == 1: s.on = True
        s.seen = len(s.rp.frames)
        if s.stick is not None and c.ticks % 100 == 0: s.rp.send(0x8A, bytes([s.stick]))
        s.credit = min(s.credit + s.rate / 1000, 4)
        gap = s._gap(s.lba)
        if (s.on and s.stick != 0 and c.ticks >= s.hold and (s.credit >= 1 or gap) and s.fifo() < 186
                and s.lba < s.lead_out and len(c.u1.rx) < 4000):
            s.credit -= 0.07 if gap else 1
            s.rp.send(0xA2, struct.pack('<HI', s.seq & 0xFFFF, s.lba) + (SILENCE if gap else block(s.lba + 1)))
            s.seq += 1; s.lba += 1

    def fifo(s): return (s.c.r32(FIFO_IN) - s.c.r32(FIFO_OUT)) & 0xFFFF
    def buffered(s):
        """Seconds of audio already inside the player."""
        n = (s.c.r32(RING_IN) - s.c.r32(RING_OUT)) % RING_LEN
        return ((n if n < RING_LEN - 100 else 0) + s.fifo()) / 75       # just emptied: the write index is behind the read index

    def safe_text(s):
        return bytes(s.c.uc.mem_read(SAFE_TEXT, 10)).decode('latin1').strip('\0 ') if s.c.r32(SAFE_ON) else ''

    def jumps(s):
        """Discontinuities between audible sectors, as (from, to). Silence is not counted."""
        v = [x for _, x in s.heard]
        return [(a, b) for a, b in zip(v, v[1:]) if b != a + 1 and a >= 0 and b >= 0]
