#!/usr/bin/env python3
"""Builds the test with the PC build's own compiler flags and runs it (from the repository's root, after a PC build):
python tools/tests/ac1_capsule_native/build_run.py <work folder outside git> [calls [seed]]"""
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
procs = [subprocess.Popen('%s -c "%s" -o "%s/%s.obj"' % (cmd, src, out, name), cwd='app/out/pc')
         for name, src in (('game', out + '/game_code.cpp'), ('test', HERE + '/test.cpp'))]
if any([p.wait() for p in procs]):
    sys.exit('build_run: compile failed')
clang = re.match(r'(\S+)', cmd)[1]
r = subprocess.run('%s --target=x86_64-pc-windows-msvc -fuse-ld=lld -Wl,/force:unresolved "%s/game.obj" "%s/test.obj" -o "%s/test.exe"' % (clang, out, out, out),
                   cwd='app/out/pc', capture_output=True, text=True)
# Left unresolved: logging, the guest's clock (the timers are off) and the function table (never reached). Anything else is an error.
missing = [u for u in set(re.findall(r'undefined symbol: (.*)', r.stdout + r.stderr))
           if not re.search('spdlog|fmt|Log|QueryGuestTickCount|ResolveIndirectFunction', u)]
if r.returncode or missing:
    sys.exit('build_run: link failed\n' + '\n'.join(missing) + r.stderr[-1500:])
sys.exit(subprocess.run([out + '/test.exe', 'out/renut_image.bin'] + (sys.argv[2:] or ['400000'])).returncode)
