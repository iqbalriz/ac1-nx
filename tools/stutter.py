"""stutter.py ac1_stutters.bin ELF [LOG] [--top N] [--min MS] [--at FROM TO] [--full] [--sum] (ac1-nx, 2026-12-27)

What every game thread did in the late frames (app/src/ac1_stutter.cpp). The file has, for each sample, pc, lr and the words of the
stack that point into the code. A word is a caller when it follows a call (bl) whose target is the function below it (or a function
that jumps to it); one after an indirect call (blr) is taken only when no such word comes soon after. So old words of the stack drop out.

"Ready without a core": the thread was in no wait, yet its processor time stood still (another thread of its core ran).

--sum: one line a stutter; --full: whole chains; --at: only stutters in these seconds of the log's town clock (or since the file's start)."""
import argparse, bisect, collections, datetime, importlib.util, os, re, struct, sys

ap = argparse.ArgumentParser()
ap.add_argument('file'); ap.add_argument('elf'); ap.add_argument('log', nargs='?')
ap.add_argument('--top', type=int, default=8); ap.add_argument('--min', type=float, default=0)
ap.add_argument('--at', type=float, nargs=2); ap.add_argument('--full', action='store_true'); ap.add_argument('--sum', action='store_true')
o = ap.parse_args()
spec = importlib.util.spec_from_file_location('pt', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'profile_threads.py'))
pt = importlib.util.module_from_spec(spec); spec.loader.exec_module(pt)
A, N = pt.symbols(o.elf)

elf = open(o.elf, 'rb').read()
phoff, = struct.unpack_from('<Q', elf, 32); phsize, phnum = struct.unpack_from('<HH', elf, 54)
SEG = []
for i in range(phnum):
    kind, flags, off, va, _, size, _, _ = struct.unpack_from('<IIQQQQQQ', elf, phoff + i * phsize)
    if kind == 1 and flags & 1: SEG.append((va, size, off))

def insn(a):
    for va, size, off in SEG:
        if va <= a < va + size - 3: return struct.unpack_from('<I', elf, off + a - va)[0]
    return 0

def fn(a):
    return bisect.bisect_right(A, a) - 1

def branch(a, i):
    imm = i & 0x3FFFFFF
    return a + ((imm - (1 << 26) if imm & (1 << 25) else imm) << 2)

jumps = {}
def jumps_to(f, g):
    """whether function f ends in a jump to function g (or to one that does)"""
    def out(k):
        if k not in jumps:
            s = set()
            if 0 <= k < len(A) - 1 and A[k + 1] - A[k] < 1 << 18:
                for a in range(A[k], A[k + 1], 4):
                    i = insn(a)
                    if i & 0xFC000000 == 0x14000000:
                        t = fn(branch(a, i))
                        if t != k: s.add(t)
            jumps[k] = s
        return jumps[k]
    s = out(f)
    return g in s or any(g in out(k) for k in list(s)[:12])

memo = {}
def chain(pc, lr, words):
    key = (pc, lr, words)
    if key in memo: return memo[key]
    cur = fn(pc); out = [cur]; c = [lr] + list(words); i = 0
    def after(w):
        """1: a call of cur, 2: an indirect call, 0: no"""
        if w < 4: return 0
        q = insn(w - 4)
        if q & 0xFC000000 == 0x94000000:
            t = fn(branch(w - 4, q))
            return 1 if t == cur or jumps_to(t, cur) else 0
        return 2 if q & 0xFFFFFC1F == 0xD63F0000 else 0
    while i < len(c):
        k = after(c[i])
        if k == 2:
            for j in range(i + 1, min(i + 7, len(c))):
                if after(c[j]) == 1: i, k = j, 1; break
        if k:
            cur = fn(c[i] - 4); out.append(cur)
        i += 1
    memo[key] = out
    return out

def name(k):
    n = N[k] if 0 <= k < len(N) else '?'
    m = re.search(r'(?:n_|sub_)([0-9A-F]{8})', n)
    return m[1] if m else re.sub(r'^.*::', '', re.sub(r'\(.*|<.*', '', n))[:34]

def names(ch):
    out = []
    for k in ch:
        n = name(k)
        if not out or out[-1] != n: out.append(n)
    return out

d = open(o.file, 'rb').read(); p = 0
def take(f):
    global p
    v = struct.unpack_from('<' + f, d, p); p += struct.calcsize('<' + f); return v
