#!/usr/bin/env python3
"""Creates the patcher page: one HTML file that turns the original CDJ-200 firmware 1.40 into the CD image
and the UF2 of CDJ-200U. It works offline with the versions it was built with, and with a connection it also
offers those published later in patcher/versions, so the page does not have to change. The page holds only what this project adds:
the bytes that differ from the original, the empty shell of the disc image and the UF2 without the player's firmware.

    python make_patcher.py --original CDJ_200.HEX --build 1.00 CD-update.iso RP2350.uf2 --out Patcher.html
    python make_patcher.py --original CDJ_200.HEX --build 1.02 CD-update.iso RP2350.uf2 --versions versions

--original: Pioneer's CDJ_200.HEX 1.40, or a disc image that contains it. --build: a version with its two finished files;
repeat it to let the user choose between versions, latest first.
--simulated: a version tested only in simulation; the page says so when it is selected.
--out: the page. --versions: the folder of the online versions; it writes one file per --build and updates index.json."""
import argparse, base64, hashlib, json, os, struct, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'firmware', 'cdj-patch'))
import cdjhex

FORMAT = 1              # of a version file: the same number is in template.html
HEX_SPACE = 1336000     # room for the player's HEX inside the UF2 (firmware/rp2350/src/cdj_hex.S)
sha = lambda b: hashlib.sha256(b).hexdigest()
b64 = lambda b: base64.b64encode(bytes(b)).decode()

def find_hex(iso):
    """Position and length of CDJ_200.HEX in an ISO 9660 image."""
    root = iso[16 * 2048 + 156:]; at, size = struct.unpack('<I', root[2:6])[0] * 2048, struct.unpack('<I', root[10:14])[0]; p = at
    while p < at + size and iso[p]:
        r = iso[p:p + iso[p]]
        if r[33:33 + r[32]].split(b';')[0].upper() == b'CDJ_200.HEX': return struct.unpack('<I', r[2:6])[0] * 2048, struct.unpack('<I', r[10:14])[0]
        p += iso[p]
    raise SystemExit('no CDJ_200.HEX in the disc image')

def image(text):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'x.hex'); open(p, 'wb').write(text); return bytes(cdjhex.to_image(cdjhex.read_hex(p)))

def hex_text(img, rec):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'x.hex'); cdjhex.write_hex(img, p, rec=rec); return open(p, 'rb').read()

def sparse(new, old=b''):
    """Only the bytes of `new` that differ from `old` (zeros where `old` ends): [offset, length, data]..."""
    out, i, n = bytearray(), 0, len(new); old = old + bytes(max(0, n - len(old)))
    while i < n:
        if new[i] == old[i]: i += 1; continue
        j = i
        while j < n and new[j] != old[j]: j += 1
        out += struct.pack('<II', i, j - i) + new[i:j]; i = j
    return bytes(out)

def expand(size, data, old=b''):
    img = bytearray(old[:size] + bytes(max(0, size - len(old)))); p = 0
    while p < len(data): o, n = struct.unpack('<II', data[p:p + 8]); img[o:o + n] = data[p + 8:p + 8 + n]; p += 8 + n
    return bytes(img)

