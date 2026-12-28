"""Bus del servo DYW1743 (parallelo a 4 bit su GPIO) e modello del servo con disco virtuale.
CS  = GPIO0 bit 25 (0x80000004 bit 1), attivo basso
STB = GPIO1 bit 14 (0x800000b6 bit 6), attivo basso
D3..D0 = GPIO0 bit 16..13; direzione da GPIO0 enable.
Il master scrive il nibble dopo il fronte di discesa e il servo lo campiona sulla salita;
in lettura il servo presenta il nibble sulla discesa.
Comandi: un byte 0x80..0xFF = scrittura registro (seguono 1 o 2 byte);
un nibble 0x0..0x7 = lettura: 1 stato (byte, nibble alto: b4 fuoco ok, b5 ?, b6 Q pronto, b7 ?),
0 subcode (nibble flag, b3 = Q valido, poi 10 byte Q), 2 lettura misura (2 byte), 5 occupato (byte, b7),
6/7 contatori (byte), 3 nibble + 64 byte."""
CS_BIT = 1 << 25; STB_BIT = 1 << 14; DMASK = 0x1e000

def bcd(n): return ((n // 10) << 4) | (n % 10)
def msf(lba):
    lba = max(lba, 0); return lba // 4500, (lba // 75) % 60, lba % 75

class ServoBus:
    def __init__(s, c, model):
        s.c = c; s.m = model; s.g = c.gpio; model.bus = s; model.c = c
        s.active = False; s.nib = []; s.cmd = None; s.wr = []; s.rq = []; s.rd = []
        s.drive_nib = 0; s.log = []; s.keep = 4000
        s.g.watch.append(s._edge)
        s.g.dyn[0].append(lambda ext: (ext & ~DMASK) | (s.drive_nib << 13))
    def _end(s):
        if s.cmd is not None:
            rd = bytes(s.rd)
            s.log.append((s.c.ticks, s.cmd, bytes(s.wr), rd))
            if len(s.log) > s.keep: del s.log[:1000]
            s.m.end(s.cmd, bytes(s.wr), rd)
        s.active = False; s.nib = []; s.cmd = None; s.wr = []; s.rq = []; s.rd = []
    def _edge(s, g, old, new):
        if g == 0:
            if (old ^ new) & CS_BIT: s._end(); s.active = not (new & CS_BIT)
            return
        if not s.active: return
        writing = s.g.en(0) & DMASK == DMASK
        if (old & STB_BIT) and not (new & STB_BIT):          # discesa
            if not writing:
                if s.cmd is None:
                    s.cmd = (s.nib[0] << 4) if s.nib else 0
                    s.rq = list(s.m.read(s.cmd))
                n = s.rq.pop(0) if s.rq else 0
                s.drive_nib = n & 0xF; s.rd.append(n & 0xF)
        elif not (old & STB_BIT) and (new & STB_BIT):        # salita
            if writing:
                s.nib.append((s.g.out(0) >> 13) & 0xF)
                if len(s.nib) % 2 == 0 and len(s.nib) >= 2 and (s.nib[0] & 8):
                    b = (s.nib[-2] << 4) | s.nib[-1]
                    if s.cmd is None: s.cmd = b
                    else: s.wr.append(b)

def nibs(bs):
    out = []
    for b in bs: out += [b >> 4, b & 0xF]
    return out

class Disc:
    """CD audio virtuale: tracce in secondi; LBA 0 = 00:02:00 assoluto."""
    def __init__(s, tracks_sec=(180, 200, 150)):
        s.starts = []; t = 0
        for d in tracks_sec: s.starts.append(t); t += d * 75
        s.leadout = t
    def toc_frames(s):
        pts = [(0xA0, 1, 0, 0), (0xA1, len(s.starts), 0, 0), (0xA2,) + msf(s.leadout + 150)]
        for i, st in enumerate(s.starts): pts.append((bcd(i + 1),) + msf(st + 150))
        out = []
        for p in pts:
            for _ in range(3): out.append(p)
        return out
    def track_at(s, lba):
        n = 0
        for i, st in enumerate(s.starts):
            if lba >= st: n = i
        return n

class VServo:
    """Servo perfetto: fuoco e rotazione sempre agganciati; il pickup e' a 'lba'
    (negativo = lead-in con la TOC). Genera il subcode Q a ogni interrupt SCOR."""
    def __init__(s, disc=None):
        s.disc = disc or Disc(); s.regs = {}; s.lba = -950; s.status = 0xF0
        s.qflag = 0x8; s.toc = s.disc.toc_frames(); s.toc_i = 0; s.playing = True
        s.qlog = []; s.jumps = []
    def q_frame(s):
        if -150 <= s.lba < 0:                            # pregap traccia 1 (indice 0)
            return [0x01, 0x01, 0x00] + [bcd(x) for x in msf(-s.lba)] + [0] + [bcd(x) for x in msf(s.lba + 150)]
        if s.lba < -150:                                 # lead-in: TOC
            p = s.toc[s.toc_i % len(s.toc)]; s.toc_i += 1
            m, sc, f = msf(s.lba + 450000)
            return [0x01, 0x00, p[0], bcd(m % 100), bcd(sc), bcd(f), 0, bcd(p[1]), bcd(p[2]), bcd(p[3])]
        if s.lba >= s.disc.leadout:
            rel = s.lba - s.disc.leadout; am = msf(s.lba + 150)
            return [0x01, 0xAA, 0x01] + [bcd(x) for x in msf(rel)] + [0] + [bcd(x) for x in am]
        t = s.disc.track_at(s.lba); rel = s.lba - s.disc.starts[t]; am = msf(s.lba + 150)
        return [0x01, bcd(t + 1), 0x01] + [bcd(x) for x in msf(rel)] + [0] + [bcd(x) for x in am]
    def scor(s):
        """Chiamato a 75 Hz: avanza il pickup e prepara il frame Q."""
        if s.playing: s.lba += 1
        s.cur_q = s.q_frame()
    def read(s, cmd):
        if cmd == 0x10: return nibs([s.status])
        if cmd == 0x00:
            q = getattr(s, 'cur_q', None) or s.q_frame()
            s.qlog.append(bytes(q))
            if len(s.qlog) > 2000: del s.qlog[:500]
            return [s.qflag] + nibs(q)
        if cmd == 0x50: return nibs([0])
        if cmd == 0x20: return nibs([0, 0])
        if cmd in (0x60, 0x70): return nibs([0])
        if cmd == 0x30: return [0] + nibs([0] * 64)
        return [0] * 4
    # geometria coerente con il modello del firmware: r_um = sqrt(8010 * frame_assoluti + 655360000)
    @staticmethod
    def r_of(lba): return (8010 * (lba + 150) + 655360000) ** 0.5
    @staticmethod
    def lba_of(r): return round((r * r - 655360000) / 8010) - 150
    def sled_step(s, inward):
        s.lba = s.lba_of(s.r_of(s.lba) + (-1.536 if inward else 1.536))
    def jump(s, back, tracks=1):
        fpr = 2 * s.r_of(s.lba) * 1.6 / 8010          # frame per giro
        s.lba += round(-fpr * tracks if back else fpr * tracks)
        s.jumps.append((s.c.ticks, 'back' if back else 'fwd', s.lba))
    def teleport(s, why):
        """Ricerca semplificata: porta il pickup poco prima del bersaglio del firmware (0x3005d814,
        frame assoluti). Il firmware poi verifica la posizione col subcode e completa da solo."""
        tgt = s.c.r32(0x3005d814)
        if 0 < tgt < 100 * 4500:
            s.lba = tgt - 150 - 6; s.jumps.append((s.c.ticks, why, tgt))
    def end(s, cmd, wr, rd):
        if cmd >= 0x80 and wr: s.regs[cmd] = wr
        if cmd in (0xA0, 0xA1) and wr and wr[0]: s.jump(back=(cmd == 0xA1))   # A0 avanti, A1 indietro

class Scor:
    """Sincronismo subcode (SCOR) a 75 Hz. Il piedino (GPIO0 bit 3, 0x80000003 bit 3) va alto per un
    breve impulso; l'interrupt GPI bit 11 (vettore 0x63) arriva sul fronte di discesa, quando il
    piedino e' di nuovo basso (l'ISR scarta il frame se lo trova alto)."""
    PULSE = 0.25
    def __init__(s, c, gpi, servo, ticks_per_frame=1000 / 150, dma=None):   # lettura a 2x
        s.c = c; s.gpi = gpi; s.sv = servo; s.tpf = ticks_per_frame; s.next = 0; s.dma = dma
        s.t_pulse = -10; s.irq_due = None
        c.gpio.dyn[0].append(lambda ext: ext | 8 if c.now_ticks() - s.t_pulse < s.PULSE else ext & ~8)
    def poll(s, c):
        t = c.now_ticks()
        if t >= s.next:
            s.next = t + s.tpf; s.t_pulse = t
            s.sv.scor()
            if s.dma: s.dma.sector()
            s.irq_due = t + s.PULSE
        if s.irq_due is not None and t >= s.irq_due:
            s.irq_due = None; s.gpi.set(11)
