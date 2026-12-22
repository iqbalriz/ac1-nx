# Progress log

- 2026-12-21: repository made from the base, Katamari taken out; code generation completes; forge reader and shader
  scan (17,227 shaders).
- 2026-12-22: Renut moved to this game's Direct3D (docs/ac1-notes.md); first PC build started. Not run yet.
- 2026-12-22, evening: the shader step of the first PC build took 32 minutes for 17,227 shaders, no failure (124 MB of
  compressed DXIL and SPIR-V). 91 more shaders found in the executable, for the next build. ac1-nx-installer started: the
  .forge decoder (byte for byte the C reader's output on three archives, 17 runs), the shader records, the Bink movies.
- 2026-12-22, night: the PC version plays: movies, title, tutorial, the laboratory, the Animus timeline, 300 s without a
  fault. Fixed on the way: two functions the analysis had missed (828BCE00, 828BCE08), the executable's shaders, pixel
  shaders registered inline, the bone constants' ring race, the occlusion answers (docs/ac1-notes.md).
- The census (420 s): 0 differences in the generated code's self-checks. 60,835 denormal singles went through float
  copies, so **every Switch folder is configured with `-DBLUR_FPCR_ONE_MODE=OFF`** (`CMAKE_EXTRA`, tools/build_switch.bat).
  The cities are not in this census.
- New generation: 331 promoted call sites (75 % of the indirect calls), three C runtime natives, the H.265 movies' hook.
  347 hooked addresses, none bypassed. Verify run (150 s, every call guarded): memcpy, memset and memmove compared
  1,618,827 times, 0 differences; r1 mirror 760 M calls, stack forwards 5.0 M, call reloads 0.17 M, 0 differences.
- Switch shaders: 17,319 of 17,319 compiled; GLSL package 48 MB, SPIR-V 47 MB. First NRO build started (23:55).
