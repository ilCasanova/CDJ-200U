"""CPU (ColdFire V4e in Unicorn), memory map, interrupts and the tick loop."""
import struct, sys, collections, ctypes, mmap
from unicorn import *
from unicorn.m68k_const import *
from unicorn.unicorn_py3.unicorn import uclib
import os
HERE = os.path.dirname(os.path.abspath(__file__))
FLUSH = 20000000                                  # instructions between two flushes of Unicorn's translated code: its 1 GB buffer never shrinks, and Unicorn 2.1.4 crashes when it is full
IDLE = 0x3005325c                                 # idle loop of the player's operating system: tst.l $3005dc34 / beq, 8 bytes that change nothing
_CODE = []
def _count_native(uc):
    """Counts instructions and stops at the start of a block, like CDJ._blk, in x64 machine code: a Python function called for every block took 80% of the time.
    S[0] = instructions counted, S[1] = limit (0 = none), S[2] = uc_emu_stop, S[3] = IDLE, S[4] = last block.
    From the second turn of the idle loop in a row it counts at once what it would count by turning up to the limit: same count, same PC, same flags.
    Returns None, and _blk is used instead, if this is not 64-bit Windows or if EMU_SLOW=1."""
    if os.name != 'nt' or 'AMD64' not in sys.version or os.environ.get('EMU_SLOW'): return None
    if not _CODE:
        code = bytes.fromhex(
            '4489c0' 'd1e8' '7502' 'ffc0'        # eax = max(size >> 1, 1)
            '490301'                              # add rax, [r9]            instructions counted
            '4d8b5108' '4d8b5920' '49895120'      # r10 = limit, r11 = previous block, [r9+32] = this block (rdx)
            '4d85d2' '7433'                       # no limit: end
            '4c39d0' '7d1f'                       # rax >= limit: stop
            '493b5118' '7528'                     # not IDLE: end
            '4c39da' '7523'                       # not in a row: end
            '4183f808' '751d'                     # not whole (8 bytes): end
            '4929c2' '4983c203' '4983e2fc' '4c01d0'   # rax += (limit - rax + 3) & ~3
            '498901' '49c7410800000000' '41ff6110'    # stop: write, limit = 0, jmp uc_emu_stop(uc)
            '498901' 'c3')                        # end: write, ret
        k = ctypes.windll.kernel32; k.VirtualAlloc.restype = ctypes.c_void_p; k.VirtualAlloc.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
        m = k.VirtualAlloc(None, 4096, 0x3000, 0x40)
        if not m: return None
        ctypes.memmove(m, code, len(code)); _CODE.append(m)
    S = (ctypes.c_int64 * 5)(0, 0, ctypes.cast(uclib.uc_emu_stop, ctypes.c_void_p).value, IDLE, 0)
    f = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64)(ctypes.cast(uclib.uc_hook_add, ctypes.c_void_p).value)
    h = ctypes.c_size_t(); e = f(uc._uch, ctypes.addressof(h), UC_HOOK_BLOCK, _CODE[0], ctypes.addressof(S), 1, 0)
    if e: raise UcError(e)
    return S

