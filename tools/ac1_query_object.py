#!/usr/bin/env python3
"""ac1-nx (2026-12-23): tells the renderer whose occlusion query the game is about to issue or read (renut_occlusion_real).

The depth pass (sub_82136E80), its box form (sub_8282F678) and the main pass look an object's query up with sub_8282D4E0 right
before each D3DQuery_Issue and D3DQuery_GetData. The query objects go round from object to object, so the renderer keeps the
counts by the object, and ac1_note_query_object(object, the query's slot) (app/src/renut_engine/gpu/d3d/hooks/state.cpp) is
called after the lookup. A hook of sub_8282D4E0 would do the same, but would take the lookup out of the two functions' copies.
Written into the generated text after the copies are made (tools/post_codegen.py, after localize_native.py). Safe to repeat.

  python tools/ac1_query_object.py --gen app/generated        exit code 1 when a place is not found exactly once"""
import argparse
import glob
import os
import re
import sys

DECLARE = 'void ac1_note_query_object(uint32_t object, uint32_t slot);  // tools/ac1_query_object.py\n'
# function, the register the slot goes to, the register that holds the object
PLACES = (('82136E80', 'r28', 'r29'), ('8282F678', 'r30', 'r31'))


def patch(path, prefix, keep, obj, anchor):
    text = open(path, encoding='utf-8', newline='').read()
    if 'ac1_note_query_object' in text:
        return 'already'
    nl = '\r\n' if '\r\n' in text else '\n'
    move = re.compile(r'(\tif \(REX_PROMOTED_IS\(ctr\.u32, 0x8282D4E0u\)\)[^\n]*\n(?:\t//[^\n]*\n)?\t' + re.escape(prefix) + keep +
                      r'\.u64 = ' + re.escape(prefix) + r'r3\.u64;\r?\n)')
    if len(move.findall(text)) != 1 or text.count(anchor) != 1:
        sys.exit(f'ac1_query_object: {path}: {len(move.findall(text))} lookups, {text.count(anchor)} declarations, not one each')
    text = move.sub(lambda m: m[1] + f'\tac1_note_query_object({prefix}{obj}.u32, {prefix}{keep}.u32);{nl}', text)
    text = text.replace(anchor, DECLARE.replace('\n', nl) + anchor)
    open(path, 'w', encoding='utf-8', newline='').write(text)
    return 'written'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    gen = ap.parse_args().gen
    for name, keep, obj in PLACES:
        hot = os.path.join(gen, 'hot', f'n_{name}.h')
        if os.path.isfile(hot):
            print(f'ac1_query_object: {hot}: {patch(hot, "l_", keep, obj, "REX_EXTERN(sub_8282D4E0);")}')
        found = [p for p in glob.glob(os.path.join(gen, 'renut_recomp.*.cpp'))
                 if f'DEFINE_REX_FUNC(sub_{name}) {{' in open(p, encoding='utf-8').read()]
        if len(found) != 1:
            sys.exit(f'ac1_query_object: sub_{name} is in {len(found)} files')
        print(f'ac1_query_object: {found[0]}: {patch(found[0], "ctx.", keep, obj, "DECLARE_REX_FUNC(sub_8282D4E0);")}')


if __name__ == '__main__':
    main()
