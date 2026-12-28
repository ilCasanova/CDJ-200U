"""Assemblatore ColdFire (ISA_A) minimale per le patch del CDJ-200.
Sintassi Motorola semplificata, un'istruzione per riga, etichette 'nome:'.
Modi: d0-d7, a0-a7/sp, (aN), (aN)+, -(aN), d16(aN), $abs / simbolo (assoluto .l), #imm."""
import re, struct

SIZES = {'b': 1, 'w': 3, 'l': 2}          # codice dimensione di MOVE
CC = {'ra': 0, 'sr': 1, 'hi': 2, 'ls': 3, 'cc': 4, 'hs': 4, 'cs': 5, 'lo': 5, 'ne': 6, 'eq': 7,
      'vc': 8, 'vs': 9, 'pl': 10, 'mi': 11, 'ge': 12, 'lt': 13, 'gt': 14, 'le': 15}

class AsmError(Exception): pass

class Asm:
    def __init__(s, org, syms=None):
        s.org = org; s.code = bytearray(); s.labels = {}; s.fix = []; s.syms = dict(syms or {})
        s.line = ''
    # ---- valori ----
    def val(s, t):
        t = t.strip()
        expr = re.sub(r'\$([0-9a-fA-F]+)', lambda m: str(int(m.group(1), 16)), t)
        names = re.findall(r'[A-Za-z_][A-Za-z0-9_]*', expr)
        env = {}
        for n in names:
            if n in s.syms: env[n] = s.syms[n]
            elif n in s.labels: env[n] = s.labels[n]
            else: return None                       # da risolvere dopo
        return eval(expr, {'__builtins__': {}}, env)
    def pc(s): return s.org + len(s.code)
    def w16(s, v): s.code += struct.pack('>H', v & 0xffff)
    def w32(s, v): s.code += struct.pack('>I', v & 0xffffffff)
    # ---- indirizzamento ----
    def ea(s, t, size=4):
        """ritorna (mode, reg, estensioni[list of (kind, expr)])"""
        t = t.strip()
        tl = t.lower()
        if re.fullmatch(r'd[0-7]', tl): return 0, int(tl[1]), []
        if tl == 'sp': tl = 'a7'
        if re.fullmatch(r'a[0-7]', tl): return 1, int(tl[1]), []
        if not t.startswith('#'):
            t = re.sub(r'\b([AaDd][0-7]|[Ss][Pp]|[Pp][Cc])\b', lambda m: m.group(1).lower(), t)
        m = re.fullmatch(r'\((a[0-7]|sp)\)(\+?)', t)
        if m:
            r = 7 if m.group(1) == 'sp' else int(m.group(1)[1])
            return (3 if m.group(2) else 2), r, []
        m = re.fullmatch(r'-\((a[0-7]|sp)\)', t)
        if m: return 4, 7 if m.group(1) == 'sp' else int(m.group(1)[1]), []
        m = re.fullmatch(r'(.*)\((a[0-7]|sp),\s*(d[0-7])(?:\.l)?\)', t)
        if m:
            r = 7 if m.group(2) == 'sp' else int(m.group(2)[1])
            return 6, r, [('idx%d' % int(m.group(3)[1]), m.group(1) or '0')]
        m = re.fullmatch(r'(.+)\((a[0-7]|sp)\)', t)
        if m:
            r = 7 if m.group(2) == 'sp' else int(m.group(2)[1])
            return 5, r, [('d16', m.group(1))]
        if t.startswith('#'):
            return 7, 4, [('imm%d' % size, t[1:])]
        m = re.fullmatch(r'(.+)\(pc\)', t)
        if m: return 7, 2, [('pcrel', m.group(1))]
        return 7, 1, [('abs', t)]
    def ext(s, exts):
        for kind, e in exts:
            v = s.val(e)
            if v is None:
                s.fix.append((len(s.code), kind, e, s.line)); v = 0
            if kind in ('d16', 'pcrel'): s.w16(v if kind == 'd16' else 0)
            elif kind in ('abs', 'imm4'): s.w32(v)
            elif kind == 'imm2': s.w16(v)
            elif kind == 'imm1': s.w16(v & 0xff)
            elif kind.startswith('idx'):
                if not -128 <= v < 128: raise AsmError('spiazzamento indice: ' + s.line)
                s.w16((int(kind[3]) << 12) | 0x0800 | (v & 0xff))
    # ---- istruzioni ----
    def ins(s, text):
        s.line = text
        text = text.split(';')[0].strip()
        if not text: return
        m = re.match(r'([A-Za-z_][A-Za-z0-9_]*):\s*(.*)', text)
        if m and not re.match(r'(d|a)[0-7]$', m.group(1)):
            if m.group(1) in s.labels: raise AsmError('etichetta definita due volte: ' + m.group(1))
            s.labels[m.group(1)] = s.pc(); text = m.group(2).strip()
            if not text: return
        parts = text.split(None, 1)
        mn = parts[0].lower(); ops = [o.strip() for o in re.split(r',(?![^()]*\))', parts[1])] if len(parts) > 1 else []
        base, _, sz = mn.partition('.')
        size = {'b': 1, 'w': 2, 'l': 4, '': 4, 's': 1}[sz]
        f = getattr(s, 'i_' + base, None)
        if base.startswith('b') and base[1:] in CC and base not in ('btst', 'bset', 'bclr'):
            return s.branch(base[1:], ops[0], sz)
        if f is None: raise AsmError('istruzione sconosciuta: ' + text)
        f(ops, size, sz)
    def dc(s, size, values):
        for v in values:
            x = s.val(v)
            if size == 1: s.code.append(x & 0xff)
            elif size == 2: s.w16(x)
            else: s.w32(x)
    def even(s):
        if len(s.code) & 1: s.code.append(0)
    def branch(s, cc, target, sz):
        op = 0x6000 | (CC[cc] << 8)
        s.w16(op); pos = len(s.code); s.w16(0)
        s.fix.append((pos, 'rel16', target, s.line))
    def i_move(s, ops, size, sz):
        if ops[0].lower() == 'sr': m, r, x = s.ea(ops[1]); s.w16(0x40C0 | (m << 3) | r); return s.ext(x)
        if ops[1].lower() == 'sr': m, r, x = s.ea(ops[0], 2); s.w16(0x46C0 | (m << 3) | r); return s.ext(x)
        sm, sr_, sx = s.ea(ops[0], size); dm, dr, dx = s.ea(ops[1], size)
        if (sm == 6 or sm == 7) and dm > 4:
            raise AsmError('ColdFire: move con sorgente indice/assoluto/#imm verso memoria complessa: ' + s.line)
        if sm == 5 and dm > 5:
            raise AsmError('ColdFire: move d16(An) verso indice/assoluto: ' + s.line)
        if size == 1 and dm == 1: raise AsmError('movea.b non esiste')
        s.w16((SIZES[sz or 'l'] << 12) | (dr << 9) | (dm << 6) | (sm << 3) | sr_)
        s.ext(sx); s.ext(dx)
    def i_moveq(s, ops, size, sz):
        v = s.val(ops[0][1:]); m, r, _ = s.ea(ops[1])
        if not -128 <= v <= 255: raise AsmError('moveq fuori intervallo')
        s.w16(0x7000 | (r << 9) | (v & 0xff))
    def i_lea(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); _, an, _ = s.ea(ops[1]); s.w16(0x41C0 | (an << 9) | (m << 3) | r); s.ext(x)
    def i_pea(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); s.w16(0x4840 | (m << 3) | r); s.ext(x)
    def i_jsr(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); s.w16(0x4E80 | (m << 3) | r); s.ext(x)
    def i_jmp(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); s.w16(0x4EC0 | (m << 3) | r); s.ext(x)
    def i_rts(s, ops, size, sz): s.w16(0x4E75)
    def i_nop(s, ops, size, sz): s.w16(0x4E71)
    def _arith(s, ops, opbase, immop, size):
        if size != 4: raise AsmError('solo .l (ColdFire ISA_A): ' + s.line)
        sm, sr_, sx = s.ea(ops[0]); dm, dr, dx = s.ea(ops[1])
        if sm == 7 and sr_ == 4 and dm == 0 and immop is not None:
            s.w16(immop | dr); return s.ext(sx)
        if dm == 0:
            s.w16(opbase | (dr << 9) | (2 << 6) | (sm << 3) | sr_); return s.ext(sx)
        if sm == 0 and opbase != 0xB000:
            s.w16(opbase | (sr_ << 9) | (6 << 6) | (dm << 3) | dr); return s.ext(dx)
        raise AsmError('forma non supportata: ' + s.line)
    def _addr(s, ops, base, size):
        sm, sr_, sx = s.ea(ops[0]); _, an, _ = s.ea(ops[1])
        s.w16(base | (an << 9) | (7 << 6) | (sm << 3) | sr_); s.ext(sx)
    def i_adda(s, o, size, sz): s._addr(o, 0xD000, size)
    def i_suba(s, o, size, sz): s._addr(o, 0x9000, size)
    def i_cmpa(s, o, size, sz): s._addr(o, 0xB000, size)
    def i_add(s, o, size, sz):
        if s.ea(o[1])[0] == 1: return s._addr(o, 0xD000, size)
        s._arith(o, 0xD000, 0x0680, size)
    def i_sub(s, o, size, sz): s._arith(o, 0x9000, 0x0480, size)
    def i_and(s, o, size, sz): s._arith(o, 0xC000, 0x0280, size)
    def i_or(s, o, size, sz): s._arith(o, 0x8000, 0x0080, size)
    def i_cmp(s, o, size, sz): s._arith(o, 0xB000, 0x0C80, size)
    def i_eor(s, ops, size, sz):
        sm, sr_, sx = s.ea(ops[0]); dm, dr, dx = s.ea(ops[1])
        if sm == 7 and sr_ == 4 and dm == 0: s.w16(0x0A80 | dr); return s.ext(sx)
        if sm == 0: s.w16(0xB000 | (sr_ << 9) | (6 << 6) | (dm << 3) | dr); return s.ext(dx)
        raise AsmError('eor: ' + s.line)
    def _q(s, ops, sub):
        q = s.val(ops[0][1:]); m, r, x = s.ea(ops[1])
        if not 1 <= q <= 8: raise AsmError('addq/subq 1..8')
        s.w16(0x5000 | ((q & 7) << 9) | (sub << 8) | (2 << 6) | (m << 3) | r); s.ext(x)
    def i_addq(s, o, size, sz): s._q(o, 0)
    def i_subq(s, o, size, sz): s._q(o, 1)
    def i_tst(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); s.w16(0x4A00 | ({1: 0, 2: 1, 4: 2}[size] << 6) | (m << 3) | r); s.ext(x)
    def i_clr(s, ops, size, sz):
        m, r, x = s.ea(ops[0]); s.w16(0x4200 | ({1: 0, 2: 1, 4: 2}[size] << 6) | (m << 3) | r); s.ext(x)
    def _shift(s, ops, left, logical):
        typ = 1 if logical else 0
        m, r, _ = s.ea(ops[1])
        if ops[0].startswith('#'):
            n = s.val(ops[0][1:]); s.w16(0xE000 | ((n & 7) << 9) | (left << 8) | (2 << 6) | (typ << 3) | r)
        else:
            _, cr, _ = s.ea(ops[0]); s.w16(0xE000 | (cr << 9) | (left << 8) | (2 << 6) | (1 << 5) | (typ << 3) | r)
    def i_lsl(s, o, size, sz): s._shift(o, 1, True)
    def i_lsr(s, o, size, sz): s._shift(o, 0, True)
    def i_asr(s, o, size, sz): s._shift(o, 0, False)
    def i_asl(s, o, size, sz): s._shift(o, 1, False)
    def i_btst(s, ops, size, sz):
        m, r, x = s.ea(ops[1])
        if ops[0].startswith('#'):
            if m not in (0, 2, 3, 4, 5): raise AsmError('btst #n: modo non ammesso su ColdFire')
            s.w16(0x0800 | (m << 3) | r); s.w16(s.val(ops[0][1:])); s.ext(x)
        else: _, dn, _ = s.ea(ops[0]); s.w16(0x0100 | (dn << 9) | (m << 3) | r); s.ext(x)
    def i_movem(s, ops, size, sz):
        def mask(t):
            v = 0
            for part in t.lower().split('/'):
                a, _, b = part.partition('-'); b = b or a
                ia = (8 if a[0] == 'a' else 0) + int(a[1]); ib = (8 if b[0] == 'a' else 0) + int(b[1])
                for i in range(ia, ib + 1): v |= 1 << i
            return v
        if ops[1].lower() in ('(sp)', '(a7)'): s.w16(0x48D7); s.w16(mask(ops[0]))
        elif ops[0].lower() in ('(sp)', '(a7)'): s.w16(0x4CD7); s.w16(mask(ops[1]))
        else: raise AsmError('movem solo con (sp)')
    # ---- risoluzione ----
    def finish(s):
        for pos, kind, e, line in s.fix:
            v = s.val(e)
            if v is None: raise AsmError('simbolo non definito in: ' + line)
            if kind == 'rel16':
                d = v - (s.org + pos)
                if not -32768 <= d < 32768: raise AsmError('salto troppo lungo: ' + line)
                s.code[pos:pos + 2] = struct.pack('>h', d)
            elif kind == 'd16': s.code[pos:pos + 2] = struct.pack('>h', v)
            elif kind in ('abs', 'imm4'): s.code[pos:pos + 4] = struct.pack('>I', v & 0xffffffff)
            elif kind == 'imm2': s.code[pos:pos + 2] = struct.pack('>H', v & 0xffff)
            elif kind == 'pcrel': s.code[pos:pos + 2] = struct.pack('>h', v - (s.org + pos))
            elif kind.startswith('idx'): s.code[pos + 1] = v & 0xff
            elif kind == 'imm1': s.code[pos:pos + 2] = struct.pack('>H', v & 0xff)
        return bytes(s.code)

def assemble(src, org, syms=None):
    a = Asm(org, syms)
    for raw in src.splitlines():
        t = raw.split(';')[0].strip()
        if not t: continue
        m = re.match(r'(?:([A-Za-z_]\w*):)?\s*(dc\.[bwl]|ds\.b|even)\s*(.*)', t, re.I)
        if m and m.group(2):
            if m.group(1):
                if m.group(1) in a.labels: raise AsmError('etichetta definita due volte: ' + m.group(1))
                a.labels[m.group(1)] = a.pc()
            d = m.group(2).lower()
            if d == 'even': a.even()
            elif d == 'ds.b': a.code += bytes(a.val(m.group(3)))
            else: a.dc({'b': 1, 'w': 2, 'l': 4}[d[-1]], [x for x in m.group(3).split(',')])
            continue
        a.ins(raw)
    return a.finish(), a.labels
