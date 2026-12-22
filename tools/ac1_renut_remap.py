#!/usr/bin/env python3
"""ac1-nx (2026-12-22): moves Renut's Direct3D from Beautiful Katamari's addresses and device layout (XDK 2.0.5632) to
Assassin's Creed's (XDK 2.0.6274, D3D9LTCG). One-off; a changed line carries an `ac1-nx:` tag and is skipped by a second run.

Hooks: each registration's Katamari address -> Kane & Lynch's (its tagged lines) -> this game's, by tools/ac1_hook_match.py's
exact / shifted matches, the state tables ({getter, setter, default}), the pairs by calls and instructions, and HAND below.
A hook with no function here becomes BANJO_RENUT_UNHOOKED_*.
Device offsets: the sites kanelynch-nx moved (its `kanelynch-nx: X->Y` tags give Katamari's X), by this game's zones.
Guest data: DATA below, each read from this game's code (docs/ac1-notes.md).

  python tools/ac1_renut_remap.py --ref ../../kanelynch/kanelynch-nx [--dry-run]
"""
import argparse
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GPU = 'app/src/renut_engine/gpu'
FILES = ['d3d/d3d.h', 'd3d/d3d_native.h', 'd3d/d3d_native_state.cpp', 'd3d/hooks/device.cpp', 'd3d/hooks/draw.cpp',
         'd3d/hooks/resource.cpp', 'd3d/hooks/shader.cpp', 'd3d/hooks/state.cpp', 'render/draw.cpp', 'render/draw.h']

# Kane & Lynch address -> this game's, read by hand. None: not linked here (or inlined).
HAND = {
    '8259ABF0': None,        # InsertCallback: the call match was a register writer (sub_82156AA8)
    '82587160': None,        # AddRef
    '825871D0': None,        # AcquireThreadOwnership: sub_8213FED0 is the game's wrapper on its device; its code runs
    '82587210': None,        # ReleaseThreadOwnership: inlined
    '82587080': '8214E890',  # Direct3D_CreateDevice (type 2, the five recording devices)
    '8259DA48': '82156078',  # Uninitialize
    '8259BB18': None,        # DrawVertices
    '8259BA98': None,        # DrawIndexedVerticesUP
    '8259C4C8': '8215D318',  # BeginTiling (LTCG form, by hand)
    '8259C710': '8215D688',  # EndTiling (LTCG form, by hand)
    '82594618': None,        # Present: the game calls Swap
    '8258BEF0': '827AB0D8',  # CreateVertexDeclaration, inlined into the game's helper (by hand)
    '8258BDE8': None,        # SetVertexDeclaration: inlined (device +11812 and its tag)
}
# Katamari's guest data -> this game's.
DATA = {
    0x82AD8E48: (0x82C31A80, 'render state table'), 0x82AD9308: (0x82C31F40, 'sampler state table'),
    0x82AD93F8: (0x82C9E830, "XDK build qword: CreateDevice's ld"), 0x82000750: (0x82000594, 'VdGlobalDevice slot'),
    0x820FC1F8: (0x820843F0, 'D3DCAPS9: GetDeviceCaps'), 0x820FAEB4: (0x820008C0, 'full viewport: SetSurfaceInfo'),
    0x820FA9D0: (0x820842E8, 'format table: FindTextureSize'), 0x8315DFE0: (0x82C9E9B4, "XPhysicalAlloc's flag"),
    0x8315E830: (0x82CAD510, 'HiZ owner: CreateSurface'),
}
IMPORTS = {'8268DDB8': '821328A8', '8268E690': '82146C80'}  # GetCurrentThreadId; the game's own XMemFree


