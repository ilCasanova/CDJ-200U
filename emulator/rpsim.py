"""Frames of the CN106 link, as the RP2350 sends and receives them."""
import binascii, struct
def crc16(b, c=0xffff):
    return binascii.crc_hqx(bytes(b), c)      # polynomial 0x1021
def frame(t, payload=b''):
    body = bytes([t]) + struct.pack('<H', len(payload)) + bytes(payload)
    return b'\xa5' + body + struct.pack('<H', crc16(body))
class RP:
    def __init__(s, c):
        s.c = c; s.buf = bytearray(); s.frames = []; s.bad = 0; s.junk = 0
    def poll(s):
        """estrae i frame trasmessi dal CDJ: lista di (tick, tipo, payload)"""
        s.buf += s.c.u1.tx; s.c.u1.tx.clear()
        while True:
            i = s.buf.find(0xa5)
            if i < 0: s.junk += len(s.buf); s.buf.clear(); return
            if i: s.junk += i; del s.buf[:i]
            if len(s.buf) < 4: return
            t, n = s.buf[1], struct.unpack('<H', s.buf[2:4])[0]
            if n > 2400: del s.buf[0]; s.bad += 1; continue
            if len(s.buf) < 6 + n: return
            body = bytes(s.buf[1:4 + n]); crc = struct.unpack('<H', s.buf[4 + n:6 + n])[0]
            if crc16(body) != crc: del s.buf[0]; s.bad += 1; continue
            s.frames.append((s.c.ticks, t, body[3:])); del s.buf[:6 + n]
    def send(s, t, payload=b''): s.c.u1.rx.extend(frame(t, payload))
    def of(s, t): return [f for f in s.frames if f[1] == t]
