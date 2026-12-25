#!/usr/bin/env python3
"""ac1-nx (2026-12-25): a name in the code generator's own sources (sdk/src/codegen, sdk/include/rex/codegen) hooks nothing.
The three scans for hooks by name (localize_native.Hooks, dead_ctx_defs.hooked_names, call_reloads.hooked_named) leave
those folders out; a name in the app or in the rest of the SDK still counts. Reads and writes temp files only.
  python tools/tests/generator_names_test.py
"""
import os
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import call_reloads as cr  # noqa: E402
import dead_ctx_defs as dcd  # noqa: E402
import direct_calls as dc  # noqa: E402
import leaf_dead_stores as lds  # noqa: E402
import localize_native as ln  # noqa: E402

GENERATOR, HOOKED, COMMENT = '__savegprlr_14', '__savegprlr_20', '__savegprlr_25'


class GeneratorNames(unittest.TestCase):
    def test_folders(self):
        for d in (('src', 'codegen'), ('src', 'codegen', 'builders'), ('include', 'rex', 'codegen')):
            self.assertTrue(dc.generator_source(os.path.join(dc.SDK, *d)), d)
        for d in (('src',), ('src', 'kernel'), ('src', 'codegen_other'), ('include', 'rex')):
            self.assertFalse(dc.generator_source(os.path.join(dc.SDK, *d)), d)

    def test_the_three_scans(self):
        with tempfile.TemporaryDirectory() as t:
            def write(rel, text):
                path = os.path.join(t, *rel.split('/'))
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, 'w', encoding='utf-8') as f:
                    f.write(text)
                return path
            write('sdk/src/codegen/phase.cpp', f'found(0x1234, "{GENERATOR}");\n')
            write('sdk/include/rex/codegen/sig.h', f'extern const char* k = "{GENERATOR}";\n')
            write('app/src/hooks.cpp', f'REX_HOOK_RAW({HOOKED}) {{}}\n// as {COMMENT} does\n')
            cpp = write('app/generated/renut_recomp.0.cpp', ''.join(
                f'DEFINE_REX_FUNC({n}) {{\n}}\n' for n in (GENERATOR, HOOKED, COMMENT)))
            write('app/generated/renut_init.cpp', '')
            app, sdk = os.path.join(t, 'app'), os.path.join(t, 'sdk')
            keep = (ln.ROOT, ln.APP, ln.GEN, lds.ROOT, dc.SOURCES, dc.GENERATOR_DIRS)
            try:
                ln.ROOT, ln.APP, ln.GEN = t, app, os.path.join(app, 'generated')
                lds.ROOT = t
                dc.SOURCES = [os.path.join(app, 'src'), os.path.join(sdk, 'src'), os.path.join(sdk, 'include')]
                dc.GENERATOR_DIRS = tuple(os.path.normcase(os.path.join(sdk, *d)) for d in (
                    ('src', 'codegen'), ('include', 'rex', 'codegen')))
                names = {GENERATOR, HOOKED, COMMENT}
                self.assertEqual(ln.Hooks([]).words & names, {HOOKED})
                self.assertEqual(dcd.hooked_names(names), {HOOKED})
                self.assertEqual(cr.hooked_named(os.path.join(app, 'generated'), [cpp], set(), dc), {HOOKED})
                dc.GENERATOR_DIRS = ()  # RENUT_GENERATOR_NAMES_HOOK=1
                self.assertEqual(ln.Hooks([]).words & names, {GENERATOR, HOOKED})
            finally:
                (ln.ROOT, ln.APP, ln.GEN, lds.ROOT, dc.SOURCES, dc.GENERATOR_DIRS) = keep


if __name__ == '__main__':
    unittest.main()
