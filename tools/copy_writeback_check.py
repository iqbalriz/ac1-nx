#!/usr/bin/env python3
"""Port 1240 (2026-12-26): every register a machine copy changes is in the context again at each of its returns.

kanelynch-nx (iqbalriz) met a copy (its sub_82309D78) that returned another r3 than the original: the value it had put in its C++ local
was not written back, and the caller got a callee's. The PC's guard found it only because that function was reached; the Switch has no
guard. This reads the generated copies (app/generated/hot/n_*.h) and checks it for all of them, on every path, without running anything:
a forward data flow over the text of each root copy, a register being either in its local only (after an assignment, or a call of a
member that takes it by reference and assigns it) or in the context too (after `ctx.r = l_r` or `l_r = ctx.r`). At a return only the
registers the guard does not compare (the copy's own kSkip) may be in their local only, and r1 and r13 (they come back to the value they
had). Port 1291's rule 602g (tools/batch9/p602.py) leaves a store out where the context has the value already, often because a member of
the copy has stored it: so a member is followed too (tabletennis-nx, 2026-12-28; before, every register a member assigns counted as
lost behind it, and 175 of Table Tennis' 1,313 copies were named). For each register it takes by reference under its own name: is it in
the context at the member's returns, when it was so on entry and when it was not? Where a member stores to a context register it was not
handed (ctx.r7.u64 = ..), the caller's local of that name is no longer what the context has. Beautiful Katamari: 1,588 copies, 0 (kanelynch-nx's own extra pass, inline_save_rest.py,
which is not in the base, is the suspect there).

  python tools/copy_writeback_check.py [--hot app/generated/hot] [--show N]        exit 1 when a copy leaves a register behind
"""
import argparse
import glob
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor
FN = re.compile(r'^(?:\[\[[^\]]*\]\] |BANJO_HOT_\w+ |static |inline )*(?:static )?(?:inline )?void f_(\w+)\((.*)\) \{$')
STOP = re.compile(r'(?:else )?if \(s\.(?:Stopped|Open)\(\)\) return;')
LAB = re.compile(r'^(\w+):')
FLAG = re.compile(r'if \((t\d+_+\d+)\)')  # ac1-nx (2026-12-29): a branch on a joined test's flag alone
BOTH = re.compile(r'ctx\.(\w+) = (rex_t_\w+); l_\1 = \2;')  # .. and a tiny callee's result, given to both (tools/tiny_calls.py)
BACK = re.compile(r'\bl_(\w+) = t\d+_+\d+_l_\1;')  # .. and what it puts back
TOK = re.compile(r'ctx\.(?P<so>\w+)(?:\.u64)? = (?:l_(?P=so)(?:\.u64)?;|x_(?P=so)_;|REX_FRAME_ARG\()'                    # store out
                 r'|l_(?P<si>\w+) = ctx\.(?P=si);'                    # load back
                 r'|\bf_(?P<call>\w+)\(ctx, base, s(?P<args>[^()]*)\)'
                 r'|\bl_(?P<asg>\w+?)(?:\.\w+(?:\[[^\]]*\])?)? (?:[-+|&^]|<<|>>)?=(?!=)'
                 r'|\bgoto (?P<goto>\w+);|\breturn\b[^;]*;|simde_mm_store_\w+\((?:\([^()]*\))?l_(?P<vst>\w+)\.'
                 r'|\bl_(?P<cmp>c?r?\w+)\.compare'
                 r'|\bctx\.(?P<cw>[rfv]\d+)(?:\.\w+(?:\[[^\]]*\])?)? (?:[-+|&^]|<<|>>)?=(?!=)'
                 r'|\b(?:__imp__)?sub_(?P<out>[0-9A-F]{8})\(ctx, base\)')
