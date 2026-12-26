#!/usr/bin/env python3
"""build_run.py's comparison for the console's code: all of it built by devkitA64 with the Switch build's own flags (no LTO, no
profile, the context as a plain argument) and run by qemu-aarch64 in WSL. From the repository's root, after a Switch build:
python tools/tests/ac1_sampler_native/build_run_arm.py <work folder outside git> <Switch build folder> [calls [seed]]"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
D3D = os.path.abspath('app/src/renut_engine/gpu/d3d')
out, build = os.path.abspath(sys.argv[1]), sys.argv[2]
os.makedirs(out, exist_ok=True)
subprocess.run([sys.executable, HERE + '/extract.py', out], check=True)
lines = subprocess.run(['ninja', '-C', build, '-t', 'commands', 'renut'], capture_output=True, text=True, check=True).stdout.splitlines()


def command(source):  # its flags, the test's stand-ins and the extracted files first on the include path
    cmd = re.sub(r' -MD -MT .*$', '', [l for l in lines if source in l][0])
    cmd = re.sub(r' (-flto\S*|-fno-fat-lto-objects|-fprofile\S*|-fno-profile-values|-DRENUT_FIXED_CTX|-fPIE)(?= )', '', cmd)
    return cmd.replace(' -I', ' -I"%s/standin" -I"%s" -I' % (HERE, out), 1) + ' -fno-lto -fno-pie'


game, renderer = command('banjo_hot_guest.cpp'), command('d3d_native_state.cpp')
gxx = game.split(' ')[0]
srcs = (('game', game, out + '/game_code.cpp'), ('test', game, HERE + '/test.cpp'), ('renderer', renderer, HERE + '/renderer.cpp'),
        ('state', renderer, D3D + '/d3d_native_state.cpp'), ('native', renderer, D3D + '/ac1_sampler_native.cpp'),
        ('host', game, HERE + '/../ac1_audio_natives/arm_host.cpp'))
procs = [subprocess.Popen('%s -c "%s" -o "%s/arm_%s.o"' % (cmd, src, out, name), cwd=build) for name, cmd, src in srcs]
if any([p.wait() for p in procs]):
    sys.exit('build_run_arm: compile failed')
link = ('%s -mtp=soft -nostartfiles -static -no-pie -Wl,--gc-sections -Wl,--allow-multiple-definition -Wl,--no-demangle %s -o "%s/test_arm"' %
        (gxx, ' '.join('"%s/arm_%s.o"' % (out, s[0]) for s in srcs[::-1]), out))
r = subprocess.run(link, cwd=build, capture_output=True, text=True)
missing = sorted(set(re.findall(r"(?:undefined reference to|hidden symbol) [`'](\w+)'", r.stdout + r.stderr)))
other = [u for u in missing if not re.search('spdlog|fmt|Log', u)]
if other:
    sys.exit('build_run_arm: link failed\n' + '\n'.join(other) + r.stderr[-1500:])
if missing:  # logging (never reached): address 0
    r = subprocess.run(link + ''.join(' -Wl,--defsym=%s=0' % u for u in missing), cwd=build, capture_output=True, text=True)
if r.returncode:
    sys.exit('build_run_arm: link failed\n' + r.stderr[-1500:])


def wsl(path):
    path = os.path.abspath(path).replace('\\', '/')
    return '/mnt/' + path[0].lower() + path[2:]


sys.exit(subprocess.run(['wsl', '-d', 'Ubuntu', '--', 'qemu-aarch64', '-cpu', 'cortex-a57', wsl(out + '/test_arm'),
                         wsl('out/renut_image.bin')] + (sys.argv[3:] or ['60000'])).returncode)
