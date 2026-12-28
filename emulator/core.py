"""CPU (ColdFire V4e in Unicorn), memory map, interrupts and the tick loop."""
import struct, sys, collections
from unicorn import *
from unicorn.m68k_const import *
import os
HERE = os.path.dirname(os.path.abspath(__file__))

class CDJ:
    def __init__(s, img, trace_mmio=False):
        s.img = bytearray(img)
        s.uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, cpu=UC_CPU_M68K_CFV4E)
        u = s.uc
        u.mem_map(0, 0x200000)                    # flash CS0
        u.mem_write(0, b'\xff' * 0x200000)                # flash vuota = 0xFF
        u.mem_write(0, bytes(s.img))
        for o in (0x60,0x6a,0x74,0x7e): u.mem_write(o, b'\x4e\x71\x4e\x71')  # movec MBAR/RAMBAR: non emulati
        u.mem_map(0x10000000, 0x20000)            # SRAM
        u.mem_map(0x30000000, 0x1000000)          # SDRAM 16MB
        s.regs = {}                               # MMIO shadow: addr->value
        s.log = collections.Counter()
        s.trace_mmio = trace_mmio
        s.unk = collections.Counter()
        s.rd_handlers = {}; s.wr_handlers = {}
        s.io = {0x40000000: bytearray(0x1000), 0x80000000: bytearray(0x1000), 0xC0000000: bytearray(0x10000)}
        s.rd_ranges = []; s.wr_ranges = []   # (lo, hi, fn)
        for base in (0x40000000, 0x80000000):
            u.mmio_map(base, 0x1000, s._rd, base, s._wr, base)
        u.mmio_map(0xC0000000, 0x10000, s._rd, 0xC0000000, s._wr, 0xC0000000)
        u.hook_add(UC_HOOK_MEM_UNMAPPED, s._unmapped)
        u.hook_add(UC_HOOK_INTR, s._intr)
        s.stop_reason = None
        s.devices = []; s.ticks = 0; s.t0_pending = False
        s.budget = 0; s.used = 0; s.sub = 0; s.ipt = 20000; s.chunk = 2000
        u.hook_add(UC_HOOK_BLOCK, s._blk)
    def _rd(s, uc, off, size, base):
        a = base + off
        h = s.rd_handlers.get(a)
        if h: v = h(a, size)
        else:
            for lo, hi, fn in s.rd_ranges:
                if lo <= a < hi: v = fn(a, size); break
            else:
                v = int.from_bytes(s.io[base][off:off + size], 'big')
        if s.trace_mmio: print('R%d %08x -> %x @pc %08x' % (size, a, v, uc.reg_read(UC_M68K_REG_PC)))
        s.unk[('R', a)] += 1
        return v & ((1 << (8*size)) - 1)
    def _wr(s, uc, off, size, v, base):
        a = base + off
        s.regs[a] = v
        s.io[base][off:off + size] = (v & ((1 << (8 * size)) - 1)).to_bytes(size, 'big')
        h = s.wr_handlers.get(a)
        if h: h(a, size, v)
        for lo, hi, fn in s.wr_ranges:
            if lo <= a < hi: fn(a, size, v)
        if s.trace_mmio: print('W%d %08x <- %x @pc %08x' % (size, a, v, uc.reg_read(UC_M68K_REG_PC)))
        s.unk[('W', a)] += 1
    def _unmapped(s, uc, acc, addr, size, val, ud):
        print('UNMAPPED acc=%d addr=%08x pc=%08x' % (acc, addr, uc.reg_read(UC_M68K_REG_PC)))
        return False
    def _blk(s, uc, addr, size, ud):
        # fermate solo all'inizio di un blocco: li' i flag CCR sono gia' salvati nello stato CPU
        s.used += (size >> 1) or 1
        if s.budget and s.used >= s.budget:
            s.budget = 0; uc.emu_stop()
    def step(s, n):
        s.used = 0; s.budget = n
        s.uc.emu_start(s.pc, 0xFFFFFFFF)
        s.budget = 0
        return s.used
    def _intr(s, uc, n, ud):
        if n == 256:                      # RTE: Unicorn non lo esegue, lo faccio io (formato ColdFire)
            sp = uc.reg_read(UC_M68K_REG_A7)
            fw = s.r32(sp); pc = s.r32(sp + 4)
            fmt = (fw >> 28) & 0xF
            uc.reg_write(UC_M68K_REG_A7, sp + 8 + (fmt - 4))
            uc.reg_write(UC_M68K_REG_SR, fw & 0xFFFF)
            uc.reg_write(UC_M68K_REG_PC, pc)
            return
        s.stop_reason = ('exc', n, uc.reg_read(UC_M68K_REG_PC))
        uc.emu_stop()
    TRAMP = 0x30FFF000
    def irq(s, vector, level):
        """Entra in un interrupt. Il frame lo costruisce la CPU con un trampolino, perche'
        Unicorn non restituisce i flag CCR corretti in lettura."""
        u = s.uc
        pc = u.reg_read(UC_M68K_REG_PC)
        if s.TRAMP <= pc < s.TRAMP + 0x40: return False      # trampolino in corso
        w = s.r16(pc)                                        # salto o Scc condizionato: i flag del confronto prima di un rts / jsr andrebbero persi
        if w >> 12 == 6 and w >> 8 & 15 > 1 or w & 0xF0F8 == 0x50C0: return False   # resta in attesa: un'istruzione dopo
        sr = u.reg_read(UC_M68K_REG_SR)                      # IPL e S sono affidabili
        if level < 7 and level <= ((sr >> 8) & 7): return False
        handler = s.r32(0x30000000 + vector * 4)
        newsr = (sr & 0xF8FF & ~0x8000) | 0x2000 | (level << 8)
        code = (struct.pack('>HI', 0x4879, pc) +            # pea    pc
                struct.pack('>H', 0x598F) +                  # subq.l #4,a7
                struct.pack('>HH', 0x4FEF, 0xFFFC) +         # lea    -4(a7),a7
                struct.pack('>HH', 0x48D7, 0x0001) +         # movem.l d0,(a7)
                struct.pack('>H', 0x40C0) +                  # move.w sr,d0
                struct.pack('>HI', 0x0280, 0xFFFF) +         # andi.l #$ffff,d0
                struct.pack('>HI', 0x0080, (4 << 28) | (vector << 18)) +  # ori.l fmt|vec,d0
                struct.pack('>HH', 0x2F40, 0x0004) +         # move.l d0,4(a7)
                struct.pack('>HH', 0x4CD7, 0x0001) +         # movem.l (a7),d0
                struct.pack('>HH', 0x4FEF, 0x0004) +         # lea    4(a7),a7
                struct.pack('>HH', 0x46FC, newsr) +          # move.w #newsr,sr
                struct.pack('>HI', 0x4EF9, handler))         # jmp    handler
        assert u.reg_read(UC_M68K_REG_A7) & 3 == 0
        u.mem_write(s.TRAMP, code)
        u.ctl_remove_cache(s.TRAMP, s.TRAMP + 0x40)
        u.reg_write(UC_M68K_REG_PC, s.TRAMP)
        return True
    def io32(s, a):
        base = a & 0xFFFF0000 if a >= 0xC0000000 else a & 0xFFFFF000
        return int.from_bytes(s.io[base][a - base:a - base + 4], 'big')
    def now_ticks(s):
        """Tempo emulato in tick di timer 0 (frazionario)."""
        return s.ticks + s.sub / s.ipt
    def r8(s, a): return s.uc.mem_read(a, 1)[0]
    def r16(s, a): return struct.unpack('>H', s.uc.mem_read(a, 2))[0]
    def r32(s, a): return struct.unpack('>I', s.uc.mem_read(a, 4))[0]
    def w8(s, a, v): s.uc.mem_write(a, bytes([v & 0xff]))
    def w32(s, a, v): s.uc.mem_write(a, struct.pack('>I', v & 0xffffffff))
    @property
    def pc(s): return s.uc.reg_read(UC_M68K_REG_PC)

