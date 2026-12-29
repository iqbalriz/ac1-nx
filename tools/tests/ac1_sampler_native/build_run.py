#!/usr/bin/env python3
"""Builds the test with the PC build's own compiler flags (the game's code and the natives with the generated code's, the setters
with the renderer's) and runs it (from the repository's root, after a PC build):
python tools/tests/ac1_sampler_native/build_run.py <work folder outside git> [calls [seed]]"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
D3D = os.path.abspath('app/src/renut_engine/gpu/d3d')
out = os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
subprocess.run([sys.executable, HERE + '/extract.py', out], check=True)
lines = subprocess.run(['ninja', '-C', 'app/out/pc', '-t', 'commands', 'renut.exe'], capture_output=True, text=True, check=True).stdout.splitlines()


def command(source):  # its flags (no precompiled header: the tree may be newer), the stand-ins and the extracted files first
    cmd = re.sub(r' -MD -MT .*$| -Xclang -include-pch -Xclang "[^"]*"', '', [l for l in lines if source in l][0])
    return cmd.replace(' -I', ' -I"%s/standin" -I"%s" -I' % (HERE, out), 1)


game, renderer = command('renut_recomp.115.cpp'), command('d3d_native_state.cpp')
srcs = (('game', game, out + '/game_code.cpp'), ('test', game, HERE + '/test.cpp'), ('renderer', renderer, HERE + '/renderer.cpp'),
        ('state', renderer, D3D + '/d3d_native_state.cpp'), ('native', renderer, D3D + '/ac1_sampler_native.cpp'))
procs = [subprocess.Popen('%s -c "%s" -o "%s/%s.obj"' % (cmd, src, out, name), cwd='app/out/pc') for name, cmd, src in srcs]
if any([p.wait() for p in procs]):
    sys.exit('build_run: compile failed')
clang = re.match(r'(\S+)', game)[1]
r = subprocess.run('%s --target=x86_64-pc-windows-msvc -fuse-ld=lld -Wl,/force:unresolved %s -o "%s/test.exe"' %
                   (clang, ' '.join('"%s/%s.obj"' % (out, s[0]) for s in srcs), out), cwd='app/out/pc', capture_output=True, text=True)
# Left unresolved: logging (never reached). Anything else is an error.
missing = [u for u in set(re.findall(r'undefined symbol: (.*)', r.stdout + r.stderr)) if not re.search('spdlog|fmt|Log', u)]
if r.returncode or missing:
    sys.exit('build_run: link failed\n' + '\n'.join(missing) + r.stderr[-1500:])
sys.exit(subprocess.run([out + "/test.exe", "out/renut_image.bin"] + (sys.argv[2:] or ["400000"]), timeout=600).returncode)
