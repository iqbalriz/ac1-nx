#!/usr/bin/env python3
"""build_run.py's comparison for the console's code: both sides built by devkitA64 with the Switch build's own flags (no LTO,
no profile, the context as a plain argument) and run by qemu-aarch64 in WSL. From the repository's root, after a Switch build:
python tools/tests/ac1_lzx_native/build_run_arm.py <work folder outside git> <Switch build folder> [archive.forge [pieces [seed]]]"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
out, build = os.path.abspath(sys.argv[1]), sys.argv[2]
subprocess.run([sys.executable, HERE + '/extract.py', out], check=True)
cmd = [l for l in subprocess.run(['ninja', '-C', build, '-t', 'commands', 'renut'], capture_output=True, text=True,
                                 check=True).stdout.splitlines() if 'banjo_hot_guest.cpp' in l][0]
cmd = re.sub(r' -MD -MT .*$', '', cmd)
cmd = re.sub(r' (-flto\S*|-fno-fat-lto-objects|-fprofile\S*|-fno-profile-values|-DRENUT_FIXED_CTX|-fPIE)(?= )', '', cmd)
gxx = cmd.split(' ')[0]
srcs = (('game', out + '/game_code.cpp'), ('test', HERE + '/test.cpp'), ('host', HERE + '/../ac1_audio_natives/arm_host.cpp'))
procs = [subprocess.Popen('%s -fno-lto -fno-pie -c "%s" -o "%s/arm_%s.o"' % (cmd, src, out, name), cwd=build) for name, src in srcs]
if any([p.wait() for p in procs]):
    sys.exit('build_run_arm: compile failed')
link = ('%s -mtp=soft -nostartfiles -static -no-pie -Wl,--gc-sections -Wl,--allow-multiple-definition -Wl,--no-demangle %s -o "%s/test_arm"' %
        (gxx, ' '.join('"%s/arm_%s.o"' % (out, n) for n, _ in srcs[::-1]), out))
r = subprocess.run(link, cwd=build, capture_output=True, text=True)
missing = sorted(set(re.findall(r"(?:undefined reference to|hidden symbol) [`'](\w+)'", r.stdout + r.stderr)))
# Never reached: logging, the guest's clock (the timers are off) and calls by address other than the one the site expects.
other = [u for u in missing if not re.search('spdlog|fmt|Log|QueryGuestTickCount|g_guest_clock_line|ResolveIndirectFunction|rex_targets|g_rex_site_cache_dirty', u)]
if other:
    sys.exit('build_run_arm: link failed\n' + '\n'.join(other) + r.stderr[-1500:])
if missing:  # address 0
    r = subprocess.run(link + ''.join(' -Wl,--defsym=%s=0' % u for u in missing), cwd=build, capture_output=True, text=True)
if r.returncode:
    sys.exit('build_run_arm: link failed\n' + r.stderr[-1500:])


def wsl(path):
    path = os.path.abspath(path).replace('\\', '/')
    return '/mnt/' + path[0].lower() + path[2:]


sys.exit(subprocess.run(['wsl', '-d', 'Ubuntu', '--', 'qemu-aarch64', '-cpu', 'cortex-a57', wsl(out + '/test_arm'),
                         wsl('out/renut_image.bin'), wsl((sys.argv + ['../game/Data360_Map_Menu.forge'])[3])] + sys.argv[4:]).returncode)
