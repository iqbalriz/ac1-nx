#!/usr/bin/env python3
"""The fault handler's emulation of a memory access (sdk/src/core/rex_decode.h) against QEMU's Arm model (pip package unicorn), and
the rule for faults tried again (fault_retry_rule.h). Needs clang++ on the PC.

  python tools/tests/rex_decode_test.py [cases a form]

Every form: random fields, registers and memory; the registers, the memory and the base register afterwards must agree, and an
encoding the model refuses must not be decoded."""
import ctypes, os, random, subprocess, sys, tempfile
try:
    import unicorn as U
    from unicorn import arm64_const as A
except ImportError:
    sys.exit('rex_decode_test: needs the package unicorn (pip install unicorn)')
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CASES = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
CLANG = os.environ.get('CLANGXX') or r'C:\Program Files\LLVM\bin\clang++.exe'
SWITCH_H = '''#pragma once
#include <stdint.h>
typedef union { uint64_t x; uint32_t w; } CpuRegister;
typedef struct { uint64_t lo, hi; } FpuRegister;
typedef struct { CpuRegister cpu_gprs[29], fp, lr, sp, pc; FpuRegister fpu_gprs[32]; } ThreadExceptionDump;
'''
LIB = '''#include "rex_decode.h"
#include "fault_retry_rule.h"
#include <cstdio>
extern "C" __declspec(dllexport) int Run(ThreadExceptionDump* c, uint32_t insn, uint8_t* mem, uint64_t at, uint64_t size) {
  RexAccess a;
  if (!RexDecodeAccess(c, insn, &a)) return 0;
  const uint64_t n = RexAccessBytes(&a);
  if (a.address < at || a.address + n > at + size) return -1;
  RexEmulateAccess(c, &a, mem + (a.address - at));
  return (int)n;
}
// The guard: the bad case ends between 2 s and 2.1 s at 8 us a try; the ordinary ones never.
extern "C" __declspec(dllexport) int Guard() {
  using rex::switch_fault::RetryGuard;
  static RetryGuard g, h, k, m;
  uint64_t t = 1000, i = 0;
  while (g.Again(0x5000, 1, 2, t)) { t += 8000; if (++i > 1000000) return 1; }
  if (t < 2000000000ull || t > 2100000000ull) return 2;
  for (i = 0, t = 0; i < 1000000; ++i, t += 8000) if (!h.Again(0x5000, 1, i & 1 ? 2 : 3, t)) return 3;     // two addresses in turn
  for (i = 0, t = 0; i < 100000; ++i, t += 150000000) if (!k.Again(0x5000, 1, 2, t)) return 4;             // now and then
  for (i = 0, t = 0; i < 19000; ++i, t += 1000000) if (!m.Again(0x5000, 1, 2, t)) return 5;                // long, but not many
  return rex::switch_fault::IsAlignmentFault(0x92000021) && !rex::switch_fault::IsAlignmentFault(0x92000007) ? 0 : 6;
}
'''
class Dump(ctypes.Structure):
    _fields_ = [('x', ctypes.c_uint64 * 33), ('v', ctypes.c_uint8 * 512)]
R = random.Random(20261229)
b = R.getrandbits
FORMS = {
    'whole registers':         lambda: 0x0C000000 | b(1) << 30 | b(1) << 22 | R.choice([0, 2, 4, 6, 7, 8, 10, b(4)]) << 12 | b(2) << 10,
    'whole registers, post':   lambda: 0x0C800000 | b(1) << 30 | b(1) << 22 | R.choice([31, b(5)]) << 16 | R.choice([0, 2, 4, 6, 7, 8, 10, b(4)]) << 12 | b(2) << 10,
    'one lane or every lane':  lambda: 0x0D000000 | b(1) << 30 | b(2) << 21 | b(6) << 10,
    'one lane, post':          lambda: 0x0D800000 | b(1) << 30 | b(2) << 21 | R.choice([31, b(5)]) << 16 | b(6) << 10,
    'load-acquire':            lambda: 0x08DFFC00 | b(2) << 30,
    'pairs':                   lambda: 0x28000000 | b(2) << 30 | b(1) << 26 | b(3) << 22 | R.randrange(-8, 8) % 128 << 15 | b(5) << 10,
    'single, immediate':       lambda: 0x39000000 | b(2) << 30 | b(1) << 26 | b(2) << 22 | b(5) << 10,
    'single, 9 bits':          lambda: 0x38000000 | b(2) << 30 | b(1) << 26 | b(2) << 22 | R.randrange(-128, 128) % 512 << 12 | R.choice([0, 1, 3]) << 10,
    'single, index':           lambda: 0x38200800 | b(2) << 30 | b(1) << 26 | b(2) << 22 | 28 << 16 | R.choice([2, 3, 6, 7]) << 13 | b(1) << 12,
}
CODE, MEM, SIZE = 0x10000, 0x200000, 0x4000
XR = [A.UC_ARM64_REG_X0 + i for i in range(29)] + [A.UC_ARM64_REG_X29, A.UC_ARM64_REG_X30, A.UC_ARM64_REG_SP]
VR = [A.UC_ARM64_REG_Q0 + i for i in range(32)]

