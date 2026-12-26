#!/usr/bin/env python3
"""ac1-nx (2026-12-26), ac1_texel_step_memo: the remembered texel step sizes (app/thirdparty/plume/plume_deko3d_texel_memo.h).

Deko3DTexelStepSize is taken from plume_deko3d.cpp as it stands and compiled with the memo:
  - the same two words as the function's own, for every scale code (also with bits above it), sizes from 0 to past the largest,
    heights words of all kinds, asked in turn so that entries push each other out, where it returns false too;
  - what a frame asks at several resolutions, over and over: each question worked out once;
  - bindTextures asks through it, and with the setting off the function itself.

    python tools/tests/ac1_texel_step_memo_test.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
PLUME = os.path.join(ROOT, 'app', 'thirdparty', 'plume')
bad = 0


def check(what, ok):
    global bad
    print('  %s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        bad += 1


device = open(os.path.join(PLUME, 'plume_deko3d.cpp'), encoding='utf-8').read()
commands = open(os.path.join(PLUME, 'plume_deko3d_commands.cpp'), encoding='utf-8').read()

function = device[device.index('    static float rcpRounded(float x)'):]
function = function[:function.index('\n    }\n', function.index('bool Deko3DTexelStepSize(')) + 7]
check('the function reads nothing but its arguments (no static, no global of the file)',
      not re.search(r'\bg_\w+', function) and function.count('static') == 1)  # (rcpRounded's own)
step = commands[commands.index('void Deko3DCommandList::texelStep('):]
step = step[:step.index('\n    }\n')]
check('texelStep: the memo with the setting on, else the function itself',
      re.search(r'if \(g_texelStepMemo\.load\(std::memory_order_relaxed\)\)\s+texelStepMemo\.get\(Deko3DTexelStepSize, '
                r'width, height, code, heights, out\);\s+else\s+Deko3DTexelStepSize\(width, height, code, heights, out\);', step) is not None)
check('nobody asks the function past texelStep', commands.count('Deko3DTexelStepSize(') == 1)

CODE = r"""
#include "plume_deko3d_texel_memo.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
namespace plume {
%s
}
using namespace plume;
struct Question { uint32_t width, height, code, heights; };
static uint64_t calls = 0, differ = 0, refused = 0;
static bool Counted(uint32_t w, uint32_t h, uint32_t code, uint32_t heights, uint32_t out[2]) {
  ++calls;
  return Deko3DTexelStepSize(w, h, code, heights, out);
}
static void Ask(Deko3DTexelStepMemo &memo, const Question &q) {
  uint32_t a[2] = {7, 7}, b[2] = {9, 9};
  refused += !Deko3DTexelStepSize(q.width, q.height, q.code, q.heights, a);
  memo.get(Counted, q.width, q.height, q.code, q.heights, b);
  if ((a[0] != b[0] || a[1] != b[1]) && differ++ < 8)
    std::printf("%%u x %%u code %%u heights %%08X: %%u x %%u, the memo %%u x %%u\n", q.width, q.height, q.code, q.heights, a[0], a[1], b[0], b[1]);
}
int main() {
  auto memo = std::make_unique<Deko3DTexelStepMemo>();
  std::mt19937 r(12345);
  const uint32_t sizes[] = {0, 1, 2, 3, 5, 16, 45, 80, 160, 180, 240, 256, 288, 320, 360, 480, 512, 540, 576, 640, 720, 768, 800, 853,
                            960, 1024, 1080, 1280, 1365, 1920, 2048, 4095, 4096, 65535, 65536, (1u << 20) - 1, 1u << 20, (1u << 20) + 1,
                            0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu};
  const uint32_t heights[] = {0, 1, 720, 576u | 288u << 16, 1080u | 540u << 16, 480u | 720u << 16, 0xFFFFu, 0xFFFF0000u, 0xFFFFFFFFu};
  uint64_t asked = 0;
  for (uint32_t w : sizes)
    for (uint32_t h : sizes)
      for (uint32_t code = 0; code < 16; ++code)
        for (uint32_t s : heights)
          for (int twice = 0; twice < 2; ++twice, ++asked)
            Ask(*memo, {w, h, code, s});
  std::vector<Question> last(200);
  for (uint32_t k = 0; k < 1500000; ++k, ++asked) {
    const uint32_t limit = k & 1 ? 2048 : 1u << 20;
    Question &q = last[r() %% last.size()];
    if (r() %% 4 == 0)
      q = {r() %% limit + 1, r() %% limit + 1, r() & 7, r() & 1 ? r() : (r() %% 1081) | (r() %% 1081) << 16};
    Ask(*memo, q);
  }
  std::printf("asked %%llu, differ %%llu, refused by the function %%llu\n", (unsigned long long)asked, (unsigned long long)differ,
              (unsigned long long)refused);
  // A frame's questions: the scaled targets and the smaller ones made from them, at a scale code or two, asked by 1,100 draws.
  uint64_t worked_out = 0, questions = 0;
  for (uint32_t lines : {360u, 480u, 540u, 576u, 648u, 720u, 1080u}) {
    std::vector<Question> frame;
    for (uint32_t divide : {1u, 2u, 4u, 8u, 16u})
      for (uint32_t code : {4u, 1u})
        frame.push_back({lines * 16 / 9 / divide, lines / divide, code, lines | lines << 16});
    memo = std::make_unique<Deko3DTexelStepMemo>();
    calls = 0;
    for (uint32_t draw = 0; draw < 1100; ++draw)
      for (uint32_t k = 0; k < 3; ++k)
        Ask(*memo, frame[r() %% frame.size()]);
    worked_out += calls;
    questions += frame.size();
  }
  std::printf("frames at 7 resolutions: %%llu questions, worked out %%llu times\n", (unsigned long long)questions,
              (unsigned long long)worked_out);
  return differ != 0 || refused == 0 || worked_out != questions;
}
"""

cxx = next((c for c in ('C:/devkitPro/msys2/clang64/bin/clang++.exe', shutil.which('clang++'), 'C:/Program Files/LLVM/bin/clang++.exe',
                        shutil.which('g++')) if c and os.path.isfile(c)), None)
if not cxx:
    check('a host C++ compiler', False)
else:
    with tempfile.TemporaryDirectory() as folder:
        source, program = os.path.join(folder, 'memo.cpp'), os.path.join(folder, 'memo.exe')
        with open(source, 'w', encoding='utf-8') as f:
            f.write(CODE % function)
        built = subprocess.run([cxx, '-std=c++20', '-O2', '-static', '-Wall', '-Wno-unused-command-line-argument', '-I', PLUME, source,
                                '-o', program], capture_output=True, text=True)
        if built.returncode or built.stderr:
            print(built.stderr[:4000])
        check('compiles without a warning', built.returncode == 0 and not built.stderr)
        if built.returncode == 0:
            ran = subprocess.run([program], capture_output=True, text=True)
            print('  ' + ran.stdout.strip().replace('\n', '\n  '))
            check('the memo gives the function\'s answers, and each of a frame\'s questions is worked out once', ran.returncode == 0)
print('ac1_texel_step_memo_test: %s' % ('OK' if not bad else '%d FAILED' % bad))
sys.exit(1 if bad else 0)
