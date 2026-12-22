#!/usr/bin/env python3
"""ac1-nx (2026-12-22): every Xenos shader container of Assassin's Creed, for Renut's shader cache. Sources: the
decrypted executable image (out/renut_image.bin) and the unpacked .forge block runs tools/ac1_forge.c wrote
(out/forge/*.bin, "scan" mode). Containers are looked for at any byte.

Writes <out>/{vs,ps}_<xxh3_64>.bin (the names Renut looks shaders up by) and <report>: per source, how many containers it
holds and how many were new (names, counts and hashes only, no game data). As kanelynch-nx's kanelynch_shader_scan.py.

  python tools/ac1_shader_scan.py [--image out/renut_image.bin] --data out/forge --out out/renut_shader_dump \
      --report out/ac1_shader_scan.json
"""
import argparse, json, mmap, os, struct, sys
from concurrent.futures import ProcessPoolExecutor

import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from renut_shader_dump import find_shader_headers  # noqa: E402


def scan(path):
    found = {}
    if not os.path.getsize(path):
        return path, found, 0
    total = 0
    with open(path, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        i = m.find(b'\x10\x2a\x11')
        while i >= 0:
            if m[i + 3] < 2:
                virt, phys = struct.unpack_from('>II', m, i + 4) if i + 12 <= len(m) else (0, 0)
                blob = m[i:i + virt + phys] if virt < 0x10000 and phys < 0x100000 else b''
                if blob and len(blob) == virt + phys and 0 in find_shader_headers(blob, aligned=False):
                    kind = 'vs' if blob[3] & 1 else 'ps'
                    found['%s_%s' % (kind, xxhash.xxh3_64_hexdigest(blob))] = blob
                    total += 1
            i = m.find(b'\x10\x2a\x11', i + 3)
    return path, found, total


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--image')
    ap.add_argument('--data', nargs='*', default=[])
    ap.add_argument('--out', required=True)
    ap.add_argument('--report')
    a = ap.parse_args()
    files = [a.image] if a.image else []
    for d in a.data:
        files += [os.path.join(d, n) for n in sorted(os.listdir(d))] if os.path.isdir(d) else [d]
    os.makedirs(a.out, exist_ok=True)
    have = {n[:-4] for n in os.listdir(a.out) if n.endswith('.bin')}
    report = {}
    with ProcessPoolExecutor(4) as ex:
        for path, found, total in ex.map(scan, files):
            new = [n for n in found if n not in have]
            for n in new:
                with open(os.path.join(a.out, n + '.bin'), 'wb') as f:
                    f.write(found[n])
            have.update(new)
            report[os.path.basename(path)] = {'containers': total, 'distinct': len(found), 'new': len(new)}
            print('%-42s %6d containers, %5d distinct, %5d new' % (os.path.basename(path), total, len(found), len(new)))
    vs = sum(n.startswith('vs') for n in have)
    print('%d shaders: %d vertex, %d pixel' % (len(have), vs, len(have) - vs))
    if a.report:
        json.dump(report, open(a.report, 'w'), indent=1)


if __name__ == '__main__':
    main()