def undefined(name, insn):
    """Arm leaves the result open (no compiler writes these): a base register that is also transferred, with a writeback; a pair
    loaded into one register."""
    rn, rt, rt2, simd, load = insn >> 5 & 31, insn & 31, insn >> 10 & 31, insn >> 26 & 1, insn >> 22 & 1
    if name == 'pairs':
        return (load and rt == rt2) or (not simd and insn >> 23 & 1 and rn != 31 and rn in (rt, rt2))
    return name == 'single, 9 bits' and not simd and insn >> 10 & 1 and rn != 31 and rn == rt

def main():
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        open(d + '/switch.h', 'w').write(SWITCH_H)
        open(d + '/t.cpp', 'w').write(LIB)
        subprocess.check_call([CLANG, '-O1', '-std=c++20', '-shared', '-I' + d, '-I' + ROOT + '/sdk/src/core', d + '/t.cpp', '-o', d + '/t.dll'])
        lib = ctypes.CDLL(d + '/t.dll')
        lib.Run.argtypes = [ctypes.POINTER(Dump), ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64]
        bad = lib.Guard()
        print('the guard:', 'ok' if not bad else 'WRONG (%d)' % bad)
        uc = U.Uc(U.UC_ARCH_ARM64, U.UC_MODE_ARM)
        uc.mem_map(CODE, 0x1000)
        uc.mem_map(MEM, SIZE)
        uc.reg_write(A.UC_ARM64_REG_CPACR_EL1, 3 << 20)
        for name, make in FORMS.items():
            same = refused = skipped = wrong = 0
            for _ in range(CASES):
                rn, rt = R.choice([b(5) % 28, 31]), b(5)
                insn = make() | rn << 5 | rt
                if undefined(name, insn):
                    skipped += 1
                    continue
                mem = R.randbytes(SIZE)
                x = [b(64) for _ in range(32)]
                v = R.randbytes(512)
                x[28] = R.choice([b(7), (1 << 32) - 1 - b(6)]) if name == 'single, index' else b(64)
                x[rn] = MEM + SIZE // 2 + b(8) * 16
                if name == 'load-acquire' : x[rn] &= ~15
                uc.reg_write_batch([(r, k) for r, k in zip(XR, x)] + [(r, int.from_bytes(v[i * 16:i * 16 + 16], 'little')) for i, r in enumerate(VR)])
                uc.mem_write(MEM, mem)
                uc.mem_write(CODE, insn.to_bytes(4, 'little'))
                uc.ctl_remove_cache(CODE, CODE + 4)
                try:
                    uc.emu_start(CODE, CODE + 4, 0, 1)
                    ok = True
                except U.UcError as e:
                    ok = False
                    if e.errno in (U.UC_ERR_READ_UNMAPPED, U.UC_ERR_WRITE_UNMAPPED):
                        skipped += 1
                        continue
                c = Dump()
                for i in range(32): c.x[i] = x[i]
                ctypes.memmove(c.v, v, 512)
                m = ctypes.create_string_buffer(mem, SIZE)
                n = lib.Run(ctypes.byref(c), insn, m, MEM, SIZE)
                if n == -1:
                    skipped += 1
                    continue
                if not ok or n == 0:
                    # Not decoded though the model runs it: a prefetch does nothing and never faults.
                    prefetch = ok and (insn & 0xFFC00000) in (0xF9800000, 0xF8800000)
                    if (not ok and n == 0) or prefetch: refused += 1; continue
                    wrong += 1
                    if wrong < 6: print('  %08x: the model %s it, the decoder says %d' % (insn, 'runs' if ok else 'refuses', n))
                    continue
                gx, gv = [uc.reg_read(r) for r in XR], b''.join(uc.reg_read(r).to_bytes(16, 'little') for r in VR)
                if gx == list(c.x)[:32] and gv == bytes(c.v) and bytes(uc.mem_read(MEM, SIZE)) == m.raw: same += 1
                else:
                    wrong += 1
                    if wrong < 6: print('  %08x differs: x %s, v %s' % (insn, [i for i in range(32) if gx[i] != c.x[i]], [i for i in range(32) if gv[i * 16:i * 16 + 16] != bytes(c.v)[i * 16:i * 16 + 16]]))
            print('%-24s %6d the same, %5d refused by both, %4d left out, %d WRONG' % (name, same, refused, skipped, wrong))
            bad |= wrong
    return 1 if bad else 0

sys.exit(main())
