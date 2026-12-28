from unicorn import *
from unicorn.m68k_const import *
"""Modelli minimi delle periferiche SCF5249 usate dal firmware CDJ-200."""
import collections
MB, MB2 = 0x40000000, 0x80000000

class QSPI:
    def __init__(s, c):
        s.c = c; s.ram = [0]*0x30; s.qar = 0; s.log = []; s.dev = None
        c.wr_handlers[MB+0x410] = lambda a,sz,v: setattr(s, 'qar', v & 0x3f)
        c.wr_handlers[MB+0x414] = s.wqdr
        c.rd_handlers[MB+0x414] = s.rqdr
        c.wr_handlers[MB+0x404] = s.wdly
        c.rd_handlers[MB+0x404] = lambda a,sz: c.regs.get(MB+0x404,0) & 0x7fff
    def wqdr(s, a, sz, v):
        if s.qar < 0x30: s.ram[s.qar] = v & 0xffff
        s.qar = (s.qar + 1) & 0x3f
    def rqdr(s, a, sz):
        v = s.ram[s.qar] if s.qar < 0x30 else 0
        s.qar = (s.qar + 1) & 0x3f; return v
    def wdly(s, a, sz, v):
        if not v & 0x8000: return
        qwr = s.c.regs.get(MB+0x408, 0)
        endq = (qwr >> 8) & 0xf; newq = qwr & 0xf
        n = endq - newq + 1
        cs = s.c.regs.get(MB2+0x04, 0)
        tx = [s.ram[newq+i] for i in range(n)]
        rx = s.dev(tx, cs) if s.dev else [0xff]*n
        for i in range(n): s.ram[0x10+newq+i] = rx[i] & 0xffff
        s.log.append((cs, tx, rx))
        s.c.regs[MB+0x40C] = s.c.regs.get(MB+0x40C,0) | 1   # SPIF

class UART:
    """UART ColdFire (UART0 a MBAR+0x1C0, UART1 a MBAR+0x200)."""
    def __init__(s, c, base, name):
        s.c = c; s.b = base; s.name = name
        s.rx = collections.deque(); s.tx = bytearray(); s.txlog = []
        c.rd_handlers[base+0x04] = s.rsr       # USR
        c.rd_handlers[base+0x0C] = s.rrb       # URB
        c.wr_handlers[base+0x0C] = s.wtb       # UTB
        c.rd_handlers[base+0x14] = s.risr      # UISR
    def rsr(s, a, sz):
        return 0x0C | (1 if s.rx else 0)      # TxEMP|TxRDY|RxRDY
    def rrb(s, a, sz):
        return s.rx.popleft() if s.rx else 0
    def wtb(s, a, sz, v):
        s.tx.append(v & 0xff)
    def risr(s, a, sz):
        return 0x01 | (0x02 if s.rx else 0)   # TxRDY | RxRDY/FFULL
    def irq_pending(s):
        imr = s.c.regs.get(s.b+0x14, 0)
        return (imr & 0x02 and s.rx) or (imr & 0x01)

class UARTDev:
    """Collega un UART al ciclo: genera l'interrupt RX quando ci sono byte e il ricevitore e' abilitato."""
    def __init__(s, u, src): s.u = u; s.src = src
    def poll(s, c):
        from core import raise_src
        imr = c.regs.get(s.u.b + 0x14, 0)
        if (s.u.rx and imr & 0x02) or imr & 0x01:
            raise_src(c, s.src)

class Panel:
    """Microcontrollore del display simulato: manda i pacchetti tasti, decodifica i record LED/testo."""
    def __init__(s, c, u, period=2):
        s.c = c; s.u = u; s.keys = [0, 0, 0]; s.mode = 0x00; s.period = period
        s.tap = None; s.jog = [0, 0, 0]; s.slider = [0x02, 0x00, 0x00]; s.seq = 0
        s.rec = {}; s.rec_hist = []; s._rxbuf = bytearray(); s.cnt = 0; s.extra = []
    def packet(s, t, b1, b2, b3):
        p = [t, b1, b2, b3]; sm = sum(p) & 0xffff
        return bytes(p + [sm & 0xff, sm >> 8])
    def poll(s, c):
        # decodifica i record in uscita (7 byte: 0x81+n, 5 dati, checksum)
        if s.u.tx:
            if s.tap: s.tap('A', bytes(s.u.tx))
            s._rxbuf += s.u.tx; s.u.tx.clear()
            while len(s._rxbuf) >= 7:
                if not 0x81 <= s._rxbuf[0] <= 0x8f: del s._rxbuf[0]; continue
                r = bytes(s._rxbuf[:7]); del s._rxbuf[:7]
                n = r[0] - 0x81
                if s.rec.get(n) != r[1:6]:
                    s.rec_hist.append((c.ticks, n, r[1:6]))
                s.rec[n] = r[1:6]
    def tick(s, c):
        s.cnt += 1
        if s.cnt % s.period or s.u.rx: return
        if s.extra: s.u.rx.extend(s.extra.pop(0)); return
        t = s.seq % 3; s.seq += 1
        p = s.packet(0x15 | s.mode, *s.keys) if t == 0 else s.packet(0x16, *s.jog) if t == 1 else s.packet(0x17, *s.slider)
        if s.tap: s.tap('B', p)
        s.u.rx.extend(p)
    def bit(s, rec, byte, bit):
        r = s.rec.get(rec); return None if r is None else (r[byte] >> bit) & 1