magic, base, c0, c1, hz = take('IQQQQ')
assert magic == 0x31534341, 'not a stutter file'
who = {}; frames = []
try:
    while p < len(d):
        tag, = take('I')
        if tag == ord('N'):
            i, = take('I'); who[i] = d[p:p + 32].split(b'\0')[0].decode('ascii', 'replace'); p += 32
        elif tag == ord('F'):
            a, b, ms, lim, ren, gpu, n = take('QQffffI'); rounds = []; last = {}
            for _ in range(n):
                t, = take('Q'); r = {}
                for i in range(12):
                    k, = take('B')
                    if not k: continue
                    cpu, = take('I')
                    if k == 2:
                        pc, lr, m = take('IIB'); last[i] = (pc, lr, take('%dI' % m))
                    r[i] = (cpu, last[i])
                rounds.append((t, r))
            frames.append((a, b, ms, lim, ren, gpu, rounds, dict(who)))
        else: raise ValueError('tag %X at %d' % (tag, p))
except struct.error: pass  # cut short: the program was closed

zero = frames[0][0] if frames else 0; said = 'since the first stutter'
if o.log:
    T = lambda l: datetime.datetime.strptime(l[1:24], '%Y-%m-%d %H:%M:%S.%f')
    town = ref = None
    for l in open(o.log, errors='replace'):
        if 'schedule: a town' in l: town = T(l)
        m = re.search(r'stutter recorder runs.*tick (\d+) of', l)
        if m: ref = (T(l), int(m[1]))
    if ref:
        zero = ref[1] - ((ref[0] - town).total_seconds() if town else 0) * hz; said = 'of the town clock' if town else 'since the recorder started'
sec = lambda t: (t - zero) / hz
WAIT = re.compile(r'^(svcWait|svcArbitrate|svcSleep|svcSendSync|svcReply|__libnx|condvar|mutexLock|WaitFor|svcSignal)')
LOOP = {'82172030', '828705C8'}

def told(n, i, w):
    """the innermost game functions of a chain, with what it waits in, and for a task thread the task's own function last"""
    g = [x for x in n if re.fullmatch(r'[0-9A-F]{8}', x)]
    host = [x for x in n[:n.index(g[0])] if not WAIT.match(x)] if g and g[0] in n else n[:3]
    if w.startswith('TaskThread'):
        k = next((j for j, x in enumerate(g) if x in LOOP), len(g))
        if k == 0 or g[:k] == ['828EB838']: return 'idle'
        g = g[:k]
    s = ' < '.join(g if o.full or len(g) < 9 else g[:6] + ['..'] + g[-2:])
    return ((' '.join(host[-2:]) + ' < ') if host else '') + s if s else ' < '.join(n[:4])

print('%d stutters; times in seconds %s' % (len(frames), said))
pick = [f for f in frames if f[2] - f[3] >= o.min and (not o.at or o.at[0] <= sec(f[1]) <= o.at[1])]
if not o.at: pick = sorted(sorted(pick, key=lambda f: -(f[2] - f[3]))[:len(pick) if o.sum else o.top], key=lambda f: f[1])
for a, b, ms, lim, ren, gpu, rounds, w in pick:
    head = '%.1f ms of work (%.1f with the limiter) at %.1f s; render %.1f, GPU %.1f; %d rounds' % (ms - lim, ms, sec(b), ren, gpu, len(rounds))
    if not rounds: print('\n=== ' + head); continue
    rows = []
    for i in sorted(w, key=lambda i: w[i]):
        seq = [(t, r[i][0], names(chain(*r[i][1]))) for t, r in rounds if i in r]
        if not seq: continue
        runs = []
        for q, (t, cpu, n) in enumerate(seq):
            x = told(n, i, w[i])
            if runs and runs[-1][2] == x: runs[-1][1] = t; runs[-1][4] = cpu
            else: runs.append([t, t, x, cpu, cpu])
        for q in range(len(runs) - 1): runs[q][1] = runs[q + 1][0]; runs[q][4] = runs[q + 1][3]
        # ready without a core: not in a wait at either end of a step, and the processor time stood behind the clock
        held = sum(max(0.0, (t1 - t0) / hz * 1000 - (c1 - c0) / 1000) for (t0, c0, n0), (t1, c1, n1) in zip(seq, seq[1:])
                   if not WAIT.match(n0[0]) and not WAIT.match(n1[0]))
        rows.append((w[i], runs, (seq[-1][1] - seq[0][1]) / 1000, held))
    if o.sum:
        busy = ', '.join('%s %.0f%s' % (n.split(' ')[0][:14], c, '+%.0f' % h if h >= 3 else '') for n, _, c, h in rows)
        print('=== %s | ms used (+ ready without a core): %s' % (head, busy)); continue
    print('\n=== ' + head)
    for n, runs, cpu, held in rows:
        print('  %-18s %5.1f ms used%s' % (n[:18], cpu, ', %.0f ms ready without a core' % held if held >= 3 else ''))
        for t0, t1, x, c0_, c1_ in runs:
            if x == 'idle' or (t1 - t0) / hz * 1000 < max(3.0, (ms - lim) * 0.05): continue
            print('      %5.1f to %5.1f  %s%s' % ((t0 - a) / hz * 1000, (t1 - a) / hz * 1000, x, '  [%.1f ms used]' % ((c1_ - c0_) / 1000)))