MRD = ctypes.CFUNCTYPE(ctypes.c_uint64, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint, ctypes.c_void_p)
MWR = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint, ctypes.c_uint64, ctypes.c_void_p)
def _mmio(s, base, n):
    """Same as Uc.mmio_map(base, n, s._rd, base, s._wr, base), without the library's two layers of Python functions at every access. An error stops the run and is raised again."""
    u, frd, fwr = s.uc, s._rd, s._wr
    def rd(h, off, size, ud):
        try: return frd(u, off, size, base)
        except Exception as x: u._hook_exception = x; u.emu_stop(); return 0
    def wr(h, off, size, v, ud):
        try: fwr(u, off, size, v, base)
        except Exception as x: u._hook_exception = x; u.emu_stop()
    r, w = MRD(rd), MWR(wr); f = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_size_t, MRD, ctypes.c_void_p, MWR, ctypes.c_void_p)(ctypes.cast(uclib.uc_mmio_map, ctypes.c_void_p).value)
    e = f(u._uch, base, n, r, None, w, None)
    if e: raise UcError(e)
    return r, w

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
        # 16 MB SDRAM in memory of our own: r8, r16 and r32 read it without going through Unicorn
        u._sd = mmap.mmap(-1, 0x1000000); u._buf = ctypes.c_char.from_buffer(u._sd); u.mem_map_ptr(0x30000000, 0x1000000, UC_PROT_ALL, ctypes.addressof(u._buf))
        # where SR sits in a saved context: the only word that follows it (see sr)
        u._ctx = u.context_save(); at = ctypes.cast(u._ctx.context, ctypes.c_void_p).value; found = set(range(0, 512, 4))
        for v in (0x2300, 0x2700, 0x2100):
            u.reg_write(UC_M68K_REG_SR, v); uclib.uc_context_save(u._uch, u._ctx.context)
            found = {o for o in found if ctypes.c_uint32.from_address(at + o).value & 0xFFE0 == v}
        if len(found) != 1: raise SystemExit('SR not found in the context of this version of Unicorn: use unicorn 2.1.4')
        u._srv = ctypes.c_uint32.from_address(at + found.pop())
        u._reg = ctypes.c_uint32(); u._preg = ctypes.byref(u._reg); u._ist = 0
        s.regs = {}                               # MMIO shadow: addr->value
        s.log = collections.Counter()
        s.trace_mmio = trace_mmio
        s.unk = collections.Counter()
        s.rd_handlers = {}; s.wr_handlers = {}
        s.io = {0x40000000: bytearray(0x1000), 0x80000000: bytearray(0x1000), 0xC0000000: bytearray(0x10000)}
        s.rd_ranges = []; s.wr_ranges = []   # (lo, hi, fn)
        u._mm = [_mmio(s, base, n) for base, n in ((0x40000000, 0x1000), (0x80000000, 0x1000), (0xC0000000, 0x10000))]
        u.hook_add(UC_HOOK_MEM_UNMAPPED, s._unmapped)
        u.hook_add(UC_HOOK_INTR, s._intr)
        s.stop_reason = None
        s.devices = []; s.ticks = 0; s.t0_pending = False
        s.budget = 0; s.used = 0; s.sub = 0; s.ipt = 20000; s.chunk = 2000
        u._count = _count_native(u)
        if u._count is None: u.hook_add(UC_HOOK_BLOCK, s._blk)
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
        u = s.uc; S = u._count
        if S is None:
            s.used = 0; s.budget = n
            u.emu_start(s.pc, 0xFFFFFFFF)
            s.budget = 0
        else:
            S[0] = 0; S[1] = n; S[4] = 0
            u._hook_exception = None
            e = uclib.uc_emu_start(u._uch, s.pc, 0xFFFFFFFF, 0, 0)
            if e: raise UcError(e)
            if u._hook_exception is not None: raise u._hook_exception
            S[1] = 0; s.used = S[0]
        u._ist += s.used
        if u._ist >= FLUSH: u._ist = 0; u.ctl_flush_tb()
        return s.used
    def _intr(s, uc, n, ud):
        if n == 256:                      # RTE: Unicorn non lo esegue, lo faccio io (formato ColdFire)
            sp = s.reg(UC_M68K_REG_A7)
            fw = s.r32(sp); pc = s.r32(sp + 4)
            fmt = (fw >> 28) & 0xF
            s.sreg(UC_M68K_REG_A7, sp + 8 + (fmt - 4))
            s.sreg(UC_M68K_REG_SR, fw & 0xFFFF)
            s.sreg(UC_M68K_REG_PC, pc)
            return
        s.stop_reason = ('exc', n, uc.reg_read(UC_M68K_REG_PC))
        uc.emu_stop()
    TRAMP = 0x30FF0000; TRN = 1024                 # 64-byte slots at the end of the SDRAM (the player has 8 MB): a trampoline already there is not written and translated again
    def irq(s, vector, level):
        """Entra in un interrupt. Il frame lo costruisce la CPU con un trampolino, perche'
        Unicorn non restituisce i flag CCR corretti in lettura."""
        u = s.uc
        pc = s.pc
        if s.TRAMP <= pc < 0x31000000: return False          # trampolino in corso
        w = s.r16(pc)                                        # salto o Scc condizionato: i flag del confronto prima di un rts / jsr andrebbero persi 
        if w >> 12 == 6 and w >> 8 & 15 > 1 or w & 0xF0F8 == 0x50C0: return False   # Resta in attesa: un'istruzione dopo
        sr = s.sr()                                          # IPL e S sono affidabili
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
        assert s.reg(UC_M68K_REG_A7) & 3 == 0
        t = s.TRAMP + ((pc >> 1) * 7 + vector * 31 + newsr) % s.TRN * 64
        if u._sd[t - 0x30000000:t - 0x30000000 + len(code)] != code:
            u.mem_write(t, code)
            u.ctl_remove_cache(t, t + 0x40)
        s.sreg(UC_M68K_REG_PC, t)
        return True
    def sr(s):
        """SR, for the interrupt level and S (not the flags). Use this and never reg_read(SR): in Unicorn 2.1.4 reading SR from outside
        breaks the flags that the program is about to use. A copy of the context leaves them alone."""
        u = s.uc; uclib.uc_context_save(u._uch, u._ctx.context); return u._srv.value
    def io32(s, a):
        base = a & 0xFFFF0000 if a >= 0xC0000000 else a & 0xFFFFF000
        return int.from_bytes(s.io[base][a - base:a - base + 4], 'big')
    def now_ticks(s):
        """Tempo emulato in tick di timer 0 (frazionario)."""
        return s.ticks + s.sub / s.ipt
    def r8(s, a): return s.uc._sd[a - 0x30000000] if 0x30000000 <= a < 0x31000000 else s.uc.mem_read(a, 1)[0]
    def r16(s, a):
        if 0x30000000 <= a < 0x30FFFFFF: a -= 0x30000000; return int.from_bytes(s.uc._sd[a:a + 2], 'big')
        return struct.unpack('>H', s.uc.mem_read(a, 2))[0]
    def r32(s, a):
        if 0x30000000 <= a < 0x30FFFFFD: a -= 0x30000000; return int.from_bytes(s.uc._sd[a:a + 4], 'big')
        return struct.unpack('>I', s.uc.mem_read(a, 4))[0]
    def w8(s, a, v): s.uc.mem_write(a, bytes([v & 0xff]))
    def w32(s, a, v): s.uc.mem_write(a, struct.pack('>I', v & 0xffffffff))
    @property
    def pc(s):
        u = s.uc
        if uclib.uc_reg_read(u._uch, UC_M68K_REG_PC, u._preg): raise UcError(1)
        return u._reg.value
    def reg(s, r): u = s.uc; uclib.uc_reg_read(u._uch, r, u._preg); return u._reg.value
    def sreg(s, r, v): u = s.uc; u._reg.value = v; uclib.uc_reg_write(u._uch, r, u._preg)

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
