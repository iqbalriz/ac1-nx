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
- 2026-12-23, night: first Switch NRO (d0bcd69c, 15.6 min, fixed_ctx_check 0). Ryujinx, first try: movies, title, tutorial,
  laboratory, Animus timeline and its control lesson; emu1 300 s, emu2 480 s, emu3 720 s (profile), emu4 470 s: no
  crash, no missing shader, the pictures as on the PC. 1,200 to 1,550 draws a frame in the laboratory. With a warm cache
  emu4 had 0 draws waiting for a compile.
- 507 machine copies from emu3's profile (tools/switch_hot_bulk.py --min-samples 1); second generation, 34 min. PC verify
  run 300 s: 503 of 507 reached, 183,567,410 calls compared, 0 differences. NRO 177.3 MB (shaders inside).
- Played by hand on the PC (`--input_live_file`, 20 min): CONTINUE loads the save, crowd, grab and throw, sprint, the
  first assassination, being hunted. The cities, sword fights and long play: not yet seen on any platform.
- H.265 movies: DemoIntro 150.2 -> 57.7 MB (cq 28, mean 40.6 dB), UBI_LOGO 8.7 -> 1.9 MB (cq 32, 47.0 dB); shown right in
  Ryujinx with the software decoder (`ac1_hevc_nvdec = false`), every tag found. NVDEC: the console only.
- audio_speaker_config = 1: the game still fills all six channels (two 75 s runs), so nothing to gain; default kept.
- Coverage levels: PC pipeline lists share no key with the Switch's. From emu4's list (1,939 pipelines), its first 75 %
  as the sample: 95 % at score >= 0.3607 (39,775 variants), 97 % at 0.2006, 99 % never reached. Provisional: a console
  session's list replaces it.
- Release-shaders NRO (`app/out/switch-release`, 79.9 MB, 33d1f257; fixed_ctx_check 0). ac1-nx-installer builds the whole
  package in Node: 57 min for 17,319 shaders (10,115 different) and 79,301 variants, 7.4 GB, check_zip OK. The page's GLSL
  is not the PC build's text (another DXC version: names, small merged expressions), as in the other ports.
- The release command (`ac1/out/make_release.sh`) must carry `--raw-inputs LIST --generic`: without them every drawn vertex
  shader compiles on the console (Ryujinx pkg1, 300 s: 103 variants, 7 held up a draw).
- The movies' H.265 step of the page is not tested: Node has no encoder.
- 2026-12-23, morning: with those arguments the package (79,301 variants) leaves **2** run-time compiles in a 420 s Ryujinx run
  (pkg2), both in the prebuild, none holding up a draw; pictures as before. `ac1/out/console_test1` holds the first
  console test: the package with DemoIntro and UBI_LOGO as H.265 (shown right in Ryujinx, software decoder: ct1) and the log on.
