#!/usr/bin/env python3
"""The game's generated code of the functions the test compares with, from app/generated (never committed): written to
<out>/game_code.cpp. python tools/tests/ac1_physics_native/extract.py <out folder>"""
import glob
import re
import sys

FUNCS = ('82A1E5A8 82A1E820 82A1EE98 82A67650 82A67AE8 82A02BE0 82A01780 82AB4658 82AB3930 822FAFE0 82A07D70 821AC998 821AC708 '
         '829FED90 829FEC50 82A02000 82A00180 82A2ED48 82A1A3F8 829BF5D0 82A0E8E8 82AB9428 82AB83B0 82AB80A8 82AB8B28 82A303C0 '
         '829FD4C8 829FD918 82A675E0 829FD880 82A09C08').split()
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
    names = set(FUNCS) | set(re.findall(r'\bsub_([0-9A-F]{8})\b', ''.join(blocks.values())))  # what they call: test.cpp's, or the rest
    f.write(''.join('DECLARE_REX_FUNC(sub_%s);\n' % k for k in sorted(names)))
    f.write('\n'.join(inl.values()) + '\n' + '\n'.join(blocks[k] for k in FUNCS))
print('extract: %d functions, %d inline leaves' % (len(blocks), len(inl)))
