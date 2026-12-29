#!/usr/bin/env python3
"""What the test compares with, taken from the tree when it runs (never committed), written to <out>: game_code.cpp, the game's
generated code of the two loops and the reset (app/generated), and hooks.inc, the renderer's hooks at every setter they call
(app/src/renut_engine/gpu/d3d/hooks). python tools/tests/ac1_sampler_native/extract.py <out folder>"""
import glob
import re
import sys

FUNCS = '82137188 827E05D8 821334D0 82136770 82135618 82135700 821357B8 821358A0'.split()
HOOKS = 'app/src/renut_engine/gpu/d3d/hooks/'
out, blocks, heads = sys.argv[1], {}, set()
for path in glob.glob('app/generated/renut_recomp.*.cpp'):
    text = open(path, encoding='utf-8', errors='replace').read()
    for f in FUNCS:
        at = text.find('\nDEFINE_REX_FUNC(sub_%s) {' % f)
        if at < 0:
            continue
        blocks[f] = text[at + 1:text.index('\n}\n', at) + 3]
        heads.add(re.search(r'#include "(renut_funcs\.\d+\.h)"', text)[1])
missing = [f for f in FUNCS if f not in blocks]
if missing:
    sys.exit('extract: not found: %s' % missing)
with open(out + '/game_code.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(''.join('#include "%s"\n' % h for h in sorted(heads)))
    f.write('#undef REX_INL\n#define REX_INL(name) name\n')  # (an inlined leaf: the function itself)
    f.write('extern void TestCall(PPCContext& ctx, uint8_t* base, uint32_t target);\n#undef REX_CALL_INDIRECT_FUNC_AT_NC\n'
            '#define REX_CALL_INDIRECT_FUNC_AT_NC(function, site, x) TestCall(ctx, base, (uint32_t)(x))\n')
    f.write('\n'.join(blocks[k] for k in FUNCS))

# The setters: those the functions call, and the six behind the device's pointers.
called = {c for b in blocks.values() for c in re.findall(r'(?<![\w])sub_(\w{8})\(ctx', b)} - set(FUNCS)
called |= set('82137268 821372A0 821372D8 82134BE8 82134CA8 82137310'.split())
source = ''.join(open(HOOKS + n, encoding='utf-8', errors='replace').read() for n in ('state.cpp', 'draw.cpp'))
lines = {}
for c in called:
    m = re.search(r'^BANJO_RENUT_HOOK\(sub_%s, (.*?)\);' % c, source, re.M)
    if not m:
        sys.exit('extract: no hook at %s' % c)
    lines[c] = m[1]
bodies, wanted = [], sorted({re.match(r'\w+', v)[0] for v in lines.values()})
for name in ['SetShaderConstantsB'] + wanted:
    m = re.search(r'^(template <u32 State>\n)?(?:QUICK_HOOKS_REST )?void %s\(.*?\n}\n' % name, source, re.S | re.M)
    if not m:
        sys.exit('extract: no body of %s' % name)
    bodies.append(m[0])
# The hooks' short way (base port 1402, RENUT_QUICK_HOOK): the two macros for the states' setters, and one entry a hook that has one.
states = re.findall(r'^#define RENUT_QUICK_(?:STATE|SAMPLER)\((?:[^\n]*\\\n)*[^\n]*\n', source, re.M)
quick = re.findall(r'\bRENUT_QUICK_(?:STATE|SAMPLER)\(\d+\)', source)
quick += [m for m in re.findall(r'^RENUT_QUICK_HOOK\(\w+,.*?;\)\n', source, re.S | re.M) if re.match(r'RENUT_QUICK_HOOK\((\w+)', m)[1] in wanted]
if len(states) != 2 or len(quick) < 40:
    sys.exit('extract: the short ways were not found (%d macros, %d entries)' % (len(states), len(quick)))
with open(out + '/hooks.inc', 'w', encoding='utf-8', newline='\n') as f:
    f.write('#define QUICK_HOOKS_REST [[gnu::noinline]]\nnamespace {\n' + '\n'.join(bodies) + '}\n')
    f.write('namespace banjo::renut_gpu {\nnamespace setters = ::renut::gpu::native::setters;\n' + ''.join(states) + '\n'.join(quick) + '\n}  // namespace banjo::renut_gpu\n')
    for c in sorted(lines):
        f.write('extern "C" REX_FUNC(__imp__sub_%s) { NotReached(); }\nBANJO_RENUT_HOOK(sub_%s, %s);\n' % (c, c, lines[c]))
    f.write('const Setter kSetters[] = {\n' + ''.join('    {0x%s, sub_%s},\n' % (c, c) for c in sorted(lines)) + '};\n')
print('extract: %d functions, %d setters, %d short ways' % (len(blocks), len(lines), len(quick)))