def boot(c, count=3000000, until=0xFFFFFFFF, start=0x1c):
    c.uc.reg_write(UC_M68K_REG_SR, 0x2700)
    c.uc.emu_start(start, until, count=count)

IMR = 0x40000044
SRC = {'swt':8,'t0':9,'t1':10,'i2c':11,'u0':12,'u1':13,'dma0':14,'dma1':15,'dma2':16,'dma3':17,'qspi':18}
ICR_OFF = {'swt':0x4c,'t0':0x4d,'t1':0x4e,'i2c':0x4f,'u0':0x50,'u1':0x51,'dma0':0x52,'dma1':0x53,'dma2':0x54,'dma3':0x55,'qspi':0x56}
VEC_REG = {'u0':0x400001f0,'u1':0x40000230,'dma0':0x40000314,'dma1':0x40000354,'dma2':0x40000394,'dma3':0x400003d4}

def raise_src(c, name):
    """Consegna l'interrupt di una sorgente interna se non mascherata."""
    imr = c.regs.get(IMR, 0xffffffff)
    if imr & (1 << SRC[name]): return False
    icr = c.regs.get(0x40000000 + ICR_OFF[name], 0)
    lvl = (icr >> 2) & 7
    if lvl == 0: return False
    vec = 24 + lvl if icr & 0x80 else c.regs.get(VEC_REG.get(name, 0), 15)
    return c.irq(vec, lvl)

def run(c, ticks, ipt=None, chunk=2000, on_tick=None, stop_pc=None):
    ipt = ipt or getattr(c, 'ipt_cfg', 20000)
    c.ipt = ipt; c.chunk = chunk
    """Esegue 'ticks' tick di sistema (timer0) con ipt istruzioni per tick."""
    for t in range(ticks):
        n = 0
        while n < ipt:
            c.sub = n
            n += c.step(chunk)
            c.sub = n
            if c.stop_reason: return c.stop_reason
            if c.t0_pending and raise_src(c, 't0'): c.t0_pending = False
            for dev in c.devices: dev.poll(c)
            if c.stop_reason: return c.stop_reason
        c.ticks += 1
        c.t0_pending = True
        if on_tick: on_tick(c)
    return None
