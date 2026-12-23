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
- 2026-12-23, console runs 1 and 2 (the user, handheld, stock clocks: CPU 1020, GPU 460.8 MHz): no crash, CONTINUE loads the
  save, pictures right. Town: 12-21 fps. Per frame at 17.7 fps (stack sampling on): cores 0-2 168 ms of CPU (100 ms of it the
  game's recompiled code, 1,722 functions; the render thread 35 ms with 2,000-2,900 draws; XMA 8 ms), core 3 9 ms and a third
  idle; GPU 34-45 ms. So 30 fps needs about 40 % less CPU and 25 % less GPU. Not waiting on fences, locks or the card.
  Done from it: town's functions in the bulk list (509 -> 883), the level read-back copied by the row
  (CompleteLevelReadbacksLocked: 1.9 ms a frame of uncached loads). Next: A/B of the fourth core (banjo_system_core_xma,
  switch_thread_cores): done, the same spot standing still, 23 reports each: 12.26 -> 13.31 fps (GPU 45.1 ms both, 4,244 / 4,433
  draws a frame, 0 silent gaps), so both go into the built-in settings. A GPU profile (4,200 draws, 1,604 of them shadows; its
  2,048 marks end at 29 of 45 ms), PGO + LTO (E:\ac1pgo, a training session by the user).
- 2026-12-23, evening: third generation (883 copies in the bulk list, 34 min; 347 hooked addresses, 0 bypassed; built_ptr_scan
  0). The player's save loads the console tests' town spot on the PC. Guard run there (256 calls each, then one in 16; about
  2 min of town, walking): 844 of 881 reached, 1,176,781 calls compared, 1 difference: sub_82233500, one byte of a float in
  memory 0xFF / 0x7F (the top byte: a NaN's sign, or a huge value's; not settled yet, the log gives one byte).
- Correction to run 3A's GPU reading: the diagnostic frame's marks ended at 29.2 of 45.8 ms, and the last span took the rest,
  under the name 74B59B1236DF2BE9 (16.5 ms, 11.6 Mpx: everything after it, not that shader). The part of the main pass that
  was measured shades 3.79 Mpx, 4.1x the screen, in 18.9 ms: no sign that Zcull fails. kMaxMarks is 8192 from now on; the
  last 16.5 ms need a new capture. Largest measured: 1D25FECD836F11D4 7.2 ms (0.9 Mpx, 12 fetches), shadow maps 7 ms.
- The difference settled (a second guard run in town, 4000 calls each, then one in 4: 853 of 881 reached, 4,644,337 calls
  compared, the only 4 differences all sub_82233500's): its 8 input floats are all NaN (FFC00000) and the outputs differ in
  the NaNs' signs only (7FC00000 / FFC00000), the compiler's choice (docs/ultimate-fixes.md row 141, which covers registers;
  these are memory). The copy stays.
- PGO training NRO: E:\ac1pgo\gen1 (build_gen1.bat, 31 min; 114,507,291 bytes, sha256 316250f1...; fixed_ctx_check 52,868
  functions, 0 change x27).
