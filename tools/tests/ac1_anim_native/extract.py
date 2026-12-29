#!/usr/bin/env python3
"""The game's generated code of the functions the test compares with and everything they call, from app/generated (never
committed): written to <out>/game_code.cpp. python tools/tests/ac1_anim_native/extract.py <out folder>"""
import glob
import re
import sys

# The pose's loop and the track readers it calls through the table (821F01F8: one the native leaves to the game).
READERS = '''821EE350 821EE218 821EE918 821EE770 821EF098 821EEF40 821EDCE8 821EDB38 821EFC50 821EFA88 821F0E08 821F0B78 821F17D8
821F1580 821F3A28 821F39B0 821F01F8'''.split()
out, blocks, heads, inl = sys.argv[1], {}, set(), {}
texts = [open(p, encoding='utf-8', errors='replace').read() for p in sorted(glob.glob('app/generated/renut_recomp.*.cpp'))]
todo = ['8238D778'] + READERS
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
# The compiler's own save and restore helpers, where the generated code calls them.
helpers = {}
for name in sorted(set(re.findall(r'\b(__(?:save|rest)\w+_\d+)\(ctx', ''.join(blocks.values()) + ''.join(inl.values())))):
    for text in texts:
        at = text.find('\nDEFINE_REX_FUNC(%s) {' % name)
        if at >= 0:
            helpers[name] = text[at + 1:text.index('\n}\n', at) + 3]
            break
    else:
        sys.exit('extract: not found: ' + name)
with open(out + '/game_code.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(''.join('#include "%s"\n' % h for h in sorted(heads)))
    f.write('#undef REX_INL\n#define REX_INL(name) name\n')
    f.write(''.join('DECLARE_REX_FUNC(sub_%s);\n' % k for k in sorted(blocks)))
    f.write(''.join('DECLARE_REX_FUNC(%s);\n' % k for k in helpers) + '\n'.join(helpers.values()) + '\n')
    f.write('\n'.join(inl.values()) + '\n' + '\n'.join(blocks[k] for k in sorted(blocks)))
print('extract: %d functions, %d inline leaves, %d save helpers' % (len(blocks), len(inl), len(helpers)))
