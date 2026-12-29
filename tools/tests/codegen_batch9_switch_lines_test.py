"""codegen_batch9_switch_lines_test.py: a switch written over many lines (`case 1:` and `goto loc_X;` on lines of their own) goes on to every one of its cases.

    python tools/tests/codegen_batch9_switch_lines_test.py            (a second)

ac1-nx, 29 December 2026: rule i890 wrote the constant 1 for r30 into three table looks of sub_82849318 (the PC's self-check: "DIFFERENCE sub_82849318: r3"). The function starts with such a
switch; the readers took the first case's jump for the end of every way behind it, so 101 of the function's 184 labels, and with them the lines that set r30 to 2 and to 3, were never reached.
Four files of batch 9 carry a copy of that reader (q, q808, q842, q896), and the card sinker of q842 has one of its own.
RENUT_B9_RULES=<folder>: other rules than tools/batch9.
"""
import contextlib
import io
import os
import re
import sys
import unittest

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.environ.get('RENUT_TOOLS') or os.path.dirname(HERE)
RULES = os.environ.get('RENUT_B9_RULES') or os.path.join(TOOLS, 'batch9')
os.environ['RENUT_CODEGEN_BATCH9_RULES'] = RULES
sys.path[:0] = [TOOLS, RULES]
import codegen_batch9 as step  # noqa: E402

PATH = 'X:/none/app/generated/hot/n_82849318.h'
HEAD = ['template <class S>', '[[gnu::always_inline]] static inline void f_sub_82849318(PPCContext& __restrict REX_CTX_NAME, uint8_t* base, [[maybe_unused]] S& s, PPCRegister& l_r3) {']
DEFAULT = ['\tdefault:', '\t\t__builtin_trap(); // Switch case out of range', '\t}']


def body(two='\tr30.s64 = 2;', gap=()):
    """r30 is 1 on the way of the first case, `two` on the second's; both meet at loc_82849B60"""
    return (['\tr30.s64 = 1;', '\tr28.u64 = l_r3.u64;', '\tr27.u64 = l_r3.u64;', '\tr26.u64 = l_r3.u64;', '\tr31.u64 = REX_LOAD_U32(l_r3.u32);', '\tswitch (r31.u32) {', '\tcase 0:', '\t\tgoto loc_82849B60;'] + list(gap)
            + ['\tcase 1:', '\t\tgoto loc_82849B40;'] + DEFAULT
            + ['loc_82849B40:', two, '\tgoto loc_82849B60;', 'loc_82849B60:', '\tr11.s64 = -2113470464;', '\tr11.s64 = r11.s64 + -7048;', '\tr11.u64 = REX_LOAD_U8(r30.u32 + r11.u32);', '\tl_r3.u64 = r11.u64;', '\treturn;'])


def module(name, text=''):
    tree = step.Tree('X:/none', [PATH])
    tree.now[PATH] = text.encode()
    return step.load_module(name, tree), tree


class SwitchLines(unittest.TestCase):
    def test_every_case_is_reached(self):
        for name in ('q', 'q808', 'q842', 'q896'):
            m, _ = module(name)
            for keep in (False, True):
                for gap in ((), ('',), ('\t// a note',)):
                    if not hasattr(m, '_CKEEP'):
                        self.fail(name)
                    m._CKEEP[0] = keep
                    L = body(gap=gap)
                    v = m._flowvals(L)
                    self.assertIn(L.index('loc_82849B40:'), v, (name, keep, gap))
                    self.assertNotEqual(m._cv(v[L.index('loc_82849B60:')], 'r30'), (('k',), 1), (name, keep, gap))
                    m._CKEEP[0] = False

    def test_a_jump_outside_a_switch_still_ends_its_way(self):
        for name in ('q', 'q808', 'q842', 'q896'):
            m, _ = module(name)
            L = ['\tr30.s64 = 1;', '\tgoto loc_82849B60;', 'loc_82849B40:', '\tr30.s64 = 2;', '\treturn;', 'loc_82849B60:', '\tr11.u64 = r30.u64;', '\treturn;']
            v = m._flowvals(L)
            self.assertEqual(m._cv(v[5], 'r30'), (('k',), 1), name)
            self.assertNotIn(2, v, name)

    def rule(self, text):
        m, tree = module('q', text)
        with contextlib.redirect_stdout(io.StringIO()):
            m.i890_known_index_in_displacement('X:/none')
        return tree.read(PATH).decode()

    def test_the_index_is_no_constant(self):
        text = '\n'.join(HEAD + body() + ['}', ''])
        self.assertIn('REX_LOAD_U8(r30.u32 + r11.u32)', self.rule(text))

    def test_the_index_is_one_on_every_way(self):  # what the rule is for: the same 1 on every way
        text = '\n'.join(HEAD + body('\tr30.s64 = 1;') + ['}', ''])
        self.assertNotIn('REX_LOAD_U8(r30.u32 + r11.u32)', self.rule(text))

    def test_the_card_of_the_store_behind_the_switch(self):
        """r29 is r28 + 16 on the first case's way and another pointer on the second's: the look for the store through r29 names r29, never r28"""
        m, _ = module('q842')
        L = ['\tr28.u64 = REX_LOAD_U32(l_r3.u32);', '\tr31.u64 = REX_LOAD_U32(l_r3.u32);', '\tswitch (r31.u32) {', '\tcase 0:', '\t\tgoto loc_82849B20;', '\tcase 1:', '\t\tgoto loc_82849B40;'] + DEFAULT + [
            'loc_82849B20:', '\tr29.s64 = r28.s64 + 16;', '\tgoto loc_82849B60;', 'loc_82849B40:', '\tr29.u64 = REX_LOAD_U32(l_r3.u32);', 'loc_82849B60:',
            '\tBANJO_HOT_STORE_D_U32_C(r29.u32, 4, l_r3.u32);', '\tBANJO_HOT_STORE_D_U32_C(r29.u32, 8, l_r3.u32);', '\treturn;']
        for kw in ({}, {'xhold': 4}):
            text = '\n'.join(m._sinkw(L, **kw)[0])
            cards = re.findall(r'REX_CARDS?\d?\((.*)\);', text)
            self.assertTrue(cards, text)
            for c in cards:
                self.assertNotIn('r28', c, text)


if __name__ == '__main__':
    unittest.main()