def tmr_period(regs, base):
    """Periodo del timer in clock di bus (None se fermo)."""
    tmr = regs.get(base, 0)
    if not tmr & 1: return None
    pre = (tmr >> 8) & 0xff; clk = (tmr >> 1) & 3
    div = {1: 1, 2: 16}.get(clk)
    if div is None: return None
    return div * (pre + 1) * (regs.get(base + 4, 0xffff) + 1)

class Timer1:
    """Timer 1: interrupt periodico (stepper slitta) e contatore TCN leggibile (misure di periodo)."""
    def __init__(s, c):
        s.acc = 0; s.c = c; s.t0 = 0.0; s.pend = False
        c.rd_handlers[MB + 0x18c] = s.rtcn
        c.wr_handlers[MB + 0x18c] = lambda a, sz, v: s.reset()
        c.wr_handlers[MB + 0x180] = lambda a, sz, v: s.reset()
    def p0(s): return tmr_period(s.c.regs, MB + 0x140) or 60368
    def reset(s): s.t0 = s.c.now_ticks(); s.acc = 0; s.pend = False
    def rtcn(s, a, sz):
        tmr = s.c.regs.get(MB + 0x180, 0)
        if not tmr & 1: return 0
        pre = (tmr >> 8) & 0xff; clk = (tmr >> 1) & 3
        div = {1: 1, 2: 16}.get(clk, 16) * (pre + 1)
        bus = (s.c.now_ticks() - s.t0) * s.p0()
        return int(bus / div) & 0xffff
    def poll(s, c):
        from core import raise_src
        p1 = tmr_period(c.regs, MB + 0x180)
        if not p1 or not c.regs.get(MB + 0x180, 0) & 0x10: s.acc = 0; return
        s.acc += s.p0() * c.chunk / c.ipt
        while s.acc >= p1:
            s.acc -= p1; s.pend = True
        if s.pend and raise_src(c, 't1'): s.pend = False

class ADC:
    """Convertitore A/D del 5249 (MBAR2+0x402 config, +0x406 valore). Interrupt vettore 0x7F."""
    def __init__(s, c, value=0x800, level=3):
        s.c = c; s.value = value; s.level = level; s.pending = False
        c.wr_handlers[MB2 + 0x402] = s.wcfg
        c.rd_handlers[MB2 + 0x406] = lambda a, sz: s.value
    def wcfg(s, a, sz, v):
        if v & 0x40: s.pending = True
    def poll(s, c):
        if s.pending and c.irq(0x7f, s.level): s.pending = False

class GPIO:
    """GPIO del 5249: gruppo 0 (lettura 0x80000000, uscita +4, abilitazione +8),
    gruppo 1 (lettura 0x800000b0, uscita +4, abilitazione +8). Gli ingressi esterni
    sono ext[0], ext[1] (32 bit) piu' eventuali funzioni che forniscono bit dinamici."""
    def __init__(s, c):
        s.c = c; s.ext = [0, 0]; s.dyn = [[], []]; s.watch = []; s.force = [0, 0]
        for g, base in ((0, MB2 + 0x00), (1, MB2 + 0xb0)):
            c.rd_ranges.append((base, base + 4, lambda a, sz, g=g, base=base: s._rd(g, base, a, sz)))
            c.wr_ranges.append((base + 4, base + 8, lambda a, sz, v, g=g: s._out(g)))
        s.last = [0, 0]
    def out(s, g): return s.c.io32(MB2 + (0x04 if g == 0 else 0xb4))
    def en(s, g): return s.c.io32(MB2 + (0x08 if g == 0 else 0xb8))
    def value(s, g):
        ext = s.ext[g]
        for f in s.dyn[g]: ext = f(ext)
        en = s.en(g) & ~s.force[g]
        return (s.out(g) & en) | (ext & ~en & 0xffffffff)
    def _rd(s, g, base, a, sz):
        v = s.value(g).to_bytes(4, 'big')
        o = a - base
        return int.from_bytes(v[o:o + sz], 'big')
    def _out(s, g):
        new = s.out(g)
        if new != s.last[g]:
            old = s.last[g]; s.last[g] = new
            for f in s.watch: f(g, old, new)


