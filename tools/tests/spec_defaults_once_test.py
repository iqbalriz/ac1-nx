#!/usr/bin/env python3
"""A specialization constant that a shader text declares twice counts once, in plume's parse as in the tool's: else the renderer asks
for a variant by another key than the one tools/deko3d_variant_cache.py packaged (ac1-nx, 2026-12-30: constant 1315, declared by the
passes pcfgather and fetchconv both). plume's own functions are taken out of its file, built for this computer and compared.

    python tools/tests/spec_defaults_once_test.py
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import deko3d_variant_cache as cache  # noqa: E402

CXX = next((c for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', shutil.which('g++')) if c and os.path.isfile(c)), None)
KEY = '#define SPIRV_CROSS_CONSTANT_ID_'


def declare(cid, value):
    return f'#ifndef SPIRV_CROSS_CONSTANT_ID_{cid}\n{KEY}{cid} {value}\n#endif\nconst uint c{cid} = SPIRV_CROSS_CONSTANT_ID_{cid};\n'


TEXTS = [
    '#version 460\n',
    '#version 460\n' + declare(1315, '0u') + declare(903, '0u') + declare(1315, '0u') + declare(1401, '0u'),
    '#version 460\n' + declare(926, '0u') + declare(907, '1u') + declare(908, '1u') + declare(926, '0u') + declare(926, '0u'),
    '#version 460\n' + declare(950, '7u') + declare(950, '0x10u') + declare(900, '0u'),
    '#version 460\n' + ''.join(declare(c, '0u') for c in (1000, 1001, 950, 951, 1314, 1315)),
]


def piece(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at) + len(end)]


@unittest.skipIf(CXX is None, 'no C++ compiler for this computer')
class SpecDefaultsOnce(unittest.TestCase):
    def test_same_as_the_tool(self):
        text = open(os.path.join(ROOT, 'app/thirdparty/plume/plume_deko3d.cpp'), encoding='utf-8').read()
        code = ('#include <cstdint>\n#include <cstdio>\n#include <cstdlib>\n#include <cstring>\n#include <string>\n#include <vector>\n'
                + piece(text, '    template <typename T, typename Before>\n    static void sortFew', '\n    }\n')
                + piece(text, '    struct SpecDefault {', '};\n')
                + piece(text, '    static std::vector<SpecDefault> parseSpecDefaults', '\n    }\n')
                + 'int main(int n, char **a) { for (int i = 1; i < n; i++) { std::string s; FILE *f = fopen(a[i], "rb"); int c;\n'
                  'while ((c = fgetc(f)) != EOF) s += char(c); fclose(f); for (const SpecDefault &d : parseSpecDefaults(s))\n'
                  'printf("%u=%u ", d.id, d.value); printf("\\n"); } }\n')
        with tempfile.TemporaryDirectory() as d:
            source, program = os.path.join(d, 't.cpp'), os.path.join(d, 't.exe')
            open(source, 'w', encoding='utf-8').write(code)
            subprocess.run([CXX, '-std=c++20', '-O1', source, '-o', program], check=True)
            files = []
            for i, t in enumerate(TEXTS):
                files.append(os.path.join(d, f'{i}.glsl'))
                open(files[-1], 'wb').write(t.encode())
            got = subprocess.run([program, *files], capture_output=True, text=True, check=True).stdout.splitlines()
        want = [''.join(f'{i}={v} ' for i, v in cache.spec_defaults(t)) for t in TEXTS]
        self.assertEqual([g.strip() for g in got], [w.strip() for w in want])


if __name__ == '__main__':
    unittest.main()
