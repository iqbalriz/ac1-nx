#!/usr/bin/env python3
"""ac1-nx (2026-12-22): where each of the build's shaders (out/renut_shader_dump) is in Assassin's Creed's own files, as
the web installer's records (ac1-nx-installer's lib/sources.js and tools/make_release.py --records). As spongebob-nx's
tools/spongebob_shader_records.py, for this game's .forge archives.

The shaders sit in the archives' compressed runs, the same shader in many of them. Inputs: what tools/ac1_forge.c's
"scan" wrote per archive (--data: NAME.bin, the unpacked runs that hold a container, joined; --idx: NAME.bin.idx, per run
its start and end in the archive and its start and size in NAME.bin). The page unpacks every run a record names, so the
runs are chosen to cover all shaders with few unpacked bytes (greedy: the most new shaders a byte first, then every run
the others make needless is dropped). default.xex's own shaders are found by the page itself and need no record.

    python tools/ac1_shader_records.py [--data out/forge] [--idx out/forge] --out out/ac1_shader_records.json
        [--dump out/renut_shader_dump] [--image out/renut_image.bin] [--only NAMES.txt]

--only: a list of shader names (vs_... / ps_..., one a line): records for these alone. The records hold positions, sizes
and hashes only, no game data.
"""
import argparse
import hashlib
import json
import mmap
import os
import re
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import xxhash

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def containers(m, start, end):
    """[(offset, name, length)] of the containers in m[start:end], at any byte."""
    out = []
    i = m.find(b'\x10\x2a\x11', start, end)
    while i >= 0:
        if m[i + 3] < 2 and i + 12 <= end:
            virt, phys = struct.unpack_from('>II', m, i + 4)
            if 12 <= virt < 0x10000 and 0 < phys < 0x100000 and i + virt + phys <= end:
                blob = m[i:i + virt + phys]
                out.append((i - start, ('vs_' if blob[3] & 1 else 'ps_') + xxhash.xxh3_64_hexdigest(blob), len(blob)))
        i = m.find(b'\x10\x2a\x11', i + 3, end)
    return out


def scan(job):
    name, data, idx, wanted = job
    runs = []
    if not os.path.getsize(data):
        return name, runs
    with open(data, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for line in open(idx):
            start, end, at, size = map(int, line.split())
            hits = {}
            for off, n, length in containers(m, at, at + size):
                if n in wanted and n not in hits:
                    hits[n] = (off, length)
            if hits:
                runs.append((start, end - start, size, hits))
    return name, runs


def main():
    ap = argparse.ArgumentParser()
    out = os.path.join(ROOT, 'out')
    ap.add_argument('--data', default=os.path.join(out, 'forge'))
    ap.add_argument('--idx', default=os.path.join(out, 'forge'))
    ap.add_argument('--dump', default=os.path.join(out, 'renut_shader_dump'))
    ap.add_argument('--image', default=os.path.join(out, 'renut_image.bin'))
    ap.add_argument('--only')
    ap.add_argument('--out', required=True)
    a = ap.parse_args()

    wanted = {n[:-4] for n in os.listdir(a.dump) if re.fullmatch(r'(vs|ps)_[0-9a-f]{16}\.bin', n)}
    if a.only:
        only = {w for line in open(a.only) for w in line.split('#')[0].split()}
        unknown = sorted(only - wanted)
        if unknown:
            sys.exit('--only names %d shaders the dump lacks: %s' % (len(unknown), ', '.join(unknown[:5])))
        wanted = only
    image = open(a.image, 'rb').read()
    in_image = {n for off, n, _ in containers(image, 0, len(image)) if off % 4 == 0} & wanted
    rest = wanted - in_image

    jobs = []
    for n in sorted(os.listdir(a.data)):
        if n.endswith('.bin'):
            jobs.append((n[:-4], os.path.join(a.data, n), os.path.join(a.idx, n + '.idx'), rest))
    runs = []
    with ProcessPoolExecutor(3) as ex:
        for name, found in ex.map(scan, jobs):
            runs += [(name + '.forge', *r) for r in found]

    left, chosen = set(rest), []
    pool = list(runs)
    while left and pool:
        best = max(pool, key=lambda r: (len(left & r[4].keys()) / (r[3] + 65536), -r[3]))
        new = left & best[4].keys()
        if not new:
            break
        chosen.append(best)
        pool.remove(best)
        left -= new
    for r in sorted(chosen, key=lambda r: -r[3]):  # needless ones
        others = set().union(*(o[4].keys() for o in chosen if o is not r)) if len(chosen) > 1 else set()
        if (r[4].keys() & rest) <= others:
            chosen.remove(r)

    records, covered = [], set()
    for file, start, stored, size, hits in sorted(chosen, key=lambda r: (r[0], r[1])):
        mine = sorted(set(hits) - covered)
        covered |= set(mine)
        records.append({'file': file, 'offset': start, 'stored': stored, 'size': size, 'codec': 'forge',
                        'containers': [{'at': hits[n][0], 'length': hits[n][1],
                                        'sha256': hashlib.sha256(open(os.path.join(a.dump, n + '.bin'), 'rb').read())
                                        .hexdigest(), 'name': n} for n in mine]})
    json.dump({'records': records, 'nro_shaders': {'made at runtime': sorted(left)}, 'image': sorted(in_image)},
              open(a.out, 'w'), indent=1)
    print('shaders: %d; in default.xex: %d; in %d of %d runs: %d (%.0f MB stored, %.0f MB unpacked); nowhere: %d'
          % (len(wanted), len(in_image), len(records), len(runs), len(covered),
             sum(r['stored'] for r in records) / 1e6, sum(r['size'] for r in records) / 1e6, len(left)))
    if left:
        print('nowhere:', ', '.join(sorted(left)[:20]))


if __name__ == '__main__':
    sys.exit(main())
