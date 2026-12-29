#!/usr/bin/env python3
"""No asm of ours leaves for a C label by tbz or tbnz (ac1-nx, 2026-12-29).

An `asm goto` inlined into a game function lands wherever that function is, and its label can stand anywhere in it. tbz and
tbnz reach 32 KB; Assassin's Creed's sub_8226CE60 is 88 KB of machine code, and sdk/include/rex/thread/event_word.h's
`tbnz ..., %l[shut]` stopped the link 50 KB from its label ("conditional branch out of range", an LTRANS part's assembler).
cbz, cbnz and b.<condition> reach 1 MB. GCC's own branches are no matter: it knows how long its functions are.
"""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
PLACES = ['sdk/include', 'sdk/src', 'app/src', 'tools/batch9']
SHORT = re.compile(r'\btbn?z\b[^"\n]*%l(\[|\d)')


def short_jumps(text):
    return [n for n, line in enumerate(text.splitlines(), 1) if SHORT.search(line)]


class Reach(unittest.TestCase):
    def test_finds_one(self):
        self.assertEqual(short_jumps('a\n  "   tbnz %x[next], #35, %l[shut]\\n"\n  "   b.ne %l[shut]\\n"\n  "tbz w1, #5, 3f\\n"\n'), [2])

    def test_sources(self):
        found = []
        for place in PLACES:
            for path in sorted((ROOT / place).rglob('*')):
                if path.suffix in ('.h', '.hpp', '.inl', '.inc', '.cpp', '.c', '.py') and path.is_file():
                    text = path.read_text(encoding='utf-8', errors='replace')
                    found += ['%s:%d' % (path.relative_to(ROOT).as_posix(), n) for n in short_jumps(text)]
        self.assertEqual(found, [])


if __name__ == '__main__':
    unittest.main()