class Tray:
    """Meccanica del vassoio: interruttore su GPIO0 bit 30 (0x80000000 bit 6).
    Chiusura (0x80000005 bit 3 e 0x80000006 bit 1 alti, 0x800000b4 bit 1 basso):
    l'interruttore va 1 -> 0 -> 1 come si aspetta la macchina a stati 0x81..0x87."""
    BIT = 1 << 30
    def __init__(s, c, t1=30, t2=60):
        s.c = c; s.t = 0; s.t1 = t1; s.t2 = t2; s.state = 1
        c.gpio.force[0] |= s.BIT; c.gpio.ext[0] |= s.BIT
        s.last_tick = -1
    def poll(s, c):
        if c.ticks == s.last_tick: return
        s.last_tick = c.ticks
        o0 = c.gpio.out(0); o1 = c.gpio.out(1)
        closing = (o0 >> 19) & 1 and (o0 >> 9) & 1 and not (o1 >> 17) & 1
        s.t = s.t + 1 if closing else 0
        v = 0 if s.t1 <= s.t < s.t2 else 1
        c.gpio.ext[0] = (c.gpio.ext[0] & ~s.BIT) | (v << 30)


class Sled:
    """Slitta: motore passo-passo mosso dall'interrupt del timer 1 (0x3000e794).
    Direzione = 0x3005d7e9 (1 = verso il fine corsa interno durante l'azzeramento). Fine corsa interno: GPIO0 bit 31
    (0x80000000 bit 7), 1 = premuto quando pos <= 0."""
    BIT = 1 << 31
    ISR = 0x3000e794
    def __init__(s, c, pos=300):
        s.c = c; s.pos = pos; s.steps = 0
        c.gpio.force[0] |= s.BIT
        c.uc.hook_add(UC_HOOK_CODE, s._step, begin=s.ISR, end=s.ISR)
        s.poll(c)
    def _step(s, uc, a, sz, ud):
        s.steps += 1
        s.pos += -1 if s.c.r8(0x3005d7e9) else 1
        if s.pos < -20: s.pos = -20
        s.poll(s.c)
    def poll(s, c):
        c.gpio.ext[0] = (c.gpio.ext[0] & ~s.BIT) | (s.BIT if s.pos <= 0 else 0)


class GPI:
    """Interrupt secondari del 5249 (MBAR2): stato 0x800000c0 (scrivere 1 cancella),
    abilitazione 0x800000c4. vec: bit di stato -> vettore."""
    VEC = {1: 0x61, 10: 0x62, 11: 0x63}
    def __init__(s, c, level=4):
        s.c = c; s.level = level
        c.wr_handlers[MB2 + 0xc0] = s.wclr
        s.stat = 0
        c.rd_ranges.append((MB2 + 0xc0, MB2 + 0xc4, lambda a, sz: int.from_bytes(s.stat.to_bytes(4, 'big')[a - (MB2 + 0xc0):a - (MB2 + 0xc0) + sz], 'big')))
    def wclr(s, a, sz, v):
        if sz == 4: s.stat &= ~v
    def set(s, bit): s.stat |= 1 << bit
    def poll(s, c):
        en = c.io32(MB2 + 0xc4)
        for bit, vec in s.VEC.items():
            if s.stat & en & (1 << bit):
                if c.irq(vec, s.level): return

class Spindle:
    """Segnale di velocita' del mandrino: impulsi sul GPI bit 1 (vettore 0x61),
    livello su 0x80000003 bit 1. period = tick di timer0 tra due impulsi."""
    def __init__(s, c, gpi, period=3.0):
        s.c = c; s.gpi = gpi; s.period = period; s.next = 0; s.on = True
        c.gpio.ext[0] |= 2
    def poll(s, c):
        if not s.on: return
        t = c.now_ticks()
        if t >= s.next:
            s.next = t + s.period
            s.gpi.set(1)

