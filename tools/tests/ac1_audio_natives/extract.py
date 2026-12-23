#!/usr/bin/env python3
"""The game's generated code of the functions the test compares with, from app/generated (never committed): written to
<out>/game_code.cpp. python tools/tests/ac1_audio_natives/extract.py <out folder>"""
import glob
import re
import sys

FUNCS = ('828B51E8 828B6910 828B6FA8 828B70F0 828B71C0 828B7448 828B7518 828B7680 828B77E8 828B7950 828B79F8 828B8DA8 '
         '828CF3E0 82B69270 82130C60 829BFA58 828EF7D0').split()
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
