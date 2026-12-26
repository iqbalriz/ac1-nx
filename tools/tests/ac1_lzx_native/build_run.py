#!/usr/bin/env python3
"""Builds the test with the PC build's own compiler flags and runs it (from the repository's root, after a PC build):
python tools/tests/ac1_lzx_native/build_run.py <work folder outside git> [archive.forge [pieces [seed]]]"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
subprocess.run([sys.executable, HERE + '/extract.py', out], check=True)
cmd = [l for l in subprocess.run(['ninja', '-C', 'app/out/pc', '-t', 'commands', 'renut.exe'], capture_output=True, text=True,
                                 check=True).stdout.splitlines() if 'renut_recomp.115.cpp' in l][0]
cmd = re.sub(r' -MD -MT .*$', '', cmd)
cmd = re.sub(r' -Xclang -include-pch -Xclang ("[^"]*"|\S+)', '', cmd)  # its header as text: it may be older than the SDK's now
sources = {'game': out + '/game_code.cpp', 'test': HERE + '/test.cpp'}
same = out + '/game_built.txt'  # the game's code takes the longest: compiled again only when it or its flags changed
built = cmd + open(sources['game'], encoding='utf-8').read()
if os.path.exists(same) and os.path.exists(out + '/game.obj') and open(same, encoding='utf-8').read() == built:
    del sources['game']
procs = [subprocess.Popen('%s -c "%s" -o "%s/%s.obj"' % (cmd, src, out, name), cwd='app/out/pc') for name, src in sources.items()]
if any([p.wait() for p in procs]):
    sys.exit('build_run: compile failed')
open(same, 'w', encoding='utf-8').write(built)
clang = re.match(r'(\S+)', cmd)[1]
r = subprocess.run('%s --target=x86_64-pc-windows-msvc -fuse-ld=lld -Wl,/debug -Wl,/force:unresolved "%s/game.obj" "%s/test.obj" -o "%s/test.exe"' % (clang, out, out, out),
                   cwd='app/out/pc', capture_output=True, text=True)
# Left unresolved: logging, the guest's clock (the timers are off) and the function table (never reached). Anything else is an error.
missing = [u for u in set(re.findall(r'undefined symbol: ([^\r\n]*)', r.stdout + r.stderr))
           if not re.search('spdlog|fmt|Log|QueryGuestTickCount|ResolveIndirectFunction', u)]
if r.returncode or missing:
    sys.exit('build_run: link failed\n' + '\n'.join(missing) + r.stderr[-1500:])
sys.exit(subprocess.run([out + '/test.exe', 'out/renut_image.bin'] + (sys.argv[2:] or ['../game/Data360_Map_Menu.forge'])).returncode)
