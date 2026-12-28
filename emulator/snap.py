"""Salvataggio e ripristino dello stato completo dell'emulatore sulla stessa istanza (CPU, RAM, I/O, dispositivi)."""
import copy, collections
from unicorn.m68k_const import *
PRIM = (int, float, bool, str, bytes, bytearray, type(None))
def plain(v, depth=0):
    if isinstance(v, PRIM): return True
    if depth > 4: return False
    if isinstance(v, (list, tuple, set, collections.deque)): return all(plain(x, depth + 1) for x in v)
    if isinstance(v, dict): return all(plain(k, depth + 1) and plain(x, depth + 1) for k, x in v.items())
    return False
def objects(c):
    seen = {}; todo = [c]
    while todo:
        o = todo.pop()
        if id(o) in seen: continue
        seen[id(o)] = o
        for v in vars(o).values():
            if hasattr(v, '__dict__') and type(v).__module__ in ('core', 'periph', 'servo', 'board', 'usbdisc', 'rpsim', '__main__') and not callable(v):
                todo.append(v)
            elif isinstance(v, list):
                for x in v:
                    if hasattr(x, '__dict__') and type(x).__module__ in ('core', 'periph', 'servo', 'usbdisc', 'rpsim') and not callable(x): todo.append(x)
    return list(seen.values())
def save(c):
    st = {'ctx': c.uc.context_save(),
          'sdram': bytes(c.uc.mem_read(0x30000000, 0x1000000)),
          'sram': bytes(c.uc.mem_read(0x10000000, 0x20000)),
          'objs': {}}
    for o in objects(c):
        st['objs'][id(o)] = (o, {k: copy.deepcopy(v) for k, v in vars(o).items() if plain(v)})
    return st
def load(c, st):
    c.uc.context_restore(st['ctx'])
    c.uc.mem_write(0x30000000, st['sdram']); c.uc.mem_write(0x10000000, st['sram'])
    for o, d in st['objs'].values():
        for k, v in d.items(): setattr(o, k, copy.deepcopy(v))
    c.uc.ctl_flush_tb()