KSKIP = re.compile(r'RegSkip kSkip = \{0x(\w+?)u, 0x(\w+?)u, \{0x(\w+?)ull, 0x(\w+?)ull\}, 0x(\w+?)u, (true|false), (true|false)\}')
def parse(path):
    s = open(path, encoding='utf-8', errors='replace').read(); L = s.split('\n'); fns = {}; i = 0
    while i < len(L):
        m = FN.match(L[i])
        if m:
            j = i + 1
            while j < len(L) and L[j] != '}': j += 1
            fns[m.group(1)] = (m.group(2), i + 1, L[i + 1:j]); i = j
        i += 1
    m = KSKIP.search(s); sk = set()
    if m:
        g, f, v0, v1, cr = (int(m.group(k), 16) for k in range(1, 6))
        sk = {'r%d' % n for n in range(32) if g >> n & 1} | {'f%d' % n for n in range(32) if f >> n & 1}
        sk |= {'v%d' % n for n in range(128) if (v0 | v1 << 64) >> n & 1} | {'cr%d' % n for n in range(8) if cr >> n & 1}
        if m.group(6) == 'true': sk.add('ctr')
        if m.group(7) == 'true': sk.add('xer')
    return s, fns, sk
def branches(line):
    """A line's code as [('text', code) or ('if', [branch, ..])], a branch the same or None (no else); None where it is not whole."""
    s = line.split('  // ')[0].strip(); at = 0
    def close(i, a, z):
        d = 0
        for j in range(i, len(s)):
            if s[j] == a: d += 1
            elif s[j] == z:
                d -= 1
                if not d: return j
        raise ValueError
    def statement():
        nonlocal at
        while at < len(s) and s[at] in ' \t': at += 1
        if s[at] == '{':
            end = close(at, '{', '}'); at += 1; r = sequence(end); at = end + 1; return r
        if m := re.compile(r'if (?:constexpr )?\(').match(s, at):
            c = close(m.end() - 1, '(', ')'); head = s[at:c + 1]; at = c + 1
            while a := re.compile(r'\s*\[\[\w+(?:::\w+)?\]\]').match(s, at): at = a.end()
            r = [statement(), None]
            if e := re.compile(r'\s*else\b').match(s, at):
                at = e.end()
                while a := re.compile(r'\s*\[\[\w+(?:::\w+)?\]\]').match(s, at): at = a.end()
                r[1] = statement()
            return [('text', head), ('if', r, head)]
        d = 0
        for j in range(at, len(s)):
            if s[j] in '([{': d += 1
            elif s[j] in ')]}': d -= 1
            elif s[j] == ';' and not d: r = [('text', s[at:j + 1])]; at = j + 1; return r
        raise ValueError
    def sequence(end):
        nonlocal at
        r = []
        while at < end:
            if s[at] in ' \t;': at += 1
            else: r += statement()
        return r
    try: return sequence(len(s))
    except (ValueError, IndexError): return None
