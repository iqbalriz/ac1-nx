#!/usr/bin/env python3
"""ac1-nx (2026-12-22): places Kane & Lynch's Renut hooks (XDK 2.0.6132, D3D9LTCG) in Assassin's Creed (2.0.6274,
D3D9LTCG) by the functions' own instructions, both images on this PC.

For every sub_XXXXXXXX the Direct3D files of kanelynch-nx name (code, not comments), its function in Kane & Lynch's image
is compared with every function of this game's:
  exact   the same words, but for branch targets and address halves (lis, and the D-form reading its register)
  shift   the same, also with the displacements of 0x2800 and more masked (a moved device field): the moves are listed
  near    no such function: the best by a similarity of the masked words, with its score (to read by hand)

  python tools/ac1_hook_match.py --ref ../../kanelynch/kanelynch-nx --out out/renut_map/match.json
"""
import argparse, collections, difflib, glob, json, os, re, struct

BASE = 0x82000000


def funcs(root):
    t = open(glob.glob(os.path.join(root, 'app/generated/*_init.cpp'))[0], encoding='utf-8', errors='replace').read()
    return sorted({int(x, 16) for x in re.findall(r'\{ 0x([0-9A-F]{8}), ', t)})


class Image:
    def __init__(self, root):
        b = open(os.path.join(root, 'out/renut_image.bin'), 'rb').read()
        self.w = struct.unpack('>%dI' % (len(b) // 4), b[:len(b) // 4 * 4])
        f = funcs(root)
        self.f = [a for a in f if BASE <= a < BASE + len(b)]
        self.end = {a: n for a, n in zip(self.f, self.f[1:] + [self.f[-1] + 64])}

    def words(self, a):
        w = list(self.w[(a - BASE) >> 2:(self.end[a] - BASE) >> 2])
        while w and w[-1] == 0:
            w.pop()
        return w


def mask(w, dev):
    """The words with addresses masked (dev: device offsets too)."""
    out, lis = [], set()
    for x in w:
        op, rd, ra = x >> 26, (x >> 21) & 31, (x >> 16) & 31
        if op == 18:
            out.append(x & 0xFC000003)
            lis -= set(range(13)) - {1, 2}
            continue
        if op == 15 and ra == 0:
            lis.add(rd)
            out.append(x & 0xFFFF0000)
            continue
        dform = op in (14, 24, 12, 13) or 32 <= op <= 55 or op in (58, 62)
        if dform and ra in lis or (op == 24 and rd in lis):
            out.append(x & 0xFFFF0000)
            if op == 14 and rd != ra:
                lis.discard(rd)
            elif op < 48 and op >= 32 and op not in (36, 37, 38, 39, 44, 45, 47):
                lis.discard(rd)
            continue
        if dform and dev and 0x2800 <= (x & 0xFFFF) < 0x8000:
            out.append(x & 0xFFFF0000)
        else:
            out.append(x)
        if op in (14, 32, 33, 34, 35, 40, 41, 42, 43, 46):
            lis.discard(rd)
    return tuple(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--ref', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--range', default='', help='lo:hi (hex), where a near match is looked for')
    a = ap.parse_args()
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    K, G = Image(a.ref), Image(root)
    want = collections.OrderedDict()
    d3d = os.path.join(a.ref, 'app/src/renut_engine/gpu')
    for p in sorted(glob.glob(d3d + '/d3d/*.*') + glob.glob(d3d + '/d3d/hooks/*.*') + glob.glob(d3d + '/render/*.*') + glob.glob(d3d + '/guest/*.*')):
        for n, line in enumerate(open(p, encoding='utf-8', errors='replace'), 1):
            for m in re.finditer(r'sub_([0-9A-F]{8})', line.split('//')[0]):
                want.setdefault(int(m.group(1), 16), '%s:%d %s' % (os.path.basename(p), n, line.strip()[:150]))
    idx = [collections.defaultdict(list), collections.defaultdict(list)]
    gm = {}
    for f in G.f:
        w = G.words(f)
        for d in (0, 1):
            idx[d][mask(w, d)].append(f)
        gm[f] = mask(w, 1)
    res = {}
    for f, src in want.items():
        if f not in K.end:
            res['%08X' % f] = {'how': 'no function in the reference', 'src': src}
            continue
        w = K.words(f)
        r = {'src': src, 'words': len(w)}
        ex, sh = idx[0].get(mask(w, 0), []), idx[1].get(mask(w, 1), [])
        if ex:
            r.update(how='exact', to=['%08X' % x for x in ex])
        elif sh:
            moves = [sorted({((x & 0xFFFF), (y & 0xFFFF)) for x, y, z in zip(w, G.words(s), mask(w, 1))
                             if x != y and z & 0xFFFF == 0 and x >> 26 not in (15, 18) and (x & 0xFFFF) >= 0x2800}) for s in sh[:3]]
            r.update(how='shift', to=['%08X' % x for x in sh], moves=moves)
        else:
            r['how'] = 'none'
        res['%08X' % f] = r
    placed = sorted(int(r['to'][0], 16) for r in res.values() if r['how'] in ('exact', 'shift') and len(r['to']) == 1 and r['words'] > 8)
    lo, hi = (int(x, 16) for x in a.range.split(':')) if a.range else (placed[len(placed) // 20], placed[-len(placed) // 20 - 1])
    print('Direct3D block, by the unique matches: %08X-%08X' % (lo, hi))
    near = [f for f in G.f if lo - 0x8000 <= f <= hi + 0x8000]
    for k, r in res.items():
        if r['how'] == 'none':
            m = mask(K.words(int(k, 16)), 1)
            c = [(difflib.SequenceMatcher(None, m, gm[f], autojunk=False), f) for f in near if 0.5 < (len(gm[f]) + 1) / (len(m) + 1) < 2]
            s = sorted(((q.ratio() if q.quick_ratio() > .4 else 0, f) for q, f in c), reverse=True)[:3]
            r.update(how='near', to=['%08X' % f for _, f in s], score=[round(x, 3) for x, _ in s])
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    json.dump(res, open(a.out, 'w'), indent=1)
    print(collections.Counter(r['how'] + (' unique' if len(r.get('to', [])) == 1 else ' several' if r['how'] in ('exact', 'shift') else '') for r in res.values()))
    mv = collections.Counter()
    for r in res.values():
        if r['how'] == 'shift' and len(r['to']) == 1:
            mv.update(tuple(x) for x in r['moves'][0])
    print('moves', sorted(mv.items()))


if __name__ == '__main__':
    main()
