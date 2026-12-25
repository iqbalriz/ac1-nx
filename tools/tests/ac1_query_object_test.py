#!/usr/bin/env python3
"""ac1-nx (2026-12-25): tools/ac1_query_object.py on made-up text: the function itself, its own copy, and the same function as a
member of two other copies each get one note; the reference form (o_) none; --restore gives the text of before; a body without
its lookup stops the build.   python tools/tests/ac1_query_object_test.py
"""
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, 'tools', 'ac1_query_object.py')


def look(prefix, keep, comment=''):
    return (f'\tif (REX_PROMOTED_IS(ctr.u32, 0x8282D4E0u)) [[likely]] {{ call; }} else {{ REX_CALL_INDIRECT_FUNC(ctr.u32); }}\n{comment}'
            f'\t{prefix}{keep}.u64 = {prefix}r3.u64;\n')


def member(name, keep, comment=''):
    head = f'[[gnu::always_inline]] static inline void f_sub_{name}(PPCContext& ctx, uint8_t* base, S& s, PPCRegister& l_r3)'
    return head + ';\n', f'template <class S>\n{head} {{\n{look("l_", keep, comment)}\tafter;\n}}\n\n' \
        f'static void o_sub_{name}(PPCContext& ctx, uint8_t* base, Logged& s) {{\n{look("ctx.", keep)}}}\n'


class QueryObject(unittest.TestCase):
    def run_tool(self, gen, *more):
        return subprocess.run([sys.executable, TOOL, '--gen', gen, *more], capture_output=True, text=True)

    def test_every_copy_once(self):
        with tempfile.TemporaryDirectory() as gen:
            os.mkdir(os.path.join(gen, 'hot'))
            a, b = member('82136E80', 'r28', '\t// mr r28,r3\n'), member('8282F678', 'r30')
            files = {
                'renut_recomp.1.cpp': '#include "renut_funcs.1.h"\n// block\nDECLARE_REX_FUNC(sub_8282D4E0);\nDEFINE_REX_FUNC(sub_82136E80) {\n'
                                      + look('ctx.', 'r28') + '}\n',
                'renut_recomp.2.cpp': '#include "renut_funcs.2.h"\nDEFINE_REX_FUNC(sub_8282F678) {\n' + look('ctx.', 'r30') + '}\n',
                'hot/n_82136E80.h': '// sub_82136E80: {}\n#pragma once\n#include <x>\n\nnamespace n {\n' + a[0] + a[1] + '}\n',
                'hot/n_82826A38.h': '#pragma once\nnamespace n {\n' + a[0] + b[0] + a[1] + b[1] + '}\n',
                'hot/n_82000000.h': '#pragma once\nnamespace n {\n\tsub_82136E80(ctx, base);\n}\n'}
            for f, t in files.items():
                with open(os.path.join(gen, f), 'w', encoding='utf-8', newline='') as o:
                    o.write(t)

            def now():
                return {f: open(os.path.join(gen, f), encoding='utf-8', newline='').read() for f in files}
            r = self.run_tool(gen)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('sub_82136E80: 1 function, 2 copies', r.stdout)
            self.assertIn('sub_8282F678: 1 function, 1 copies', r.stdout)
            done = now()
            self.assertEqual({f: t.count('\tac1_note_query_object(') for f, t in done.items()},
                             dict(zip(files, (1, 1, 1, 2, 0))))
            self.assertEqual({f: t.count('void ac1_note_query_object(') for f, t in done.items()}, dict(zip(files, (1, 1, 1, 1, 0))))
            self.assertIn('\tl_r28.u64 = l_r3.u64;\n\tac1_note_query_object(l_r29.u32, l_r28.u32);\n\tafter;', done['hot/n_82826A38.h'])
            self.assertIn('\tl_r30.u64 = l_r3.u64;\n\tac1_note_query_object(l_r31.u32, l_r30.u32);\n\tafter;', done['hot/n_82826A38.h'])
            for t in done.values():  # the declaration stands in front of everything that calls it, outside the block
                if 'void ac1_note' in t:
                    self.assertLess(t.index('void ac1_note'), t.index('\tac1_note'))
            self.run_tool(gen)
            self.assertEqual(now(), done)  # a second run changes nothing
            self.run_tool(gen, '--restore')
            self.assertEqual(now(), files)

    def test_kept_registers_as_locals(self):
        # renut_config.toml's non_volatile_as_local: r14 to r31 are the function's own locals, in the function and in its copies.
        def body(result):
            return ('\tPPCRegister r28{};\n\tPPCRegister r29{};\n' + look('ctx.', 'r28', '\t// mr r28,r3\n')
                    .replace('ctx.r28', 'r28').replace('ctx.r3.', result + 'r3.') + '\tafter;\n}\n')
        with tempfile.TemporaryDirectory() as gen:
            os.mkdir(os.path.join(gen, 'hot'))
            files = {'renut_recomp.1.cpp': '#include "x"\nDEFINE_REX_FUNC(sub_82136E80) {\n' + body('ctx.'),
                     'renut_recomp.2.cpp': '#include "y"\nDEFINE_REX_FUNC(sub_8282F678) {\n' + look('ctx.', 'r30') + '}\n',
                     'hot/n_82136E80.h': '#pragma once\nnamespace n {\nstatic void f_sub_82136E80(PPCContext& ctx, S& s) {\n' + body('l_') + '}\n'}
            for f, t in files.items():
                with open(os.path.join(gen, f), 'w', encoding='utf-8', newline='') as o:
                    o.write(t)
            r = self.run_tool(gen)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('sub_82136E80: 1 function, 1 copies', r.stdout)
            for f, result in (('renut_recomp.1.cpp', 'ctx.'), ('hot/n_82136E80.h', 'l_')):
                with open(os.path.join(gen, f), encoding='utf-8', newline='') as o:
                    self.assertIn(f'\tr28.u64 = {result}r3.u64;\n\tac1_note_query_object(r29.u32, r28.u32);\n\tafter;', o.read())
            self.run_tool(gen, '--restore')
            for f, t in files.items():
                with open(os.path.join(gen, f), encoding='utf-8', newline='') as o:
                    self.assertEqual(o.read(), t)
            with open(os.path.join(gen, 'renut_recomp.1.cpp'), 'w', encoding='utf-8', newline='') as o:  # the object is no local
                o.write(files['renut_recomp.1.cpp'].replace('\tPPCRegister r29{};\n', ''))
            self.assertNotEqual(self.run_tool(gen).returncode, 0)

    def test_no_lookup_stops(self):
        with tempfile.TemporaryDirectory() as gen:
            with open(os.path.join(gen, 'renut_recomp.1.cpp'), 'w') as o:
                o.write('#include "x"\nDEFINE_REX_FUNC(sub_82136E80) {\n}\n')
            self.assertNotEqual(self.run_tool(gen).returncode, 0)


if __name__ == '__main__':
    unittest.main()
