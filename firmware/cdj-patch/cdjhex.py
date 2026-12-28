#!/usr/bin/env python3
"""CDJ-200 firmware HEX <-> binary helpers (Intel HEX, extended segment records)."""
import sys, struct

def read_hex(path):
    mem = {}
    base = 0
    for line in open(path, 'r'):
        line = line.strip()
        if not line.startswith(':'):
            continue
        raw = bytes.fromhex(line[1:])
        n, addr, typ = raw[0], (raw[1] << 8) | raw[2], raw[3]
        data = raw[4:4 + n]
        if (sum(raw) & 0xFF) != 0:
            raise ValueError('bad checksum: ' + line)
        if typ == 0:
            for i, b in enumerate(data):
                mem[base + addr + i] = b
        elif typ == 2:
            base = ((data[0] << 8) | data[1]) << 4
        elif typ == 4:
            base = ((data[0] << 8) | data[1]) << 16
        elif typ == 1:
            break
    return mem

def to_image(mem, size=None):
    top = max(mem) + 1 if size is None else size
    img = bytearray(b'\xff' * top)
    for a, b in mem.items():
        img[a] = b
    return img

def ihex_rec(typ, addr, data):
    raw = bytes([len(data), (addr >> 8) & 0xFF, addr & 0xFF, typ]) + bytes(data)
    cs = (-sum(raw)) & 0xFF
    return ':' + (raw + bytes([cs])).hex().upper()

def write_hex(img, path, start=0, end=None, rec=16):
    end = len(img) if end is None else end
    out = [ihex_rec(2, 0, bytes([0x00, 0x00]))]  # segment base 0
    seg = 0
    a = start
    while a < end:
        s = (a >> 4) & 0xF000
        # emit new segment record when crossing 64K
        if (a >> 16) != seg:
            seg = a >> 16
            out.append(ihex_rec(2, 0, bytes([((seg << 12) >> 8) & 0xFF, 0])))
        n = min(rec, end - a, 0x10000 - (a & 0xFFFF))
        out.append(ihex_rec(0, a & 0xFFFF, img[a:a + n]))
        a += n
    out.append(':00000001FF')
    open(path, 'w', newline='\r\n').write('\n'.join(out) + '\n')

if __name__ == '__main__':
    mem = read_hex(sys.argv[1])
    img = to_image(mem)
    print('size', hex(len(img)), 'bytes set', len(mem))
