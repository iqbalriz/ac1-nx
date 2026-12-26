#!/usr/bin/env python3
"""The game's generated code of the functions the test compares with, from app/generated (never committed): written to
<out>/game_code.cpp. python tools/tests/ac1_bones_native/extract.py <out folder>"""
import glob
import re
import sys

FUNCS = '827E1F08 827E1A18 827E1960 827E49C8 821839C8 82183908 82181488 82181388 82136C70 8213E078 82306D70'.split()
out, blocks, heads, inl = sys.argv[1], {}, set(), {}
for path in glob.glob('app/generated/renut_recomp.*.cpp'):
    text = open(path, encoding='utf-8', errors='replace').read()
    for f in FUNCS:
        at = text.find('\nDEFINE_REX_FUNC(sub_%s) {' % f)
        if at < 0:
            continue
        blocks[f] = text[at + 1:text.index('\n}\n', at) + 3]
        heads.add(re.search(r'#include "(renut_funcs\.\d+\.h)"', text)[1])
        for name in set(re.findall(r'\b(inl_\w+)\(', blocks[f])):
            m = re.search(r'static inline void %s\(.*?\n}\n' % name, text, re.S)
            inl[name] = m[0] if m else ''
missing = [f for f in FUNCS if f not in blocks]
if missing:
    sys.exit('extract: not found: %s' % missing)
with open(out + '/game_code.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(''.join('#include "%s"\n' % h for h in sorted(heads)))
    f.write('#undef REX_INL\n#define REX_INL(name) name\n')
    f.write('\n'.join(inl.values()) + '\n' + '\n'.join(blocks[k] for k in FUNCS))
print('extract: %d functions, %d inline leaves' % (len(blocks), len(inl)))
