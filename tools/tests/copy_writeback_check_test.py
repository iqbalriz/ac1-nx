#!/usr/bin/env python3
"""Port 1240: tools/copy_writeback_check.py on small copies: a result written back at every return passes; one path that forgets it
is found (a plain return, a return behind a goto, a register a member changes by reference); one in kSkip, r1, and a return the guard
makes (s.Stopped()) are no findings; arguments that are temporaries (t_) do not shift the member's registers.
  python tools/tests/copy_writeback_check_test.py"""
import os
import sys
import tempfile

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, TOOLS)
import copy_writeback_check as c  # noqa: E402

failures = 0
d = tempfile.mkdtemp(prefix='copy_wb_')
HEAD = 'template <class S>\nBANJO_HOT_ROOT_SPEC static void f_sub_82000000(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {\n'
MEMBER = ('[[gnu::always_inline]] static inline void f_sub_82000100(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s, '
          'PPCRegister& l_f1, PPCRegister& l_r3, PPCRegister& l_r4) {\n\tl_r3.s64 = 1;\n}\n')


def case(name, body, want, gpr=0x1FE0, extra=''):
    global failures
    p = os.path.join(d, 'n_82000000.h')
    open(p, 'w').write(extra + HEAD + ''.join('\t' + l + '\n' for l in body) + '}\n'
                       'inline constexpr ::banjo::hot::RegSkip kSkip = {0x%08Xu, 0x00003FE1u, {0x0ull, 0x0ull}, 0xE3u, true, true};\n' % gpr)
    got = [b[1] for b in c.left(p)[1]]
    if got != want:
        failures += 1
        print('FAIL: %s: got %s, want %s' % (name, got, want))


IN = ['PPCRegister l_r1 = ctx.r1;', 'PPCRegister l_r3 = ctx.r3;', 'PPCRegister l_r11 = ctx.r11;', 'l_r1.u64 = l_r1.u64 - 96;']
OUT = '{ ctx.r3 = l_r3; REX_CARD_FLUSH(); return; }'
case('written back', IN + ['l_r3.s64 = 5;', OUT], [])
case('forgotten', IN + ['l_r3.s64 = 5;', '{ REX_CARD_FLUSH(); return; }'], [('r3',)])
case('one path forgets it', IN + ['if (cr6.eq) goto loc_82000040;', 'l_r3.s64 = 5;', OUT, 'loc_82000040:', 'l_r3.u64 = l_r11.u64;',
                                  '{ REX_CARD_FLUSH(); return; }'], [('r3',)])
case('the other path has it stored already', IN + ['l_r3.s64 = 5;', 'ctx.r3 = l_r3;', 'if (cr6.eq) goto loc_82000040;', 'l_r3.s64 = 6;', OUT,
                                                   'loc_82000040:', '{ REX_CARD_FLUSH(); return; }'], [])
case('a conditional return', IN + ['l_r3.s64 = 5;', 'if (cr6.eq) { REX_CARD_FLUSH(); return; }', OUT], [('r3',)])
case('dead after the function (kSkip)', IN + ['l_r11.s64 = 5;', '{ REX_CARD_FLUSH(); return; }'], [])
case('the guard\'s own return', IN + ['l_r3.s64 = 5;', 'if (s.Stopped()) return;', OUT], [])
call = 'f_sub_82000100(ctx, base, s, t_f1, l_r3, l_r11, rex_card_run);'
case('a member changes it by reference', IN + [call, '{ REX_CARD_FLUSH(); return; }'], [('r3',)], extra=MEMBER)
case('... written back', IN + [call, OUT], [], extra=MEMBER)
case('... into a temporary', IN + [call.replace('l_r3', 't_r3'), '{ REX_CARD_FLUSH(); return; }'], [], extra=MEMBER)
case('loaded after a real call', IN + ['l_r3.s64 = 5;', '{ ctx.r3 = l_r3; sub_82000200(ctx, base); l_r3 = ctx.r3; }', '{ REX_CARD_FLUSH(); return; }'], [])
# Rule 602g's copies (tabletennis-nx, 2026-12-28): the member has stored it, so the root does not
STORES = MEMBER.replace('l_r3.s64 = 1;', 'l_r3.s64 = 1;\n\tctx.r3 = l_r3;')
case('the member stored it itself', IN + [call, '{ REX_CARD_FLUSH(); return; }'], [], extra=STORES)
case('... on one of its ways only', IN + [call, '{ REX_CARD_FLUSH(); return; }'], [('r3',)],
     extra=MEMBER.replace('l_r3.s64 = 1;', 'l_r3.s64 = 1;\n\tif (cr6.eq) goto loc_82000104;\n\tctx.r3 = l_r3;\nloc_82000104:'))
case('a member that only reads keeps what was stored', IN + ['l_r3.s64 = 5;', 'ctx.r3 = l_r3;', call, '{ REX_CARD_FLUSH(); return; }'], [],
     extra=MEMBER.replace('l_r3.s64 = 1;', 'l_r4.u64 = l_r3.u64;'))
case('a member that only reads does not store', IN + ['l_r3.s64 = 5;', call, '{ REX_CARD_FLUSH(); return; }'], [('r3',)],
     extra=MEMBER.replace('l_r3.s64 = 1;', 'l_r4.u64 = l_r3.u64;'))
case('the context\'s own register and m_r1 as arguments', IN + [call.replace('t_f1', 'ctx.f1'), '{ REX_CARD_FLUSH(); return; }'], [('r3',)], extra=MEMBER)
case('a member overwrites the context\'s register', IN + ['l_r3.s64 = 5;', 'ctx.r3 = l_r3;', 'f_sub_82000100(ctx, base, s, t_f1, t_r3, l_r11, rex_card_run);',
                                                    '{ REX_CARD_FLUSH(); return; }'], [('r3',)], extra=MEMBER.replace('PPCRegister& l_r3, ', '').replace('l_r3.s64 = 1;', 'ctx.r3.s64 = 1;'))
