#!/usr/bin/env python3
"""The game's generated code of its unpacker (XMemDecompress's LZX: 829D5348 sets it up, 829D4F28 unpacks) and everything it calls,
from app/generated (never committed): written to <out>/game_code.cpp. The calls of the two loops the native replaces go to the
test (test_829D85E0, test_829D8D50). python tools/tests/ac1_lzx_native/extract.py <out folder>"""
import glob
import re
import sys

out, blocks, heads, inl = sys.argv[1], {}, set(), {}
texts = [open(p, encoding='utf-8', errors='replace').read() for p in sorted(glob.glob('app/generated/renut_recomp.*.cpp'))]
todo = ['829D5348', '829D4F28', '829D85E0', '829D8D50']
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
calls = 0
for f in blocks:
    blocks[f], n = re.subn(r'\b(?:__imp__)?sub_(829D85E0|829D8D50)\(ctx, base\)', r'test_\1(ctx, base)', blocks[f])
    calls += n
if calls != 2:
    sys.exit('extract: %d calls of the two loops, not 2' % calls)
with open(out + '/game_code.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(''.join('#include "%s"\n' % h for h in sorted(heads)))
    f.write('#undef REX_INL\n#define REX_INL(name) name\nREX_EXTERN(test_829D85E0);\nREX_EXTERN(test_829D8D50);\n')
    f.write(''.join('DECLARE_REX_FUNC(sub_%s);\n' % k for k in sorted(blocks)))
    f.write('\n'.join(inl.values()) + '\n' + '\n'.join(blocks[k] for k in sorted(blocks)))
print('extract: %d functions, %d inline leaves' % (len(blocks), len(inl)))