def pack(old, version, iso, uf2):
    """What the page needs to build one version."""
    at, n = find_hex(iso); new = image(iso[at:at + n])
    assert hex_text(new, 16) == iso[at:at + n], 'the HEX in the disc image was not written by cdjhex.write_hex'
    shell = iso[:at] + bytes(n) + iso[at + n:]
    # UF2: block 0 is kept as it is, the others hold 256 bytes each at consecutive addresses
    blocks = len(uf2) // 512; flash = b''.join(uf2[k * 512 + 32:k * 512 + 288] for k in range(1, blocks)); rec32 = hex_text(new, 32); hx = flash.find(rec32)
    assert hx > 0 and not any(flash[hx + len(rec32):hx + HEX_SPACE]), 'the player firmware in the UF2 is not the one in the disc image'
    head = uf2[512:512 + 32]; tail = uf2[1020:1024]
    def rebuild(fl):
        out = bytearray(uf2[:512])
        for k in range(blocks - 1): out += head[:12] + struct.pack('<IIII', 0x10000000 + k * 256, 256, k, blocks - 1) + head[28:32] + fl[k * 256:k * 256 + 256] + bytes(220) + tail
        return bytes(out)
    assert rebuild(flash) == uf2, 'unexpected UF2 layout'
    diff = sparse(new, old); sh = sparse(shell)
    assert expand(len(new), diff, old) == new and expand(len(shell), sh) == shell
    print('v%s: %d bytes of the player firmware kept from the original, %d of this project' % (version, sum(x == y for x, y in zip(old, new)), sum(x != y for x, y in zip(old, new)) + len(new) - len(old)))
    for x, f in ((iso, 'CD-update.iso'), (uf2, 'RP2350.uf2')): print(sha(x), 'CDJ-200U_v%s_%s' % (version, f))
    name = 'CDJ-200U_v%s_' % version
    return dict(format=FORMAT, version=version, origLen=len(old), origSha=sha(old), newLen=len(new), newSha=sha(new), diff=b64(diff),
                iso=dict(name=name + 'CD-update.iso', size=len(iso), sha=sha(iso), hexAt=at, shell=b64(sh)),
                uf2=dict(name=name + 'RP2350.uf2', size=len(uf2), sha=sha(uf2), hexAt=hx, space=HEX_SPACE, block0=b64(uf2[:512]), head=b64(head), tail=b64(tail), pre=b64(flash[:hx]), post=b64(flash[hx + HEX_SPACE:])))

def publish(folder, data):
    """One file per version and index.json, latest first. The versions already listed stay."""
    os.makedirs(folder, exist_ok=True); p = os.path.join(folder, 'index.json'); old = json.load(open(p, encoding='utf-8'))['versions'] if os.path.exists(p) else []
    for d in data:
        b = json.dumps(d).encode(); f = d['version'] + '.json'; open(os.path.join(folder, f), 'wb').write(b)
        old = [e for e in old if e['version'] != d['version']] + [dict(version=d['version'], sim=d['sim'], file=f, sha=sha(b))]
    old.sort(key=lambda e: [int(x) for x in e['version'].split('.')], reverse=True)
    open(p, 'w', encoding='utf-8', newline='\n').write(json.dumps(dict(versions=old), indent=1) + '\n'); print(p + ':', ', '.join(e['version'] for e in old))

def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--original', required=True); a.add_argument('--out'); a.add_argument('--versions', metavar='DIR')
    a.add_argument('--build', nargs=3, action='append', required=True, metavar=('VERSION', 'ISO', 'UF2'))
    a.add_argument('--simulated', action='append', default=[], metavar='VERSION')
    a = a.parse_args(); a.out or a.versions or sys.exit('give --out, --versions or both'); rd = lambda p: open(p, 'rb').read()
    orig = rd(a.original)
    if orig[0x8001:0x8006] == b'CD001': o, n = find_hex(orig); orig = orig[o:o + n]
    old = image(orig); data = [dict(pack(old, v, rd(i), rd(u)), sim=v in a.simulated) for v, i, u in a.build]
    assert len({d['version'] for d in data}) == len(data), 'the same version twice'
    if a.versions: publish(a.versions, data)
    if not a.out: return
    logo = rd(os.path.join(HERE, '..', 'docs', 'img', 'logo-dark.svg')).decode(); logo = logo[logo.index('<svg'):]
    page = rd(os.path.join(HERE, 'template.html')).decode('utf-8').replace('__LOGO__', logo).replace('__DATA__', json.dumps(data))
    open(a.out, 'w', encoding='utf-8', newline='\n').write(page)
    print('%s: %d bytes, %d version(s)' % (a.out, os.path.getsize(a.out), len(data)))

if __name__ == '__main__': main()