case('stored by its 64 bits, by a loop\'s x_ copy, as a frame address', IN + ['l_r3.s64 = 5;', 'if (cr6.eq) goto loc_82000050;', 'ctx.r3.u64 = l_r3.u64;', 'goto loc_82000060;',
     'loc_82000050:', 'if (cr6.gt) goto loc_82000054;', 'ctx.r3 = x_r3_;', 'goto loc_82000060;', 'loc_82000054:', 'ctx.r3.u64 = REX_FRAME_ARG(rex_sp, 80);', 'loc_82000060:',
     '{ REX_CARD_FLUSH(); return; }'], [])
# ac1-nx (2026-12-29): the rules of batch 9 that join branches, and what the walk went past
NOT = '{ REX_CARD_FLUSH(); return; }'
CHAIN = 'if (REX_PROMOTED_IS(ctr.u32, 0x82000100u)) [[likely]] { %s } else if (t9__0) { %sgoto loc_82000070; } else [[unlikely]] { %s }'
OWN = '{ if (s.Open()) return; ctx.r3 = l_r3; REX_CALL_INDIRECT_FUNC_AT(0x82000000, 1, ctr.u32); l_r3 = ctx.r3; }'
case('an else that jumps has not run the branch before it', IN + [CHAIN % (call, '', OWN), 'ctx.r3 = l_r3;', 'loc_82000070:', NOT], [], extra=MEMBER)
case('... nor has the else what the branch before it stored', IN + ['l_r3.s64 = 5;', CHAIN % ('ctx.r3 = l_r3;', 'l_r11 = l_r3; ', OWN), 'loc_82000070:', NOT], [('r3',)], extra=MEMBER)
JOIN = ['t5_0 = cr6.eq;', 'l_r3.u64 = REX_LOAD_U32((t5_0) ? l_r1.u32 : l_r11.u32);', 'if ((t5_0) | (cr6.lt)) { if (t5_0) { goto loc_82000070; } ctx.r3 = l_r3; goto loc_82000070; }']
case('the second branch\'s value, made before the first is taken', IN + JOIN + ['ctx.r3 = l_r3;', 'loc_82000070:', NOT], [])
case('... but what was unsaved before both stays so', IN + ['l_r3.s64 = 5;'] + JOIN + ['ctx.r3 = l_r3;', 'loc_82000070:', NOT], [('r3',)])
case('... and the second branch must still save it', IN + [JOIN[0], JOIN[1], JOIN[2].replace('ctx.r3 = l_r3; ', ''), 'ctx.r3 = l_r3;', 'loc_82000070:', NOT], [('r3',)])
case('a tiny callee\'s result, given to both', IN + ['{ PPCRegister rex_t_r3_ = l_r3; { rex_t_r3_.s64 = 0; } ctx.r3 = rex_t_r3_; l_r3 = rex_t_r3_; }', NOT], [])
SWITCH = ['switch (l_r11.u32) {', 'case 0:', 'goto loc_82000070;', 'case 1:', 'goto loc_82000060;', 'default:', '__builtin_trap(); // Switch case out of range', '}']
case('every case of a switch is followed', IN + SWITCH + ['loc_82000060:', 'l_r3.s64 = 5;', 'loc_82000070:', NOT], [('r3',)])
case('a trap, or __builtin_unreachable, goes nowhere', IN + SWITCH + ['l_r3.s64 = 5;', 'loc_82000060:', 'loc_82000070:', NOT], [])
OLD = IN + ['l_r3.s64 = 5;', '{ if (s.Open()) return; REX_CARD_FLUSH(); sub_82000200(ctx, base); REX_FORGET(); }', NOT]
case('an old local behind a call: named', OLD, [('r3',)])
if c.left(os.path.join(d, 'n_82000000.h'), {'82000200': frozenset(['r3'])})[1] or not c.left(os.path.join(d, 'n_82000000.h'), {'82000200': frozenset(['r4'])})[1]:
    failures += 1; print('FAIL: only a callee that writes r3 on every way answers for r3')
gen = os.path.join(d, 'generated'); os.makedirs(gen)
open(os.path.join(gen, 'renut_recomp.0.cpp'), 'w').write('\n'.join([
    'DEFINE_REX_FUNC(sub_82000200) {', '\t// li r3,1', '\tctx.r3.s64 = 1;', '\t// cmpwi cr6,r4,0', '\tcr6.compare<int32_t>(ctx.r4.s32, 0, xer);', '\t// beq cr6,0x82000210',
    '\tif (cr6.eq) goto loc_82000210;', '\t// li r5,2', '\tctx.r5.s64 = 2;', 'loc_82000210:', '\t// bl 0x82000300', '\tsub_82000300(ctx, base);', '\t// blr ', '\treturn;', '}',
    'DEFINE_REX_FUNC(sub_82000300) {', '\t// li r6,3', '\tctx.r6.s64 = 3;', '\t// bctrl ', '\tREX_CALL_INDIRECT_FUNC(ctr.u32);', '\t// blr ', '\treturn;', '}', '']))
sure = c.surely_written(gen, ['82000200'])['82000200']
if not {'r3', 'r6'} <= sure or {'r4', 'r5', 'r7'} & sure:
    failures += 1; print('FAIL: surely written: %s, want r3 and r6 (its callee\'s), not r5 (one way only)' % sorted(sure))
print('copy_writeback_check_test:', 'FAIL (%d)' % failures if failures else 'ok')
sys.exit(1 if failures else 0)
