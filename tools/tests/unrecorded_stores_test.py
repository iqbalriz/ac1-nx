"""unrecorded_stores_test.py: tools/unrecorded_stores.py names a store that does not ask s.Note, and rule i2020's fill (tools/batch9/z.py) asks in every form.

    python tools/tests/unrecorded_stores_test.py            (a second)
RENUT_B9_RULES=<folder>: other rules than tools/batch9."""
import importlib.util
import os
import re
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RULES = os.environ.get('RENUT_B9_RULES') or os.path.join(TOOLS, 'batch9')
sys.path.insert(0, TOOLS)
import unrecorded_stores as us  # noqa: E402

COPY = 'template <class S>\n[[gnu::always_inline]] static inline void f_sub_82000000(PPCContext& __restrict REX_CTX_NAME, uint8_t* base, [[maybe_unused]] S& s) {\n\t%s\n}\n'
ASKED = '#define PUT(a, v) do { if (s.Note((u32)(a), 16)) simde_mm_storeu_si128((simde__m128i*)REX_RAW_ADDR(a), v); } while (0)\n'
SILENT = '#define PUT(a, v) do { \\\n  simde_mm_storeu_si128((simde__m128i*)REX_RAW_ADDR(a), v); \\\n  } while (0)\n'
OVER = SILENT + '#define PUT_TWICE(a, v) PUT(a, v); PUT((a) + 16, v)\n'
LOCAL = '#define PUT(a, v) simde_mm_store_si128((simde__m128i*)(a).u8, v)\n'


def count(pch, line):
    with tempfile.TemporaryDirectory() as t:
        os.mkdir(os.path.join(t, 'hot'))
        open(os.path.join(t, 'renut_pch.h'), 'w', newline='\n').write(pch)
        open(os.path.join(t, 'hot', 'n_82000000.h'), 'w', newline='\n').write(COPY % line)
        return sum(us.uses(t, us.silent(us.definitions(os.path.join(t, 'renut_pch.h'))))[0].values())


class Unrecorded(unittest.TestCase):
    def test_what_it_names(self):
        use = 'PUT(l_r3.u32, x);'
        self.assertEqual(count(ASKED, use), 0)
        self.assertEqual(count(SILENT, use), 1)
        self.assertEqual(count(LOCAL, use), 0)
        self.assertEqual(count(OVER, 'PUT_TWICE(l_r3.u32, x);'), 1)
        self.assertEqual(count(SILENT, 'if (s.Note(l_r3.u32, 16)) ' + use), 0)      # (asked where it is used)
        self.assertEqual(count(SILENT, '// ' + use), 0)

    def test_the_fill_asks(self):
        s = importlib.util.spec_from_file_location('b9_fill_note', os.path.join(RULES, 'z.py'))
        z = importlib.util.module_from_spec(s)
        z.IDEAS = {}
        s.loader.exec_module(z)
        text = next(v for v in vars(z).values() if isinstance(v, str) and '#define REX_BULK_FILL(' in v)
        forms = re.findall(r'#define REX_BULK_FILL\((?:[^\n]*\\\n)*[^\n]*', text)
        self.assertEqual(len(forms), 2)
        for f in forms:
            self.assertIn('if (!s.Note((u32)(ea), (u32)', f)
            self.assertLess(f.index('s.Note('), min(f.index(x) for x in ('bl RexBulkFill', 'REX_RAW_ADDR((u32)(ea))[') if x in f))
            self.assertTrue(re.search(r'\w[^\n]*while \(0\)$', f) or f.rstrip().endswith('while (0)'))


if __name__ == '__main__':
    unittest.main()