def zone(x):
    if x <= 13440:
        return x
    if x == 22264:
        return 22280
    if 13480 <= x <= 22248:
        return x + 8
    raise ValueError(x)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ref', required=True)
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    final = json.load(open(os.path.join(ROOT, 'out/renut_map/final.json')))
    pairs = {k: v[0] for k, v in json.load(open(os.path.join(ROOT, 'out/renut_map/pairs.json'))).items()}
    place = {**pairs, **final, **HAND}
    report, unplaced = [], []
    for rel in FILES:
        path = os.path.join(ROOT, GPU, rel)
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.split(nl)
        ref = open(os.path.join(a.ref, GPU, rel), encoding='utf-8', newline='').read().replace('\r\n', '\n').split('\n')
        kat2kl, offs = {}, {}
        for i, l in enumerate(ref):
            m = re.search(r'kanelynch-nx: (?:Katamari )?sub_([0-9A-F]{8})', l)
            h = re.search(r'HOOK\w*\(sub_([0-9A-F]{8})', l) or (re.search(r'HOOK\w*\(sub_([0-9A-F]{8})', ref[i - 2]) if i > 1 else None)
            if m and h:
                kat2kl[m.group(1)] = h.group(1)
            m = re.search(r'// kanelynch-nx: ((?:0x[0-9A-Fa-f]+|\d+)->(?:0x[0-9A-Fa-f]+|\d+)(?:, (?:0x[0-9A-Fa-f]+|\d+)->(?:0x[0-9A-Fa-f]+|\d+))*)\s*$', l)
            if m:
                code = l.split('//')[0]
                prs = [p.split('->') for p in m.group(1).split(', ')]
                back = code
                toks = re.findall(r'(?<![\w.])(?:0x[0-9A-Fa-f]+|\d+)(?=u?(?![\w.]))', code)
                q = list(prs)
                out, pos = '', 0
                for t in re.finditer(r'(?<![\w.])(0x[0-9A-Fa-f]+|\d+)(?=u?(?![\w.]))', code):
                    if q and int(t.group(1), 0) == int(q[0][1], 0):
                        out += code[pos:t.start()] + q[0][0]
                        pos = t.end()
                        q.pop(0)
                back = re.sub(r'\s+', '', out + code[pos:])
                offs.setdefault(back, [int(p[0], 0) for p in prs])
        for i, l in enumerate(lines):
            if 'ac1-nx:' in l:
                continue
            cut = l.find('//')
            code, comment = (l, '') if cut < 0 else (l[:cut], l[cut:])
            m = re.match(r'(\s*)BANJO_RENUT_(HOOK\w*)\(sub_([0-9A-F]{8})(.*)$', code)
            if m:
                kat = m.group(3)
                kl = kat2kl.get(kat)
                to = place.get(kl) if kl else None
                if to:
                    lines[i] = (m.group(1) + 'BANJO_RENUT_%s(sub_%s%s' % (m.group(2), to, m.group(4))).rstrip() + '  ' + (
                        comment + '  ' if comment else '') + '// ac1-nx: Katamari sub_%s, Kane & Lynch sub_%s' % (kat, kl)
                    report.append((rel, i + 1, kat, to))
                else:
                    kind = m.group(2)
                    lines[i] = (m.group(1) + 'BANJO_RENUT_UNHOOKED_%s(sub_%s%s' % (kind, kat, m.group(4))).rstrip() + '  ' + (
                        comment + '  ' if comment else '') + '// ac1-nx: not in this game'
                    unplaced.append((rel, i + 1, kat, kl, l.strip()[:110]))
                continue
            key = re.sub(r'\s+', '', code)
            changes = []
            want = [x for x in offs.get(key, []) if x < 0x6000]

            def sub(t):
                v = int(t.group(1), 0) if t.group(1).lower().startswith('0x') else int(t.group(1))
                if v in DATA:
                    changes.append('%s->0x%08X' % (t.group(1), DATA[v][0]))
                    return '0x%08X' % DATA[v][0]
                if want and v == want[0]:
                    want.pop(0)
                    n = 0x5780 if v == 0x5700 else zone(v)
                    if n == v:
                        return t.group(0)
                    s = ('0x%X' % n) if t.group(1).lower().startswith('0x') else str(n)
                    changes.append('%s->%s' % (t.group(1), s))
                    return s
                return t.group(0)
            code2 = re.sub(r'(?<![\w.])(0x[0-9A-Fa-f]+|\d+)(?=u?(?![\w.]))', sub, code)
            if want:
                print('left over', rel, i + 1, want, l.strip()[:100])
            offs.pop(key, None) if key in offs and len(key) > 40 else None
            if changes:
                tag = '// ac1-nx: ' + ', '.join(changes)
                lines[i] = code2 + (comment + '  ' if comment else '') + tag if comment else code2.rstrip() + '  ' + tag
                report.append((rel, i + 1, 'offset', ', '.join(changes)))
        used = '\n'.join(lines)
        for k, v in offs.items():
            if any(x < 0x6000 and (x == 0x5700 or zone(x) != x) for x in v) and k not in re.sub(r'[ \t]+', '', text):
                print('site not found in', rel, k[:110], v)
        out = nl.join(lines)
        if not a.dry_run:
            open(path, 'w', encoding='utf-8', newline='').write(out)
    n = sum(1 for r in report if r[2] != 'offset')
    print('%d hooks placed, %d lines of offsets / data, %d hooks taken out:' % (n, len(report) - n, len(unplaced)))
    for u in unplaced:
        print('  ', *u)
    json.dump(report, open(os.path.join(ROOT, 'out/renut_map/remap_report.json'), 'w'), indent=0)


if __name__ == '__main__':
    main()
