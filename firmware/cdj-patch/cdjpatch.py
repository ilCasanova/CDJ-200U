#!/usr/bin/env python3
"""Patch a CDJ-200 firmware HEX: apply byte patches (by runtime address or file offset),
recompute the two 32-bit additive section checksums in the COPY_INFORMATION header and
write a new Intel HEX in the same layout as the original. Verified against v1.40."""
import struct, sys
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import cdjhex

HDR_SIG = b'COPY_INFORMATION'

def load(path):
    img = cdjhex.to_image(cdjhex.read_hex(path))
    ptr = struct.unpack('>I', img[0x18:0x1C])[0]
    assert img[ptr:ptr + 16] == HDR_SIG, 'header signature not found'
    return img, ptr

def parse_header(img, ptr):
    f = struct.unpack('>12I', img[ptr + 16:ptr + 16 + 48])
    return dict(s1_src=f[0], s1_dst=f[1], s1_end=f[2], s2_src=f[3], s2_dst=f[4], s2_end=f[5],
                bss_lo=f[6], bss_hi=f[7], entry=f[8], sum1=f[9], sum2=f[10])

def words_sum(img, lo, hi):
    assert (hi - lo) % 4 == 0
    return sum(struct.unpack('>%dI' % ((hi - lo) // 4), bytes(img[lo:hi]))) & 0xFFFFFFFF

def section_ranges(h):
    return (h['s1_src'], h['s1_src'] + (h['s1_end'] - h['s1_dst'])), \
           (h['s2_src'], h['s2_src'] + (h['s2_end'] - h['s2_dst']))

def verify(img, ptr):
    h = parse_header(img, ptr)
    (a1, b1), (a2, b2) = section_ranges(h)
    return words_sum(img, a1, b1) == h['sum1'] and words_sum(img, a2, b2) == h['sum2'], h

def rt2off(h, rt):
    """runtime address (section 1) -> file offset"""
    assert h['s1_dst'] <= rt < h['s1_end']
    return rt - h['s1_dst'] + h['s1_src']

def fixup(img, ptr):
    h = parse_header(img, ptr)
    (a1, b1), (a2, b2) = section_ranges(h)
    struct.pack_into('>I', img, ptr + 16 + 36, words_sum(img, a1, b1))
    struct.pack_into('>I', img, ptr + 16 + 40, words_sum(img, a2, b2))

def apply_patches(img, patches):
    for off, data in patches:
        img[off:off + len(data)] = data

if __name__ == '__main__':
    src = sys.argv[1]
    img, ptr = load(src)
    ok, h = verify(img, ptr)
    print('header @', hex(ptr), {k: hex(v) for k, v in h.items()})
    print('original checksums valid:', ok)
    fixup(img, ptr)
    ok2, _ = verify(img, ptr)
    print('after fixup valid:', ok2)
    if len(sys.argv) > 2:
        cdjhex.write_hex(img, sys.argv[2])
        print('written', sys.argv[2])