def one(path, sure=None):
    s, fns, skip = parse(path); root = 'sub_' + os.path.basename(path)[2:-2]; bad = []
    if root not in fns: return path, ['no root'], 0
    refs = {f: re.findall(r'& ?(?:__restrict )?l_(\w+)', a) for f, (a, _, _) in fns.items()}
    # (by their places in the whole list: an argument may be l_, t_ or m_ (a member's own r1) or the context's own register, ctx.r4)
    place = {f: [(m.group(1) if (m := re.search(r'& ?(?:__restrict )?l_(\w+)$', p.strip())) else None) for p in a.split(',')[3:]] for f, (a, _, _) in fns.items()}
    pairs = lambda t: [(p, a.strip()) for p, a in zip(place[t.group('call')], t.group('args').split(',')[1:]) if p]
    asg = {f: set() for f in fns}
    for f, (_, _, b) in fns.items():
        for l in b:
            for t in TOK.finditer(l):
                x = t.group('asg') or t.group('vst') or t.group('cmp') or t.group('si')
                if x: asg[f].add(x)
    ch = True
    while ch:
        ch = False
        for f, (_, _, b) in fns.items():
            for l in b:
                for t in TOK.finditer(l):
                    c = t.group('call')
                    if c in refs and refs[c]:
                        new = {a[2:] for p, a in pairs(t) if p in asg[c] and a.startswith('l_')} - asg[f]
                        if new: asg[f] |= new; ch = True
    memo = {}

    def member(c):
        """(lost at a return when all was in the context on entry, lost when nothing was, context registers it writes itself)"""
        if c not in memo:
            memo[c] = (set(refs[c]), set(refs[c]), set())  # (a member that calls itself: nothing is known)
            memo[c] = (walk(c, frozenset())[0], walk(c, frozenset(refs[c]))[0], writes(c))
        return memo[c]

    def writes(c):
        w = set()
        for l in fns[c][2]:
            for t in TOK.finditer(l):
                if t.group('cw'): w.add(t.group('cw'))
                elif t.group('call') in fns: w |= member(t.group('call'))[2]
        return w - set(refs[c])

    def effect(t, cur, own):
        """what one token of a straight piece of code does to the registers that are in their local only"""
        if t.group('so'): cur.discard(t.group('so'))
        elif t.group('si'): cur.discard(t.group('si'))
        elif t.group('out'):
            if sure: cur -= sure.get(t.group('out'), frozenset())  # (what the callee writes on every way: the context has it, a reload nobody reads was left out)
        elif t.group('cw'):
            if t.group('cw') in own: cur.add(t.group('cw'))
        elif t.group('call'):
            if (c := t.group('call')) in fns:
                lost, kept, wr = member(c)
                for p, a in pairs(t):
                    if not a.startswith('l_'): continue
                    a = a[2:]
                    if a != p:
                        if p in asg[c]: cur.add(a)
                    elif p in lost or a in cur and p in kept: cur.add(a)
                    else: cur.discard(a)
                cur |= wr & own
        else: cur.add(t.group('asg') or t.group('vst') or t.group('cmp'))

    def walk(name, first):
        """(what is in its local only at some return, [(line, registers, text)], returns seen) of one function of the copy"""
        _, at0, b = fns[name]; found = []; rets = 0; gone = set()
        own = set(refs[name]) | {x for l in b for x in re.findall(r'^\s*PPC\w+ l_(\w+)\b', l)}
        lab = {LAB.match(l.strip()).group(1): i for i, l in enumerate(b) if LAB.match(l.strip()) and not l.strip().startswith('default')}
        def before(at, flag):
            """What was in its local only in front of the line that set 'flag' (rules 1167, 1205c, 1211 of tools/batch9/r.py: two forward
            branches made one. What the second needs is worked out before the first is taken; on the first's way out those locals hold
            nothing meant, the context has what it had, and what is still read there is put back from its copy, BACK). None where more than
            register work stands between the two, or the flag is one of a chain."""
            for z in range(at - 1, max(-1, at - 40), -1):
                if m := re.match(r'\s*%s = (.*)' % flag, b[z]):
                    if re.search(r'\b%s\b' % flag, m.group(1).split(';')[0]): return None
                    asks.setdefault(z, set()).add(at); return ins[z]
                if LAB.match(b[z].strip()) or re.search(r'\b(?:goto|return|if|switch|case|f_\w+|ctx\.r\d+\S* =)\b', b[z].split('  // ')[0]): return None
            return None
        asks = {}  # the line of a flag -> the lines that ask for the state in front of it

        def follow(tree, state, out, at, back=False):
            """(the state behind it or None, (returns, what is local at them), the registers lost at one)"""
            rets = 0; gone = set(); left = set(); cur = set(state)
            for kind, x, *head in tree:
                if kind == 'text':
                    for t in TOK.finditer(x if not back else BACK.sub('', x)):
                        if t.group('goto'): out.append((t.group('goto'), frozenset(cur))); return None, (rets, gone), left
                        if t.group(0).startswith('return'):
                            rets += 1; gone |= cur; left |= {r for r in cur if r not in skip}; return None, (rets, gone), left
                        effect(t, cur, own)
                else:  # the branches of one if; None among them: it has no else
                    ends = []
                    kept = before(at, m.group(1)) if (m := FLAG.fullmatch(head[0])) else None
                    for k, branch in enumerate(x):
                        if branch is None: e, r, more = frozenset(cur), (0, set()), set()
                        elif k == 0 and kept is not None: e, r, more = follow(branch, kept, out, at, True)
                        else: e, r, more = follow(branch, frozenset(cur), out, at, back)
                        rets += r[0]; gone |= r[1]; left |= more
                        if e is not None: ends.append(e)
                    if not ends: return None, (rets, gone), left
                    cur = set().union(*ends)
            return frozenset(cur), (rets, gone), left
        ins = [None] * (len(b) + 1); ins[0] = first; work = [0]
        while work:
            i = work.pop()
            if i >= len(b):
                if i == len(b) and ins[i]: gone |= ins[i]
                continue
            cur = set(ins[i]); l = BOTH.sub(r'l_\1 = ctx.\1;', STOP.sub('', b[i])); out = []; term = False
            if re.match(r'\s*(?:if \(|\{)', l) and l.count('{') == l.count('}') and (tree := branches(l)) is not None:
                # ac1-nx (2026-12-29): a whole if / else if / else on one line: each branch from the state before it, and behind it what any of
                # them left. (Read from left to right, the second one began with what the first had done: 20 of Assassin's Creed's 1,083
                # copies were named for a goto in an else, and a branch that writes nothing back passed behind one that does.)
                end, r, left = follow(tree, frozenset(cur), out, i); rets += r[0]; gone |= r[1]
                if left: found.append((at0 + i + 1, tuple(sorted(left)), l.strip()[:150]))
                if end is not None: out.append((i + 1, end))
                for j, st in [(lab.get(j) if isinstance(j, str) else j, st) for j, st in out]:
                    if j is None: continue
                    n = st if ins[j] is None else ins[j] | st
                    if n != ins[j]: ins[j] = n; work.append(j); work.extend(asks.get(j, ()))
                continue
            # (a case's own code behind its label: every case is reached from the switch, below, so its goto ends it, as a trap or __builtin_unreachable does)
            cond = bool(re.match(r'\s*(?:(?:case [^:]*|default):\s*)?(?:if \(|\} else|switch)', l))
            if re.search(r'(?:^|[:;{])\s*__builtin_(?:unreachable|trap|debugtrap)\(\);\s*\}?\s*(?://.*)?$', l) and not re.search(r'\bif \(|\bswitch \(', l): term = True
            for t in TOK.finditer(l):
                g = t.group(0)
                if t.group('so'): cur.discard(t.group('so'))
                elif t.group('si'): cur.discard(t.group('si'))
                elif t.group('out'):
                    if sure: cur -= sure.get(t.group('out'), frozenset())
                elif t.group('goto'):
                    out.append((lab.get(t.group('goto')), frozenset(cur)))
                    if not cond: term = True; break
                    # what follows on the line belongs to the branch taken or not: go on with the state before the block
                    cur = set(ins[i])
                elif g.startswith('return'):
                    rets += 1; gone |= cur; left = {r for r in cur if r not in skip}
                    if left: found.append((at0 + i + 1, tuple(sorted(left)), l.strip()[:150]))
                    if not cond: term = True; break
                    cur = set(ins[i])
                elif t.group('cw'):
                    if t.group('cw') in own: cur.add(t.group('cw'))
                elif t.group('call'):
                    c = t.group('call')
                    if c in fns:
                        lost, kept, wr = member(c)
                        for p, a in pairs(t):
                            if not a.startswith('l_'): continue
                            a = a[2:]
                            if a != p:
                                if p in asg[c]: cur.add(a)
                            elif p in lost or a in cur and p in kept: cur.add(a)
                            else: cur.discard(a)
                        cur |= wr & own
                else: cur.add((t.group('asg') or t.group('vst') or t.group('cmp')))
            if re.match(r'\s*switch \(', l) and l.count('{') > l.count('}'):
                # ac1-nx (2026-12-29): to each of its cases. A `case 3:` on a line of its own stands behind the goto of case 2: only the first was followed.
                d = 1; q = i + 1
                while q < len(b) and d > 0:
                    if d == 1 and re.match(r'\s*(?:case\b|default\b)', b[q]): out.append((q, frozenset(cur)))
                    d += b[q].count('{') - b[q].count('}'); q += 1
            if not term: out.append((i + 1, frozenset(cur)))
            for j, st in out:
                if j is None: continue
                n = st if ins[j] is None else ins[j] | st
                if n != ins[j]: ins[j] = n; work.append(j); work.extend(asks.get(j, ()))
        return gone, found, rets

    _, bad, rets = walk(root, frozenset())
    d = {}
    for ln, r, t in bad: d.setdefault(ln, (r, t))
    return path, [(ln, *v) for ln, v in sorted(d.items())], rets