class AudioDMA:
    """DMA0 del 5249 usato per l'audio del CD: sorgente FIFO dell'interfaccia audio (0x80000074),
    destinazione nel buffer ad anello in SDRAM, BCR = byte (2352 per settore). Avanza di un settore
    a ogni frame di subcode (chiamato dal generatore SCOR), cosi' il conteggio resta allineato al subcode."""
    SAR, DAR, DCR, BCR, DSR = MB + 0x300, MB + 0x304, MB + 0x308, MB + 0x30c, MB + 0x310
    def __init__(s, c):
        s.c = c; s.active = False; s.dar = 0; s.left = 0; s.sectors = 0; s.phase = 0.0
        c.wr_handlers[s.DCR] = s.wdcr
        c.rd_handlers[s.BCR] = lambda a, sz: s.left & ((1 << (8 * sz)) - 1) if sz == 4 else s.left & 0xffffff
        c.rd_handlers[s.DSR] = lambda a, sz: (0 if s.left else 1) | (2 if s.active and s.left else 0)
        c.wr_handlers[s.DSR] = lambda a, sz, v: None
    def wdcr(s, a, sz, v):
        if v & 0x40000000:                          # EEXT: parte con le richieste della FIFO audio
            s.dar = s.c.io32(s.DAR); s.left = s.c.io32(s.BCR) & 0xffffff; s.active = True
        else:
            s.active = False
    def sector(s, src=None):
        """Un settore audio (2352 byte) arriva dalla FIFO."""
        if not s.active or s.left <= 0: return
        n = min(2352, s.left)
        if src is None:
            import math
            buf = bytearray()
            for i in range(n // 4):
                v = int(8000 * math.sin(s.phase)); s.phase += 2 * math.pi * 440 / 44100
                buf += (v & 0xffff).to_bytes(2, 'big') * 2
            src = bytes(buf)
        try: s.c.uc.mem_write(s.dar, src[:n])
        except Exception: pass
        s.dar += n; s.left -= n; s.sectors += 1
        if s.left <= 0: s.active = False

class OutDMA:
    """DMA1 (MBAR+0x340): dal buffer audio alla FIFO di uscita verso il DSP (0x80000074).
    Consuma BCR byte a 176,4 byte per tick (44,1 kHz stereo 16 bit), poi DONE e interrupt (vettore 0x82)."""
    BASE = MB + 0x340
    def __init__(s, c, rate=176.4):
        s.c = c; s.rate = rate; s.active = False; s.left = 0; s.t = 0; s.pend = False; s.bytes = 0; s.log = []
        b = s.BASE
        c.wr_handlers[b + 8] = s.wdcr
        c.rd_handlers[b + 0xc] = lambda a, sz: int(s.remaining())
        c.rd_handlers[b + 0x10] = lambda a, sz: (0 if s.remaining() else 1) | (2 if s.active else 0)
        c.wr_handlers[b + 0x10] = lambda a, sz, v: None
    def remaining(s):
        if not s.active: return 0
        return max(0, s.left - (s.c.now_ticks() - s.t) * s.rate)
    def wdcr(s, a, sz, v):
        if v & 0x40000000:
            s.left = s.c.io32(s.BASE + 0xc) & 0xffffff; s.t = s.c.now_ticks(); s.active = True
            s.src = s.c.io32(s.BASE)
        else:
            s.active = False
    def poll(s, c):
        from core import raise_src
        if s.active and s.remaining() <= 0:
            s.active = False; s.pend = True; s.bytes += s.left
            s.log.append((c.ticks, hex(s.src), s.left))
            if len(s.log) > 500: del s.log[:100]
        if s.pend and raise_src(c, 'dma1'): s.pend = False


class DSPReq:
    """Richiesta dati del DSP56367: quando l'uscita DMA1 e' ferma, dopo 'delay' tick alza il GPI bit 10
    (vettore 0x62) e tiene basso 0x80000003 bit 2 (= pronto a ricevere)."""
    def __init__(s, c, gpi, odma, delay=0.05):
        s.c = c; s.gpi = gpi; s.odma = odma; s.delay = delay; s.idle_since = None; s.reqs = 0
    def poll(s, c):
        if not (c.io32(MB2 + 0xc4) >> 10) & 1: return
        if s.odma.active or (s.gpi.stat >> 10) & 1: s.idle_since = None; return
        t = c.now_ticks()
        if s.idle_since is None: s.idle_since = t; return
        if t - s.idle_since >= s.delay:
            s.gpi.set(10); s.reqs += 1; s.idle_since = None
