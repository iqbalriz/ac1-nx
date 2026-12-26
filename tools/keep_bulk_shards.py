#!/usr/bin/env python3
"""keep_bulk_shards.py OLD_GENERATED NEW_GENERATED [--dry] (ac1-nx, 2026-12-27)

After a new code generation: every bulk copy back into the shard it was in before, so that the PGO profile stays good.

tools/localize_native.py spreads the bulk copies over app/generated/hot/banjo_hot_bulk_<k>.inc by the size of their headers, the largest
first. One function more or less on the list, or one a little larger, and nearly all of them change places. GCC keeps the counts of a
training run by object file (banjo_hot_shard_<k>.gcda), so a -fprofile-use build then finds none of the moved functions, and the build
does not say so. AC1 2026-12-27: one function taken off the list, and 945 of the other 1,062 changed shards.

Functions the old tree had stay in their shard, in the old order; new ones go to the smallest shard. Which functions there are, and their
text, comes from the new tree alone. Run it before the build (PC and Switch share the files). To see what a build finds of its
profile: tools/pgo_profile_check.py BUILD_DIR."""
import os, re, sys


def shards(tree):
    """[(header lines, {function: its lines})] by shard"""
    out = []
    while True:
        path = os.path.join(tree, 'hot', 'banjo_hot_bulk_%d.inc' % len(out))
        if not os.path.isfile(path): return out
        head, body, now = [], {}, None
        for line in open(path, encoding='utf-8', newline='').read().split('\n'):
            m = re.match(r'#include "n_(\w+)\.h"', line)
            if m: now = m[1]; body[now] = [line]
            elif now is None: head.append(line)
            elif line: body[now].append(line)
        out.append((head, body))


def main():
    args = [a for a in sys.argv[1:] if a != '--dry']
    old, new = shards(args[0]), shards(args[1])
    if not old or len(old) != len(new): sys.exit('keep_bulk_shards: %d shards before, %d now: nothing done' % (len(old), len(new)))
    text, now_in = {}, {}
    for k, (_, body) in enumerate(new):
        for f, lines in body.items(): text[f] = lines; now_in[f] = k
    size = lambda f: os.path.getsize(os.path.join(args[1], 'hot', 'n_%s.h' % f))
    put = [[f for f in body if f in text] for _, body in old]
    had = {f for fs in put for f in fs}; fresh = sorted(set(text) - had, key=lambda f: -size(f))
    total = [sum(map(size, fs)) for fs in put]
    for f in fresh:
        k = total.index(min(total)); put[k].append(f); total[k] += size(f)
    assert sorted(f for fs in put for f in fs) == sorted(text)
    moved = sum(now_in[f] != k for k, fs in enumerate(put) for f in fs if f in had)
    gone = sum(len(body) for _, body in old) - len(had)
    print('keep_bulk_shards: %d copies; %d had changed shards and go back, %d new, %d gone; %d to %d KB a shard'
          % (len(text), moved, len(fresh), gone, min(total) // 1024, max(total) // 1024))
    if '--dry' in sys.argv: return
    for k, fs in enumerate(put):
        head = [re.sub(r'\d+ KB of copies', '%d KB of copies' % (total[k] // 1024), l) for l in new[k][0]]
        data = '\n'.join(head + [l for f in fs for l in text[f]]) + '\n'
        path = os.path.join(args[1], 'hot', 'banjo_hot_bulk_%d.inc' % k)
        if open(path, encoding='utf-8', newline='').read() != data: open(path, 'w', encoding='utf-8', newline='').write(data)


main()
