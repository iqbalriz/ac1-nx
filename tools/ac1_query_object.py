#!/usr/bin/env python3
"""ac1-nx (2026-12-23): tells the renderer whose occlusion query the game is about to issue or read (renut_occlusion_real).

The depth pass (sub_82136E80), its box form (sub_8282F678) and the main pass look an object's query up with sub_8282D4E0 right
before each D3DQuery_Issue and D3DQuery_GetData. The query objects go round from object to object, so the renderer keeps the
counts by the object, and ac1_note_query_object(object, the query's slot) (app/src/renut_engine/gpu/d3d/hooks/state.cpp) is
called after the lookup. A hook of sub_8282D4E0 would do the same, but would take the lookup out of the two functions' copies.
Written into the generated text after the copies are made (tools/post_codegen.py, after localize_native.py). Safe to repeat.

2026-12-25: into every machine copy that has one of the two functions in it (f_sub_82136E80 as a member of its callers' copies:
since the register helpers are no hooks any more, there are some), and --restore, before the copies are made: on a tree that went
through the steps before, the call's name kept the two functions out of the copies and tools/indirect_calls.py wrote the block
with the declaration again without it.

  python tools/ac1_query_object.py --gen app/generated [--restore]   exit code 1 when a function has not exactly one lookup"""
import argparse
import glob
import os
import re
import sys

DECLARE = 'void ac1_note_query_object(uint32_t object, uint32_t slot);  // tools/ac1_query_object.py'
# function, the register the slot goes to, the register that holds the object
PLACES = (('82136E80', 'r28', 'r29'), ('8282F678', 'r30', 'r31'))
NOTE = 'ac1_note_query_object('


def read(path):
    with open(path, encoding='utf-8', newline='') as f:
        return f.read()


def write(path, text):
    with open(path, 'w', encoding='utf-8', newline='') as f:
        f.write(text)


def restore(text):
    return ''.join(l for l in text.splitlines(keepends=True) if not l.lstrip().startswith((NOTE, 'void ' + NOTE)))


def patch(text, where):
    """The text with a note behind the lookup of every body of the two functions, and how many there are of each."""
    nl = '\r\n' if '\r\n' in text else '\n'
    counts = []
    for name, keep, obj in PLACES:
        # The definitions only (a declaration ends with a semicolon): the function itself, or a copy's running form.
        head = re.compile(r'^(?:DEFINE_REX_FUNC\(sub_%s\) \{|[^\n]*\bf_sub_%s\([^\n]*\) \{)\r?$' % (name, name), re.M)
        found = [m.start() for m in head.finditer(text)]
        counts.append(len(found))
        for at in reversed(found):
            end = re.compile(r'^\}', re.M).search(text, at).start()
            body = text[at:end]
            if NOTE in body:
                continue
            # The kept register is ctx.r28 in the function, l_r28 in a copy, or a local of its own, r28, in both (2026-12-25:
            # renut_config.toml's non_volatile_as_local); the object's register, a saved one too, has the same form.
            result = r'ctx\.' if body.startswith('DEFINE') else 'l_'
            move = re.compile(r'\tif \(REX_PROMOTED_IS\(ctr\.u32, 0x8282D4E0u\)\)[^\n]*\n(?:\t//[^\n]*\n)?\t(' + result + '|)' + keep +
                              r'\.u64 = ' + result + r'r3\.u64;[^\n]*\n')
            places = [(m.end(), m.group(1)) for m in move.finditer(body)]
            if len(places) != 1:
                sys.exit(f'ac1_query_object: {where}: sub_{name} has {len(places)} lookups, not one')
            end_of_move, prefix = places[0]
            if not prefix and not all(re.search(r'^\s+PPCRegister %s(?:\{\}| = [^;\n]*);' % r, body, re.M) for r in (keep, obj)):
                sys.exit(f'ac1_query_object: {where}: sub_{name}: {keep} and {obj} are not both locals')
            text = text[:at + end_of_move] + f'\t{NOTE}{prefix}{obj}.u32, {prefix}{keep}.u32);{nl}' + text[at + end_of_move:]
    if any(counts) and 'void ' + NOTE not in text:  # behind the last line of the head's own includes
        code = re.search(r'^(?:namespace |DEFINE_REX_FUNC|DECLARE_REX_FUNC|REX_EXTERN|static |template |\[\[)', text, re.M)
        at = [m.end() for m in re.finditer(r'^#(?:include|pragma once)[^\n]*\n', text[:code.start()], re.M)]
        if not at:
            sys.exit(f'ac1_query_object: {where}: no #include to put the declaration behind')
        text = text[:at[-1]] + DECLARE + nl + text[at[-1]:]
    return text, counts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--restore', action='store_true')
    a = ap.parse_args()
    files = sorted(glob.glob(os.path.join(a.gen, '*_recomp.*.cpp')))
    copies = sorted(glob.glob(os.path.join(a.gen, 'hot', 'n_*.h')))
    if a.restore:
        n = 0
        for path in files + copies:
            text = read(path)
            if NOTE in text and restore(text) != text:
                write(path, restore(text))
                n += 1
        print(f'ac1_query_object: taken out of {n} files')
        return
    total, changed = [0, 0], 0
    in_copies = [0, 0]
    for path in files + copies:
        text = read(path)
        if not any('sub_' + name in text for name, _, _ in PLACES):
            continue
        new, counts = patch(text, path)
        for k, c in enumerate(counts):
            (in_copies if path in copies else total)[k] += c
        if new != text:
            write(path, new)
            changed += 1
    for (name, _, _), n, c in zip(PLACES, total, in_copies):
        print(f'ac1_query_object: sub_{name}: {n} function, {c} copies')
    print(f'ac1_query_object: {changed} files changed')
    if total != [1, 1]:
        sys.exit('ac1_query_object: the two functions are not in the generated code once each')


if __name__ == '__main__':
    main()
