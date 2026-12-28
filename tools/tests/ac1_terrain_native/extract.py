#!/usr/bin/env python3
"""The game's generated code of the ground's directions (827EDD28) and of a corner's worth to the triangles' sorter (82829FE8) with
all they call, from app/generated (never committed): written to <out>/game_code.cpp.
python tools/tests/ac1_terrain_native/extract.py <out folder>"""
import glob
import re
import sys

out, blocks, heads, inl = sys.argv[1], {}, set(), {}
texts = [open(p, encoding='utf-8', errors='replace').read() for p in sorted(glob.glob('app/generated/renut_recomp.*.cpp'))]
todo = ['827EDD28', '82829FE8']
while todo:
    f = todo.pop()
    if f in blocks:
        continue
    for text in texts:
        at = text.find('\nDEFINE_REX_FUNC(sub_%s) {' % f)
        if at >= 0:
            break
    else:
        sys.exit('extract: not found: ' + f)
    blocks[f] = text[at + 1:text.index('\n}\n', at) + 3]
    heads.add(re.search(r'#include "(renut_funcs\.\d+\.h)"', text)[1])
    for name in set(re.findall(r'\b(inl_\w+)\(', blocks[f])):
        m = re.search(r'static inline void %s\(.*?\n}\n' % name, text, re.S)
        inl[name] = m[0] if m else ''
    todo += re.findall(r'\b(?:__imp__)?sub_([0-9A-F]{8})\b', blocks[f] + ''.join(inl.values()))
with open(out + '/game_code.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(''.join('#include "%s"\n' % h for h in sorted(heads)))
    f.write('#undef REX_INL\n#define REX_INL(name) name\n')
    f.write(''.join('DECLARE_REX_FUNC(sub_%s);\n' % k for k in sorted(blocks)))
    f.write('\n'.join(inl.values()) + '\n' + '\n'.join(blocks[k] for k in sorted(blocks)))
print('extract: %d functions, %d inline leaves' % (len(blocks), len(inl)))
