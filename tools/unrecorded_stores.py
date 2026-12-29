"""unrecorded_stores.py: does every macro that writes guest memory in a running copy ask `s.Note` first?

    python tools/unrecorded_stores.py [--gen app/generated] [--all]          (some seconds; exit 1: a macro that does not)

The PC's self-check (banjo_hot_guard_*, app/src/cpu/banjo_hot_guest.cpp) runs a copy and the original once each on trial. Every store of a trial run goes through s.Note(address, bytes), which keeps the bytes
that are replaced; afterwards they are put back. A store that does not ask is neither compared nor undone: the check then changes the game's memory itself.
ac1-nx, 29 December 2026: rule i2020's REX_BULK_FILL (99 places in 69 copies) was such a store. The unpacker's tables were cleared on trial and stayed so; the check named a difference in
sub_829D5FF8 that was not one, and the game crashed half a second later. Without the check it ran.
Read: the macros and functions of renut_pch.h that write through REX_RAW_ADDR / REX_ADDR_D / base, or call a helper that does, and the f_sub_ bodies of app/generated/hot/n_*.h.
"""
import argparse
import collections
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WRITES = re.compile(r'storeu?_\w*\(\s*\(simde__m128i\s*\*\)\s*(?:REX_|\(?base)|REX_RAW_ADDR\([^;]*\)\[[^\]]*\]\s*=(?!=)|memcpy\(\s*(?:REX_RAW|REX_ADDR|\(?base)|memset\(\s*(?:REX_RAW|REX_ADDR|\(?base)'
                    r'|vst1\w*\(\s*\([^)]*\)\s*(?:REX_RAW|REX_ADDR|\(?base)|\*\s*\([^)]*\*\)\s*(?:REX_RAW_ADDR|REX_ADDR_D|\(base)[^;=]*=(?!=)|\bbl RexBulk(?:Fill|Copy)')
ASKS = re.compile(r'\bs\.Note\b|\bBANJO_HOT_STORE')
# no guest store of the game's: marks of written pages, and what only stands behind `if (s.Open()) return;` (a trial run ends there)
FREE = re.compile(r'REX_CARD|REX_GUEST_CAS|REX_MM_STORE|REX_STORE_')


def definitions(pch):
    """name: bodies of the header's macros and inline functions"""
    s = open(pch, encoding='utf-8').read().replace('\r', '')
    d = collections.defaultdict(list)
    for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+(\w+)(\([^)]*\))?((?:[^\n]*\\\n)*[^\n]*)', s, re.M):
        d[m[1]].append(m[3])
    for m in re.finditer(r'^(?:template[^\n]*\n)?(?:\[\[[^\n]*?\]\]\s*)*(?:static|inline|template)[^\n;{]*?\b(\w+)\([^;{]*\)\s*(?:noexcept\s*)?\{', s, re.M):
        i = m.end()
        k = 1
        while i < len(s) and k:
            k += (s[i] == '{') - (s[i] == '}')
            i += 1
        d[m[1]].append(s[m.end():i])
    return d


def silent(d):
    """the names whose body writes guest memory, itself or through another such name, where no form of it asks"""
    asks = {n for n, b in d.items() if all(ASKS.search(x) for x in b if WRITES.search(x) or len(b) == 1)}
    bad = {n for n, b in d.items() if any(WRITES.search(x) and not ASKS.search(x) for x in b)}
    more = True
    while more:
        more = False
        names = re.compile(r'\b(?:%s)\b' % '|'.join(map(re.escape, sorted(bad)))) if bad else None
        for n, b in d.items():
            if n not in bad and n not in asks and names and any(names.search(x) and not ASKS.search(x) for x in b):
                bad.add(n)
                more = True
    return {n for n in bad if not FREE.match(n)}


def uses(gen, bad):
    n = collections.Counter()
    where = collections.defaultdict(set)
    if not bad:
        return n, where
    P = re.compile(r'\b(%s)\(' % '|'.join(sorted(map(re.escape, bad), key=len, reverse=True)))
    for p in sorted(glob.glob(os.path.join(gen, 'hot', 'n_*.h'))):
        inside = False
        for i, l in enumerate(open(p, encoding='utf-8')):
            m = re.search(r' ([fo])_sub_\w+\(PPCContext.*\{$', l.rstrip())
            if m:
                inside = m[1] == 'f'
                continue
            c = l.split('//')[0]
            if inside and not ASKS.search(c):
                for x in P.findall(c):
                    n[x] += 1
                    where[x].add('%s:%d' % (os.path.basename(p), i + 1))
    return n, where


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--gen', default=os.path.join(ROOT, 'app', 'generated'))
    a.add_argument('--all', action='store_true', help='every place, not the first three')
    o = a.parse_args()
    bad = silent(definitions(os.path.join(o.gen, 'renut_pch.h')))
    n, where = uses(o.gen, bad)
    for x, k in n.most_common():
        w = sorted(where[x])
        print('%s: %d places in %d copies write without s.Note (%s)' % (x, k, len({q.split(':')[0] for q in w}), ', '.join(w if o.all else w[:3])))
    print('unrecorded_stores: %d macro(s) in the running copies write guest memory the self-check does not see' % len(n))
    return 1 if n else 0


if __name__ == '__main__':
    sys.exit(main())