def left(path, sure=None):
    """[(line, registers, text)] of the root copy's returns that leave a register in its local (r1, r13 aside)."""
    out = []
    for b in one(path, sure)[1]:
        if b != 'no root' and 'REX_SKIP_COPY(' not in b[2]:  # (a macro with a guard's `return` in its arguments)
            r = tuple(x for x in b[1] if x not in ('r1', 'r13'))
            if r:
                out.append((b[0], r, b[2]))
    return path, out


def surely_written(gen, wanted):
    """{callee: registers it writes on every way from its entry to a return}, from the guest instructions of the plain code: what may be left
    as it was on some way, over the calls too, to a fixed point from nothing; a call through a pointer or out of the tree may leave everything.
    (ac1-nx, 2026-12-29: `ctx.r7 = l_r7; sub_A(ctx, base); l_r7 = ctx.r7;` loses both its sides where A reads no r7, always writes it, and only
    the return behind it wants it: rules 645b and 5312 of tools/batch9. The context is right, the local old.)"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import reg_liveness as rl
    lds = rl.lds; lds.load_mid_asm_hooks(gen); rl.parse_function.__globals__['MID_ASM_HOOKS'] = lds.MID_ASM_HOOKS; bodies = lds.functions(gen); parsed = {}; todo = [int(a, 16) for a in wanted]
    while todo:
        a = todo.pop()
        if a in parsed or a not in bodies: continue
        parsed[a] = rl.parse_function(bodies[a][1])
        todo += [n.call[0] for n in parsed[a] if n.call]
    keep = {a: 0 for a in parsed}; change = True
    while change:
        change = False
        for a, nodes in parsed.items():
            state = [None] * len(nodes); out = 0; work = []
            if nodes: state[0] = rl.ALL; work = [0]
            else: out = rl.ALL
            while work:
                i = work.pop(); n = nodes[i]; x = state[i] & ~n.defn
                if n.call and not n.indirect: x &= keep.get(n.call[0], rl.ALL)
                if n.exit: out |= x
                for j in n.succ:
                    if state[j] is None or x & ~state[j]: state[j] = x | (state[j] or 0); work.append(j)
            if out & ~keep[a]: keep[a] |= out; change = True
    names = [('r%d' % i, rl.R(i)) for i in range(32)] + [('f%d' % i, rl.F(i)) for i in range(32)] + [('v%d' % i, rl.V(i)) for i in range(128)]
    return {'%08X' % a: frozenset(n for n, m in names if not k & m) for a, k in keep.items()}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--hot', default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'app', 'generated', 'hot'))
    ap.add_argument('--show', type=int, default=10)
    a = ap.parse_args()
    files = sorted(glob.glob(os.path.join(a.hot, 'n_*.h')))
    if not files:
        print('copy_writeback_check: no copies in ' + a.hot)
        return 0
    with ProcessPoolExecutor(max(1, min(10, (os.cpu_count() or 2) - 1))) as pool:
        bad = [(p, b) for p, b in pool.map(left, files, chunksize=40) if b]
    if bad:  # the calls behind which only the callee's value counts
        calls = {m for p, _ in bad for m in re.findall(r'\bsub_([0-9A-F]{8})\(ctx, base\)', open(p, encoding='utf-8', errors='replace').read())}
        sure = surely_written(os.path.dirname(os.path.abspath(a.hot)), calls); was = len(bad)
        bad = [(p, b) for p, b in (left(p, sure) for p, _ in bad) if b]
        print('copy_writeback_check: %d copies have an old local behind a call that surely writes the register' % (was - len(bad)))
    print('copy_writeback_check: %d copies, %d leave a register in its local at a return' % (len(files), len(bad)))
    for p, b in bad[:a.show]:
        print('  %s:%d %s: %s' % (os.path.basename(p), b[0][0], ' '.join(b[0][1]), b[0][2]))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
