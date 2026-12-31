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
- Ryujinx, emu5 (the training NRO, the player's save, 420 s): CONTINUE loads the town, right picture, the only error line
  the known \Device one; pgo/banjo_pgo_1.stream 9.0 MB, merged without an error. A first PGO + LTO build is made from it
  (E:\ac1pgo\use1; town standing still only), the console session's stream replaces it.
- The training session on the console (run 5, 22 min, 110 of 130 reports with a heavy scene, 12.6 fps there, no crash, no new
  error line): banjo_pgo_1.stream 9,931,057 bytes, sha256 1c450fae... (the card's and the copy equal), 620 .gcda files in
  E:\ac1pgo\pgo-inplace (the emulator's profile kept in pgo-inplace-emu5). Final build: E:\ac1pgo\build_use2.bat -> use2.
- use1 (from emu5's profile): 86,621,723 bytes, sha256 626f7c7a...; profile check 0 missing, 0 changed; fixed_ctx_check 0.
- Ryujinx, emu6 (use1, 420 s): town loads, right picture, no new error line. Its render thread there 73 ms a frame against
  the training NRO's 113 (the emulator, not a measurement of the gain).
- use1 and ac1_run3C.toml (run3B's keys + a frame diagnostic at 200 s) on the card at the user's word, for test C.
- The card's save was past the town (the user: controlling Desmond). Saved whole and hash-checked in
  out/console_test1/save_desmond (GET http://<console>:4150/files?path=... reads binary files intact, unlike autopilot get);
  the town save (console_test1/renut, 18:24) put on the card for test C. To put back after the test.
- Test C (run3C, use1 = PGO + LTO + 883 copies, standing at the same spot, 38 reports): 14.63 fps (3B: 13.31), render thread
  37.0 ms (62.2), GPU 45.1, 0 silent gaps, no new error. The five TaskThreads did not gain (151 ms a frame, 3B 152), nor the
  sound thread (20). All cores together: 342 % x 68.4 ms = 234 ms a frame at 1020 MHz; 30 fps has 133 ms on four cores. The game
  code is flat (run 2: 1,722 functions, the top 100 = 53 %); the only block that stands out is the sound mixer, about 10 ms in
  828B89D0, 828B51E8, 828CF3E0. use1 was trained at this very spot, so use2 should measure about the same here.
- The whole GPU frame (2,737 marks, none dropped): 45.0 ms at 460.8 MHz; main pass 31.1 ms / 10.7 Mpx, shadow maps 6.9, depth
  resolves 2.6, resolves 1.8, 320x180 passes 1.5. Largest: PS 1D25FECD836F11D4 8.3 ms (0.93 Mpx, 110 draws), 59D1124C 3.8,
  4CA0820B 3.2, 01A0001C 2.6. No single fault; the main pass is spread over many shaders.
- The user (2026-12-23): no overclocking; stock clocks are the target.
- Next lead: `renut_occlusion_real` (the game's own occlusion queries, answered 1000 samples = visible until now; both hooks
  are in this port: 82151F00 Issue, 82152188 GetData). deko3d only, so Ryujinx (emu7, with use2) and then the console.
- use2 (the console session's profile): 86801947 bytes, sha256 f2bc1187...; emu7 = use2 + renut_occlusion_real.
- emu7 (use2 + renut_occlusion_real, 420 s): town, right picture, no new error line, ~4,270 draws a frame (emu6 ~4,200). The
  option did nothing: 1,375,000 answers "without a pair", because the game issues every query while a command buffer records,
  which the port's Issue hook skipped.
- How the game uses them: the depth pass (sub_82136E80 mode 1, on the job threads) puts a query around every object; the main
  pass (mode 2) reads it (sub_827D4650, GetData of 16 bytes: passed, total) and skips the object when total is 0 or passed /
  total is at most 5 %. One query object per object number (sub_8282F630: table 82C36EA4, index at the entry + 8), kept while
  the object lives; bit 0 of its word = the camera is inside the box, visible. The 4-byte reads (sub_827D45A8) are the sun
  glare's, from a pool.
- Recorded queries now work (renut_occlusion_real, still off by default): marks beside the recording's ops (query_marks), at
  the replay a report each into a ring of 16,384, an END and the BEGIN right after it sharing one; the answer is the newest
  pair the GPU has written, at most 4 frames old, else visible. Only 0 samples hide (no total on the host, so the console's
  5 % rule is not copied: more is drawn than on the console, never less, apart from an answer a frame or two old). Merged and
  sorted draws stop at a mark. The glare's queries stay at 1000, as before.
- emu8 (the recorded queries, answers kept by query object): 48 % hidden, 3,755 draws a frame, but the ground, the player and
  the nearest house front were missing in some captures. emu9 (renut_occlusion_diag, the reports logged): the counts are
  right, they belonged to other objects. The query objects go round: sub_8282D4E0 (the lookup the calls really go to, not
  sub_8282F630) hands them out one after the other per thread each frame, the object's index -> slot kept in the table at
  this + 10540. The console reads the same frame's counts (GetData spins until the GPU is done); the port's are 1-4 frames old.
- Fix: the counts are kept by the game's object (the list entry's first word), taken in a hook of sub_8282D4E0. Its two calls
  were promoted to __imp__sub_8282D4E0 (renut_recomp.115 / .138): changed by hand to sub_8282D4E0, as code generation does for
  a hooked function (tools/hook_bypass_check.py after the next generation).
- emu10: no counts at all (0 reports): the town's copies of sub_82136E80 and sub_8282F678 hold sub_8282D4E0 inline, so the
  hook was never reached (tools/hook_bypass_check.py does not look into the copies). Instead of the hook,
  tools/ac1_query_object.py (a step of post_codegen.py, after localize_native.py) writes a call of ac1_note_query_object(object,
  slot) after each lookup, in the copies and in the originals.
- emu11 (counts kept by object, 380 s): 53 % hidden, 47 % visible, 0.04 % not in yet, no answer that flipped from many samples
  to 0; draws a frame in town 4,200 -> 3,610 (-14 %); the picture complete in every town capture. The ground's brightness moves
  between about 100 and 168 in every run (emu5 to emu11): the game's clouds, not this. The answers are for a still camera; what
  comes out from behind a wall while moving can be a frame or two late: to look at on the console.
- For console test D: E:\ac1pgo\use2\renut.nro (86,826,523 bytes, sha256 5e763395...) and ac1_run3D.toml (run3C's +
  renut_occlusion_real = true).
- Test D's build and toml put on the card at the user's word (hashes equal); the town save was there already.
- Test D (run3D, 2026-12-23: use2 5e763395 + renut_occlusion_real, still at the same spot, 26 reports, medians): 16.46 fps (test
  C 14.69, +12 %), render thread 27.1 ms (36.7), GPU 37.8 ms (45.1), draws a frame 3,711 (4,264), 53 % of the queries hidden,
  0 silent gaps, no new error line. Moving afterwards: 21 to 31 fps. use2's own part (another PGO profile than test C's use1) is
  not measured apart. All cores together 339 % x 61 ms = 207 ms a frame (C 234); 30 fps has 133. The picture while moving: the
  user's word is still to come.
- Where the CPU goes (run 2's sampled profile, before the PGO build): the game's own code about 100 ms a frame, flat; the
  sound mixer (828B89D0, 828B51E8, 828CF3E0) 10; the recording of draws (NewOp) 6.7; the render thread was 35, now 27.
- 2026-12-24, sound natives and the recorder. Hand-written natives of the sound thread's three large pieces (reverb sub_828B51E8 from pgr4-nx's, sample-rate converter sub_828CF3E0, ramped mix sub_828B8DA8) and XMemCpy (sub_82130C60). Bit for bit the generated code on random memory: PC build (36,000 reverbs, 48,000 of each other) and devkitA64's code under qemu-aarch64 (16,000 reverbs, 40,000 of each other): `tools/tests/ac1_audio_natives`. AC1's reverb differs from PGR4's in two places: the low-pass loop is 8x unrolled (position 0 fuses x * (gain * (1 - a))), and the late sums add taps 6 / 13 before 26 / 19.
- NewOp: the "words set" scan and the Begin image are made only with banjo_renut_replay_inherits, their only reader (off here).
- State tags not narrowed (ssasr_tags_narrow): 19.8 chunks marked an op, 5.0 changed, but nearly every op carries 5 to 9 tags at once (bits 6, 9, 18, 19, 27, 28, 37, 38), each to be traced through the game's inline setters; worth about 0.3 ms a frame at most.
- NRO 7f5f3ea1 (PGO + LTO, gen1's profile): fixed_ctx_check 53,690 functions, 0 bad; Ryujinx emu12: town picture complete, no new errors, 53 % of the queried objects hidden. Not yet measured on the console.
- 2026-12-24, console test E (NRO 7f5f3ea1) failed: a constant full-scale buzz from the start (187.5 Hz comb, the mixer's 256-sample block). Cause: the reverb native's final mix read the late signal from the guest's stack frame, which only the generated code writes; it now reads its own buffers. The random test had hidden it (the game's code ran first and left the frame behind): it fills the dead stack with garbage now. Fixed NRO 9d3f4365. Checked: 7 random runs on the PC's and devkitA64's code, no difference; the PC game's own sound (`--audio_dump_output_s`), comb 6 dB at worst with the natives on and off (the fault: 40 and more); Ryujinx with SDL's disk driver, 240 s from the start into the town: sound throughout, no comb (12 dB at worst, in a quiet passage). The faulty NRO gave digital silence there, not the console's buzz, so the emulator run shows the fix's sound but not the fault itself.
- Any audio native: compare the game's own sound with the native on and off before a console test.
- 2026-12-25, console test E2 (NRO 9d3f4365, test D's settings, same save and spot, handheld, normal clocks). Standing, median of the profiler's reports: 17.45 fps (57.3 ms) against test D's 16.40 (61.0 ms); all threads 195 ms a frame against 208; the game's sound thread (828AFDF0) 9.7 ms against 18.4; render thread 27.5 (27.2), GPU 37.5-38.5 (37.7-38.2), draws the same (3,630-3,770). Every core busy (core 3 idle 3 %). Sound: 0 silent gaps in the log; how it sounded is the player's to say. Walking: 17-27 fps, another route than test D's, not comparable.
- The 1.65 s frame about 200 s in, in both tests, is our own `deadpool_frame_diag_at_s = 200` capture, not the game. Take the key out of a test's toml unless the capture is wanted.
- Left to 30 fps at that spot: CPU 195 -> 133 ms a frame (-32 %), GPU about 38 -> 33 ms (-12 %). A lower handheld resolution (`banjo_renut_render_height_handheld`, dynamic 540-720) can only help the GPU half; standing there the CPU is the limit.
- 2026-12-25, the crowd (`ac1_crowd_size`, percent, the game menu's row "Crowd size", 100 by default; app/src/ac1_crowd.cpp). In
  Masyaf the game keeps 105 to 108 people: its limit for the whole crowd is 120 (AI settings, 82CB7E1C -> +0x28) and
  passers-by stop at 90 % of it; the regions' own targets add up to 54 there, the rest are placed groups. The setting scales
  both of the game's numbers (the density through 82521EB8, reached by its vtable only: `SetFunction`, no code generation; the
  limit in the game's memory), so it acts at once, and the game takes people away only out of sight.
- What a person costs (PC version, all threads, ms of CPU a frame, the same spot, 40 s each): 108 people 204.5 to 211.2, 78
  people 185.2, 57 people (50 %) 159.3, 43 people 144.6: about 1 ms, half a percent of the frame each. Draws 4,250 -> 3,840 at
  50 %. 82131598 is the task threads' wait, no spinning.
- Where the task threads' time goes, by the game's call chains (app/src/ac1_stacks.cpp, `ac1_stacks_from_s`; read with
  out/play/stk.py and stkdiff.py), ms a frame on the PC with 108 -> 57 people: drawing 8282C370 58 -> 44, physics queries
  8226CAB0 19 -> 11, animation 82193B20 11 -> 3 and 82193910 7.5 -> 2, 8218D550 10 -> 6, 8221C580 8 -> 4, 82322F38 8 -> 7.
- The console's captured town frame has 3,689 draws: depth first 828, the four shadow maps 1,605 (95, 525, 215, 770), the
  picture 879 + 176, HUD 181.
- `banjo_renut_smaa_after_ps` = 4908D77FE272F065 (the frame's last pass before the HUD), so the handheld resolution rows of the
  game menu act; `banjo_renut_dynamic_resolution_docked` = false keeps docked mode as it was.
- 2026-12-25, work of the renderer in turns (options, off by default; app/src/ac1_shadows.cpp has how and why). At the test
  spot on the PC with half the crowd (54 people), all threads, ms of CPU a frame: the game as it is 131.8; far shadow maps
  and the test of what is hidden every 3rd frame 116.7 to 119; with drawing jobs four times as large 110.6 to 116, eight
  times 109 to 111. Draws 3,843 -> 2,977. While the camera turns the far maps are drawn at every frame, so walking saves less.
- The first form crashed when Masyaf loaded: the game never clears its map from an object to that object's query
  (renderer + 0x292C, 8,192 x 2 bytes), and an object that came into view in a frame without the test had whatever lay in that
  memory. It is cleared once now. 215 s of walking and turning (hidwalk): no crash, no hang, 58.8 fps on average.
- Leaving out the shadow casters nobody can see (exact): 0 of 1,181 in the captured frame; dropped.
- `ac1_set_at` (app/src/ac1_schedule.cpp): a list of settings changed by themselves at given seconds of a run, from the first
  picture of a town on, with the frame times between two changes in the log. One console run compares seven set-ups while
  the player only stands still. Run through once on the PC (sched3): every step taken. out/play/phases.py makes the table.
- `menu_script` ("250:MENU;252:DOWN*6"): keys for the game menu in the emulator; the menu cannot be shown by the PC build.
- For console test F: 576 lines handheld, 25 -> 50 -> 35 -> 25 % crowd, both turns at 3, job size 4 (8 and 1 compared):
  out/console_test1/ac1_run4.toml.
- The sound: the console's decoder thread took 13 % of a core (17,300 frames in ten seconds, 13 % of them answered by the cache of
  decoded frames, which was full at the base's 24 MB and dropped as many as it took in). With room for all, the town's loops
  fill it in two minutes (188.6 MB, 128,332 frames) and 97 to 100 % are answered. 256 MB is the Switch build's default now.
- What the task threads wait for (PC, half the crowd, options on): of a frame's 20.7 ms, 17.9 have all five at work, 0.4 four, 0.6
  three, 0.9 two, 0.9 one. In those 2.5 ms runs mostly the task 82172030, in many pieces: the HUD (827A8AF0, 0.48 ms with three
  or more idle), the scene's set-up 827A8A60 and 8282DA58 (0.2 each), 8282DDB0 (0.19), 821747C8, 82174988, 82130910 (0.11 to 0.15).
- Emulator run emu14 of the test version ended at the call-chain sampler's start: std::thread::detach always throws on the Switch
  ("Function not implemented"; rex_crash.log named the build, the image offsets and the guest's chain). `ac1::StartThread`
  (ac1_stacks.cpp) starts a libnx thread there, before the game's threads for a sampler, behind them otherwise; ac1_keys.cpp's
  wait dump had the same call. Before that point the run was right: the menu's rows change the crowd (100 to 50 % within ten
  seconds) and the distant shadows live and write both to the toml, the schedule waits for the town, no errors.
- The fixed build (02b25560) in the emulator: emu15 the console test's own schedule from start to end (every step, the call-chain
  sampler too: 5,760 rounds in 15 s; no crash, no errors; one pause of 10 s in which the whole emulator stood still, not seen
  in any other run), emu16 the menu in a picture ("Crowd size 50 %", "Distant shadows Every 3rd frame", the help text under them),
  emu17 45 s of the town's sound from `audio_dump_s`: peak 0.15, no 187.5 Hz comb. The emulator's clock (the log's times) runs
  25 s behind the PC's, and its own volume was at 0 %, so a recording of its output says nothing: use the game's own dump.
- `menu_script` was not asked for its presses while the frame counter showed (ImGuiDrawer asks the dialogs for a frame only until
  one wants it): the menu steps it in OnDraw too. Test runs only; the buttons that open the menu go another way.
- The visibility test sub_827D81C8 (with 827D8428 and the two box-against-planes leaves 827B7DD0 and 827B7FF0; 3 of 178 units of
  the town's samples with its callers) as an exact native: app/src/cpu/hot/ac1_hand_visible.h, `ac1_hand_visible`. Four planes at
  once instead of one after the other, the same sums in the same order. tools/tests/ac1_visible_native compares it with the
  generated code: 2,000,000 random calls on the PC and 60,000 with the console's compiler under qemu, 0 different (memory, r1, r3
  in 64 bits, the flush mode). 0.17 to 0.20 us a call before, 0.10 to 0.12 after (PC). It needs a new code generation (hand.txt).
- Counting run for the next generation (290 s, standing and walking in Masyaf, PC): 888 copies counted (out/hot_insns.json,
  out/hot_entries.json), 662.9 M indirect calls at 8,137 places, 71.5 % of them to their place's most frequent target; 396 places
  more get a direct call, 57 lose the one-entry cache.
- 2026-12-25, why the town's busiest functions ran without a machine copy: `app/src/renut_branch_thunks.inc` (tools/branch_thunks.py;
  no other port has the file) names 171 times a register helper as a thunk's target (`__restgprlr_28` ...), and
  tools/localize_native.py takes every name in the sources for a function an app hook may replace. So a function that saves
  registers was refused as a part of another one's copy (2,406 times in this generation, and 692 "may replace it"), and a copy's own
  restore stayed a real call. The list names the originals now (`__imp____restgprlr_28`), which the scans leave out. On the raw
  generation, with the same limits: 881 copies take in 9,139 functions instead of 3,428, with the town's list (1,076 copies)
  11,291 instead of 4,190; no refusal of a helper is left.
- The same scans read the code generator's own sources, which name the helpers from register 14 on as strings: 15 refusals here, 47 in
  Kane & Lynch, 43 in Transformers, and what is live behind such a call was unknown. `direct_calls.generator_source` leaves those
  two folders out of the three scans by name (localize_native, dead_ctx_defs, call_reloads); the only names that drop out are the
  eight helpers and `xstart`. RENUT_GENERATOR_NAMES_HOOK=1: as before. tools/tests/generator_names_test.py.
- After a new generation, count the refusals: `grep -h "an app hook may replace" app/generated/hot/n_*.h`, by name. A name that is no
  hook of the port is a mistake of the scan. (The finished text shows no helper calls any more, inline_save_rest.py has put them in
  line; count in the copies' heads or on a raw generation, out/play/closures_raw.py.)
- 2026-12-25, a drawing's shader constants (sub_821368B0 vertex, sub_82136770 pixel, with the device's writers; 1.9 of 178 units of the
  town's samples) as exact natives: app/src/cpu/hot/ac1_hand_constants.h, switch `banjo_hand_constants`. One pass instead of compare,
  copy, and copy again. tools/tests/ac1_constants_native: 3,000,000 random calls on the PC and 80,000 with the console's compiler
  under qemu, 0 different (memory, r3, r4, the marks of changed pages). 2.2 to 2.7 times as fast. Needs a new code generation.
- tools/tests/ac1_audio_natives/arm_host.cpp marks pages now (its stand-in returned to the wrong place once a page was unmarked).
- tools/ac1_query_object.py: with the register helpers out of the hooks the depth pass sub_82136E80 becomes a part of its callers'
  copies, and there the note whose query it is would have been missing (the skipping of hidden objects would have mixed its
  counts up). The tool writes it into every copy now and stops the build when one has not exactly one lookup. Its lines are
  taken out before the copies are made (`--restore`): on a tree processed before, the declaration was lost (the measuring
  build stopped at that) and the two functions were refused as copies. tools/tests/ac1_query_object_test.py.
- 2026-12-25, the second round's generation with that fix, the town's lists and the register setting (renut_config.toml:
  non_volatile_as_local, elide_lr_stores, non_argument_as_local with its keep list): 1,084 copies take in 8,153 functions (888 and
  2,759 before), and calls of a register helper from a copy went from 1,006 places to 1. What is still refused by name are hooks of
  the port; the rest is the size limit of a copy ("its call tree is over N lines", 1,677).
- With saved registers as a function's own locals, tools/ac1_query_object.py did not find its lookup (`r28`, not `ctx.r28` or
  `l_r28`) and stopped the generation at step 80 of 118. It knows the three forms now and wants both registers in the same one
  (tests extended). A generation that stops at a step can be finished from there: ac1/out/resume_gen.sh STEP gives the tree the
  corrected tools' digest first, else post_codegen.py takes the tree for another version's work and puts the plain header back.
- The console's logs say that the guest's memory window, the program's code (68.9 MB) and its data lie on 2 MB blocks
  ("[window blocks]", "[code blocks]"): nothing to gain from larger pages.
- Shadow casters, two more ideas closed on the captured frame: casters that others hide from the sun (12 % at best with occluders of
  0.6 of their size; not exact with boxes), and casters beyond a map's range (the shader measures max(|x|,|y|) in light space, and the
  game leaves out exactly those already).
- 2026-12-25, the second round's code on the PC, checked against the one before (out/play/ab.py: both programs at the same spot of the
  town, 54 people, one held still while the other is measured, three turns each): 41.2 -> 54.9 frames a second, 135.1 -> 93.8 ms of
  processor time a frame (-31 %).
  - Verify run (every call of a copy compared with the original, 421 s of walking): 478,056,363 calls compared, 1,083 of 1,084 copies
    reached. **This port's own natives have to be off for it** (ac1_hand_xmemcpy, ac1_hand_reverb, ac1_hand_resample,
    ac1_hand_visible, banjo_hand_constants = false): they are `inexact` (they leave dead stack words and registers as they were), so
    every copy that contains one differs and is switched off. What is left, none of it the copies' doing: the random numbers' seed at
    [6FFF0004], which all threads draw from (82804698, 822281C0, 82226A28, 822287F0, 821C4058, 826A1C48: another thread takes a
    number between the two runs); the command ring that every device shares here (8215FF38); and f1 after the reverb (828B51E8), which
    nobody reads: a denormal there became -0, because the compiler moved the conversion to double behind the switch of the flush
    mode (seen in the machine code; the switch is no barrier for the compiler, on the PC as on the console: only numbers under
    1.2e-38 can feel it, and no memory differed in any copy).
  - Poison run (what a copy calls dead after its return gets garbage, 421 s of walking): no fault, 49 frames a second.
  - The sound decoder's direct way (audio_xma_direct_decode: into its own planes, nothing allocated a frame): 53,760 frames compared
    with a second decoder on the old way, 0 differ.
- Prefetch rules (app/src/cpu/hot/prefetch_ahead.txt) and stores that find their value in place (silent_stores.txt, 37) from
  recordings of the town's threads: 32 rules take 4.3 % of the modelled cycles away, 4.1 % on a recording the search never saw. The
  search's pruning takes all the cheap cuts at once now (minutes instead of an hour): ac1/out/play/prefetch_tune_ac1.py.
- Ryujinx hands no failed read to the game's exception handler, and rules of the forms array, list, via read through a guess. CMake
  RENUT_PREFETCH_PEEK=OFF builds the same branches without those reads: for training and checks in the emulator only.
- 2026-12-25, the final generation of this round (30 prefetch rules, 37 silent stores; made in a copy, E:/ac1gen, and brought in by
  out/final_gen.sh), checked on the PC with the late forms' check built in:
  - Verify run, 421 s of walking: 405 million calls compared, 1,083 of 1,084 copies reached and on. The 29,041 differences all belong
    to the functions named above: the random numbers' seed (822281C0, 82226A28, 822287F0, 82804698, 826A1C48, and 821C4058, which has
    the same formula inlined and scatters particles), the shared ring (8215FF38), the reverb's left-over f1 (828B51E8).
  - Late forms (RENUT_LATE_FORMS_CHECK=ON): 2,339 million addresses and 711 million lanes and words compared, 0 differences.
  - Poison walk, 300 s: no fault, 963 copies reached and on.
  - The sound of round 2's code with every copy and native on, no guard: no comb at 187.5 Hz (out/play/snd_r2.wav, comb.py).
- The crowd by the frame rate (ac1_crowd_auto, off; ac1_crowd_auto_min, ac1_crowd_auto_fps): every four seconds the crowd's size goes a
  step down when more than one frame in twenty does not fit, up when there is room, between the two sizes. People only leave while nobody looks at
  them, and some places keep theirs whatever the size (39 at the start of Masyaf): after 12 s without one less it goes on.
- 2026-12-26, what makes 30 frames a second *even* (the console's frame pacing lines of test E2: the 90th percentile 17 % above the
  mean, the 99th 35 %; every 10 s one frame of twice the length):
  - The frame of twice the length is the renderer's own 10 s report, made on the game's thread: 60 ms (up to 198). A player's settings
    have no report now (prototype_report_seconds = 0 in ac1_switch_defaults.toml; the log was off there, the report was not);
    renut_report_pacing_only can be switched during a run, so a test's walk logs the pacing lines alone.
  - banjo_display_sync (the limiter's releases on the display's refreshes) is off in this port: Kane & Lynch's file, from which ours
    came, had left Katamari's keys out until measured here. The next console test has it on. street12_present_two_refreshes and
    street12_present_after_submit (each image kept for a fixed refresh) can be switched during a run and are compared in turns.
- 2026-12-26, a drawing fault found and fixed: for one frame a plant stood at the player's waist, long dark splinters ran across the
  picture, a shadow fell from nothing. On the PC, standing still in town, in 51 of 2,142 pictures (2.4 %), more often on the move; in
  every generation of the code since the first, so not from this round. The game has the GPU load its bones into the vertex constants
  120-247; our hook copied them into the device at the call (d3d/hooks/state.cpp). Two causes (app/src/ac1_bones.cpp):
  - The game keeps its own notes of the constants it set and passes on only what differs from them. The bones we copied were not in the
    notes: the matrices of the same plants as at the last time were not passed on, and the plants were drawn with the bones of whoever came in
    between. The bones go into the notes too now (ac1_bones_note).
  - Several threads record a frame, and an object's bones are written by the first that needs them; the others name the same place
    at once, right for a GPU that reads later, but here the copy came too early 200 to 400 times a minute. It waits now until they are
    written, 20 to 80 us (ac1_bones_wait; a "[bones]" line a minute).
  - Ruled out on the way, each by a run: the machine copies and natives, the guard, the fast draw path, the hidden-object test (off on
    the PC), the time the renderer reads vertex data at (0 of 801,866 ranges changed after the read), a wrong matrix in c0-c3.
  - Tools left in (PC only): app/src/ac1_late_writes.cpp (ac1_diag_late_writes, ac1_diag_kick_wait_ms, ac1_diag_place).
- 2026-12-26, where the graphics chip's time goes, read again from test D's captured frame (38.1 ms at 720 lines; `gpuspans.py`,
  `gpuorder.py` over frame_diag.log's section 6). The main pass's opaque part takes 17.6 ms:
  - The ground is its first draw: 0.64 Mpx, 69 % of the picture, 4.2 ms. Its pixel shader (1D25FECD836F11D4) is 188 operations in the
    variant the game uses, so the 11 texture reads, most at the game's own 4:1 anisotropic filtering, are the cost (7.7 ns a pixel), not
    the translation. About a fifth of those pixels are painted over later: drawn last among the opaque ones (test GREATER instead of
    GEQUAL, so that ties stay as they are) it would save about 0.9 ms, the same picture.
  - Solid surfaces: 438 marks, 7.0 ms, 0.56 Mpx: no overdraw, geometry. Cut-out foliage: 6.4 ms, 2.5 Mpx, overdraw by nature.
  - The depth pass of the hidden-object test (382 draws with depth, 446 boxes) is no use as the main pass's depth: it holds objects the
    main pass leaves out (hidden at the last answer), so their pixels would stay empty.
  - The four shadow maps are drawn into one 1024x1024 surface and copied into a 4096x1024 texture, 0.5 ms each. Drawn straight into the
    texture they would save that (the copy rounds the depth to 24-bit float; the picture is the same only if that is kept).
  None of these is done: at 576 lines, with the far shadow maps in turns, the graphics chip should need 24 to 28 ms. The next console test decides.
- 2026-12-26, Switch build 76317398 (test K; everything up to 5e93833e, profile from the emulator's training, LTO): 8,153 functions in copies, both causes of the
  drawing fault fixed. fixed_ctx_check 0 / 0.
  - tools/pgo_profile_check.py said "render/draw.cpp: 965 changed since, LOST": wrong. It counted functions that only stand at other lines (GCC warns and uses
    their counts) and missed those whose control flow changed ("the control flow of function"). Three numbers now; really without counts: the two functions
    changed on purpose in d3d/hooks/state.cpp.
  - In the emulator, 700 s (`emu19.sh`: the console test's schedule, walking, the menu, the sound to a file): no error, every step of the
    dynamic resolution (540 to 720 lines and back) with a right picture, the menu opens, changes, saves, no comb in the sound (0.5 dB on average).
  - The console's test E2 read again for evenness (`out/play/slowframes.py`): of the frames over 100 ms nearly all stand at the 10 s report
    (off in a player's settings now), and the one of 1.65 s was the diagnostic's own frame capture (deadpool_frame_diag_at_s = 200), not the game.
  - The next console test (`console_test1/ac1_run5.toml`): 576 lines, half the crowd; then the whole crowd, the same at 720 lines, then with nothing done in
    turns; then a walk at a 30 cap with the crowd by the frame rate, the images' fixed display slot and the dynamic resolution (540 to 720) in turns.
- 2026-12-26, console test K (NRO 76317398, `console_test1/ac1_run5.toml`, 576 lines handheld, normal clocks; data in `console_test1/run5`, tables by
  `out/play/phases.py`, `walkwin.py`, `threads_by_phase.py`, `hostshare.py`). The game settings changed by themselves, the player stood still, then walked:

  | town s | what | fps | frame time half / 95 % | CPU ms a frame | render thread | GPU |
  |---|---|---|---|---|---|---|
  | (test E2) | 105 people, 720 lines | 17.45 | 57 / - | 195 | 27.5 | 38 |
  | 275-305 | 103 people, nothing in turns | 24.24 | 40.9 / 45.5 | 141 | 28.3 | 31.5 |
  | 136-235 | 103 people, far shadows and hidden test every 3rd frame, jobs of 4 | 27.4 | 36.1 / 41 | 124 | 21.6 | 27.2 |
  | 240-270 | the same, dynamic resolution (up to 720 lines) | 27.26 | 36.4 / 40.5 | 126 | 21.8 | 33.8 |
  | 60-136 | 54 people | 34.1 to 34.8 | 28.8 / 33 | 97 | 19.8 | 25.8 |
  | 305-570 | walking, cap 30, crowd by the frame rate (41 to 81 people) | 29.7 to 29.9 | 33.3 / 36 to 38 | 83 to 87 | 13 to 15 | 23 to 26 |
  | 570-750 | the same with the dynamic resolution, more people (47 to 101) | 29.0 to 29.3 | 33.5 / 40 to 41 | 100 | 16.4 | 28.7 |

  - The second round's code gave on the console what it gave on the PC: the same picture and crowd went from 195 to 141 ms (-28 %, and 576 lines).
    All cores stand at 340 % whenever the frame rate is not capped: at the test spot the CPU is the limit, about 113 ms a frame are there at 30 fps.
    The whole crowd needs 11 ms (10 %) less for that, and some margin.
  - Evenness of the walk: 8.3 % of the frames over 40 ms, 0.55 % over 50. An image stayed two refreshes in 81 to 88 % of the cases, three in 7.5 to
    12.6 %. `street12_present_two_refreshes` did not help (10.0 and 12.6 % against 7.5 and 8.1). The dynamic resolution with a budget of 31.5 ms makes it
    less even (99th percentile 52 ms against 43).
  - 136 frames over 45 ms in 460 s of walking in which the game's own thread took that long. A third of them stand at our own log lines (34 at the 10 s
    pacing lines, 12 at the 15 s file lines, 6 at the memory lines): a player's settings write none. The next test should log less.
  - 1,900 pipelines were built at their first draw in the walk (4.5 s in all, 39 ms a second at worst), 169 shader variants compiled in the background, nearly
    all in the first minute: first visits, to be covered by the lists of the release.
  - No error, no crash; the bones waited at most 12 ms.
  - The player's word on the walk (even? sound? anything wrong, late, too empty or too soft?): "All fine".
- 2026-12-26, day: the next version, for more room with the full crowd and fewer late frames (goal: 30 fps in the town at normal clocks).
  - Where the time goes (run 5, 54 people): about half of the game's own code time is waiting at loads; 3.2 to 3.7 ms a frame of the
    game threads are changes of the flush mode (docs/ac1-any-mode.md); the slow frames are physics.
  - Written by hand, each against the game's own code with 0 differences on the PC and, with the console's compiler, under qemu:
    the capsule and mesh tests, the animation tracks, the sampler states, the state reset, the bones of skinned meshes.
  - Recorder and render thread: only what changed is compared, stored and made again.
  - The hidden-object queries are answered at once from a table without locks (`ac1_query_direct`).
  - 36 functions no longer switch the flush mode: 122 switches gone from their code, no other function changed.
  - The game reads the clock itself; the timer that copied it 1,000 times a second now runs 20 times.
  - Pacing: a late frame's delay is made up in the next ones (`ac1_limiter_keep_time`).
  - Not yet run on the console: no speed is known.
- 2026-12-26, 13:45: third round generated and built for the PC (1,084 copies, 7,993 functions; 9 natives with hooks of their own, 66 prefetch rules). Checks, each
  a 210 s walk through the town:
  - every copy against the game's code: 324 M calls, differences only in the functions known for it (docs above; fewer than in round 2).
  - registers a copy leaves dead overwritten: one new line, sub_82386B78, f0. Looked at: f0 is loaded again after the inner call or not read at all; the
    overwriting itself made the difference. On the keep list of that check from now on.
  - everything on, 108 people, the marks checked at every op (`banjo_renut_tags_check` 1) with the narrowed tags of this game: 556,828 whole checks, 0
    changes without a mark; no error.
  - same spot, 54 people, the PC program of test K's sources against this one, in turns: 92.4 against 74.9 ms of processor time a frame (-18.9 %), 53.95 against
    56.13 fps.
- 2026-12-26, 15:14: the third round's training build and run (`train20.sh`: instrumented NRO, 960 s in the emulator, the town with 54, then 103 people): no crash, no
  error; 620 profile files, new ones for the bones and the sampler states.
- 2026-12-26, 16:19: the third round's Switch builds with that profile (PGO + LTO): f72bfccf for the emulator (`RENUT_PREFETCH_PEEK` off), f6abb3c0 for the console (on;
  test L). No function without its counts, fixed_ctx_check 0 / 0, 12,011 `prfm`.
  - The first try stopped itself at 705 MB of free memory: ten of the big generated files at once. `JOBS=5` keeps 8.6 GB free and takes about as long.
  - In the emulator, 700 s (`emu21.sh`: the next console test's steps in short, a walk, the menu, the sound to a file): no crash, no new error, pictures right, the menu opens,
    changes and saves, no comb in the sound (0.6 dB on average, test K's 0.6).
  - `ac1_query_direct = 2`: 2.3 million questions answered both ways, 5 with other samples, 2 of these with the old way's words 0 and 3 or its fence different. It
    fits a pair of the GPU's that comes in between the two (the old way writes the blocks, adds them up and copies the sum, and another thread may ask the same query meanwhile); not
    proven. The number comes from the same function both ways.
  - `banjo_renut_fast_draw_verify` does nothing on the PC (0 fast draws there), so f72bfccf ran with it in the emulator (`emu22.sh`, `emu23.sh`: 480 and 600 s, 54 and 103 people, a walk):
    the kept viewports, bools, loop constants and spec answers (`ac1_render_keeps`) made again at every fast draw, 0 differences. 64 lines "the kept pipeline differs from the one
    made", all with the same key: the generic pipeline a draw takes while a worker builds its specialised one. They come in bursts in the seconds in which many are built, with
    `banjo_deko3d_async_variants` off too. The line stops after 32, so whole keys were compared for the first three minutes in the town only. To do with the next change of draw.cpp:
    a limit of their own for differing keys.
  - The emulator's sound file was all zeros in these two runs, while the game's own counters (rex_profile.log, "maximum peak") show normal sound: the emulator's side. Look
    at the counters first.
- 2026-12-26, 17:41 to 17:58: console test 6 (NRO f6abb3c0 = test L, `console_test1/ac1_run6.toml`, 576 lines handheld, normal clocks; data in `console_test1/run6`). No crash, no new error.

  | town s | what | fps (test K) | frame time half / 95 % | CPU ms a frame (test K) | render thread | GPU |
  |---|---|---|---|---|---|---|
  | 60-136 | 54 people | 39.7 (34.1 to 34.8) | 25.1 / 28 | 83 (97) | 17.6 | 25.2 |
  | 165-190, 220-244 | 104 to 106 people | 31.2, 31.7 (27.4) | 32 / 35 | 108 (124) | 19.4 | 27 |
  | 193-217, 247-271 | the same, `ac1_record_lean`, `ac1_render_keeps`, `ac1_bones_native`, `ac1_query_direct` off | 31.3, 30.7 | 32.3 / 36 | 110 to 112 | 21 | 26.7 |
  | 275-950 | walking, cap 30, crowd by the frame rate (41 to 102 people; the size rose to 93 %, to 100 % after it) | 29.9 to 30.0 | 33.3 / 36 to 38 | 76 to 81 | 12 to 13 | 24 to 26 |

  - The whole crowd now stands above 30 without anything left out but the far shadows and the hidden test in turns. Those four switches give 2 to 4 ms of it; the rest
    comes from the generated code, the natives, the number modes, the prefetch rules, the settings of ac1_run6.toml.
  - Late frames, the same part of both walks (town 290 to 560 s): over 40 ms 3.5 % (test K 5.5), over 50 ms 0.27 % (0.36). All of this walk, 720 s: 4.4 % and 0.23 %.
  - Four frames of 87 to 130 ms in the walk. Two of them (87 and 124 ms) fell into the recorded part; the 124 ms one is loading: the task threads wait, "Loading" unpacks (sub_829D5FF8, 13 of 18 running samples of all late frames),
    "Gear::AsynchDev" reads the card (`out/play/hitchsym.py`, `hitchload.py`).
  - Images ready 1 / 2 / 3 refreshes after the one before: 8.3 / 83.1 / 8.5 %. With `ac1_display_note_at_queue` (c558d5b4) the count is right for the first time ("present -> display"
    28 to 35 ms, longer than the GPU's time; before, never over 16.7), so test K's 6.4 / 82.8 / 10.7 cannot be compared. One image in six is not held for two refreshes: the
    time of its own work crosses a refresh. Next: let the display hold each image two refreshes at the 30 cap (swap interval 2), in turns with 1.
- 2026-12-26, evening: round 4, for the loading hitches and the picture's timing. The user's word on console test 6's walk: "All fine".
  - **The unpacker by hand** (`ac1_hand_lzx`, 829D85E0 and 829D8D50, the two loops of XMemDecompress's LZX): 64 bits of the stream at a time, whole matches copied. `tools/tests/ac1_lzx_native` runs the
    game's own XMemDecompress on pieces of the archives and compares both at every call: Data360_Masyaf 6,000 pieces whole and 6,000 damaged (190 MB), 90 seeds of two small archives
    (some 230,000 calls), and the console compiler's code under qemu-aarch64: 0 different. 1.75 to 2.2 times as fast on the PC; the console's speed is not measured yet. Three faults were found on
    the way and mended: a broken tree walked past the bits that count; an aligned offset takes up to 21 bits, not 17; code lengths over 16 (damaged data only) go to the game's own loop.
  - **Even images** (`ac1_even_images`, off): at a cap of 30 each image stays for two refreshes at least (swap interval 2); after a late one the next goes with 1, so the wait does not grow.
    The rule is `image_hold_rule.h`; in its test a town-like series of frames goes from 27 % uneven images to 0.01 %, for 14 ms more from the pad to the picture. Not run on the console yet.
  - **Two small exact ones**: of the glow's nine read-backs a frame only the last of each address is written (`ac1_readback_last_only`, render thread, estimated 0.35 to 0.55 ms); below 720 lines the HUD's depth is
    cleared to the value the scene's was just cleared to and not drawn from it (`ac1_ui_depth_clear`, GPU, 0.55 to 0.70 ms measured for the draw).
  - **The settings of tests 5 and 6 are the console's own now** (`app/ac1_switch_defaults.toml`): the exact ones (display sync, no warm helper, narrowed marks, joined clears) and the ones that change the picture
    (the crowd by the frame rate, 576 lines handheld, far shadows and the hidden test every third frame). The cap stays "60" until the user decides.
  - Left out: gpu-1 (0.3 ms at 576 lines for a delicate proof), rec-7 (0.05 to 0.2 ms; a fault in its memory order could not be seen on the PC).
  - PC checks of the fourth generation (`out/play/checks4.sh`): 177.9 million calls of 1,057 copies compared with the original code, one difference, harmless (0x82182AA0's v0: the last 16 bytes its memory copy
    0x82130C60 loaded, of which those past the end are another's; none of its five callers reads v0); registers left dead overwritten: nothing; everything on with 102 people and every mark checked: nothing.
  - Of the glow's nine read-backs a frame three are written now. `ac1_ui_depth_clear` does nothing on the PC (no picture below 720 lines there): to be seen in the emulator.
  - Trained again in the emulator (`out/emu26.sh`, 960 s, 54 and 102 people; profile `train_emu26`), final build 6e6ba4c9 for the emulator: no function without its counts, fixed_ctx_check 0 / 0. Its check
    (`out/emu25.sh`, 650 s at 576 lines, whole crowd, cap 30): no crash, no gap in the sound, `ac1_even_images` on and off (29.5 and 29.0 fps there), the fast draws' check without a differing key (its own
    count now), `ac1_ui_depth_clear` at work in every frame with a HUD, the HUD's pictures the same with it and without.
- 2026-12-27, 02:19 to 02:37: console test 7 (NRO e127f0d5 = test M, `console_test1/ac1_run7.toml`, 576 lines handheld, normal clocks; data in `console_test1/run7`). No crash, no new
  warning or error, no gap in the sound.

  | town s | what | fps (test 6) | frame time half / 95 % | CPU ms a frame (test 6) | render thread | GPU |
  |---|---|---|---|---|---|---|
  | 60-90 | 54 people | 40.2 (39.7) | 24.8 / 27.4 | 84 (83) | 17.2 (17.6) | 24.9 (25.2) |
  | 120-150 | 105 people | 33.4 (31.2, 31.7) | 29.9 / 33.3 | 106 (108 to 111) | 18.7 (19.4 to 19.7) | 26.4 (27) |
  | 160-1005 | walking, cap 30, crowd by the frame rate (41 to 100 %, 83 people on average, up to 136) | 29.87 (29.98, another way, 71 people) | 33.3 / 35 to 40 | 66 to 86 | 6 to 21 | 13 to 33 |

  - **Even images** (`ac1_even_images`, two minutes on, two off, seven times): images on the screen for 1 / 2 / 3 / 4+ refreshes: 0.5 / 98.1 / 1.2 / 0.2 % with it, 7.7 / 84.0 / 8.1 / 0.2 % without
    (12,537 and 8,971 images). From the pad to the picture 61 against 53 ms. No image was lost. The one worse phase (94.5 %) is the way into a new district. Script: `out/play/images7.py`.
  - Late frames in the walk: over 40 ms 4.6 %, over 50 ms 0.43 % (test 6: 4.2, 0.23), 16 over 84 ms (test 6: 4). The user went into new districts: 114 MB read in one span of 15 s (most in test 6: 74).
    What the long ones are (`out/play/hitchlog.py`): the autosave (62 to 100 ms each time, three times), shader variants built while playing (54 of them, up to half a core for ten seconds, one
    draw waited 108 ms; the console's own first visit, a release brings them along), and loading: 160, 108, 86, 106 and 92 ms in two seconds at town 696 to 699 s, singles of 60 to 110 ms elsewhere.
  - Windows of ten seconds under 29 fps: three of 85 (28.7, 27.3, 26.7), all three loading.
  - "Main XThread" sleeps for the whole session: the game's main loop is a task and runs on the TaskThreads. What it waits for in a loading hitch is therefore not known yet (test 6's
    reading "the main thread waits for Loading" came from that thread). `sample=240` in the schedule means 240 s of sampling, so the walk after town 390 s has no samples.
  - The unpacker by hand: too few samples to say (the Loading thread took 17.1 ms of processor for each MB read, 18.9 in test 6, 16.1 in test 5; other ways, other data).
- 2026-12-27, the user's word on console test 7: "Yes, smoother" (the parts of the walk with even images). So the Switch's defaults are now a cap of 30 and `ac1_even_images` (89f8c5d7); the PC keeps 60.
- 2026-12-27, 03:00 on: the loading stutters and the autosave's.
  - **What a loading stutter waits for** (PC: `out/play/hitchsamp.cpp`, all game threads' stacks 500 times a second from outside; then a census of the game's own locks, `ac1_lock_census_us` in the
    SDK's RtlEnterCriticalSection, PC only). The graphics memory's lock ([[82CB7DDC]]): the Loading thread takes it in 827D2E48 (a texture brought in), allocates the block and keeps the lock while
    829E42A0 unpacks the texture into it, up to 9.9 ms on the PC (a console core needs about ten times that). The end of every frame (827D1250, which moves one block of that memory to close gaps) and the
    frame's own loading task (821747C8 > 8213FCF8 …) wait for it: 40 to 100 ms on the console.
  - **Mended** (`app/src/ac1_textures.cpp`, `ac1_unpack_unlocked`): the lock is let go for the unpacking. Why that is safe: 827D2E48 keeps only the block's address and its own header over that call and reads the
    allocator again after it; nothing frees the block, for the texture is not known to anyone yet; only the block mover 821489B8 (called from the frame's end alone, its result unused) could move it, and it does nothing
    while an unpacking runs (after 120 frames in a row it gets its turn: the lock then stays with the unpacking as before). The unpacker (82 functions below 829E42A0, `out/play/static_writes.py`, `sw2.py`) writes no
    static memory, so two at once are fine. After each unpacking the block's address is compared: an error line if it changed.
  - PC trial along the walk of test 6 (`out/play/route3.sh`): holds of that lock over 0.3 ms by loading 196 (longest 9.86 ms) before, 7 (1.27 ms) now; waits for it over 0.3 ms: 17 lines (longest 6.1 ms) before, none now. 847
    textures unpacked without it, 28 of some 6,000 frame ends moved no block, no block moved under an unpacking.
  - **The autosave**: the game writes it with overlapped calls, a step a frame (8289CEE8: create, file, write, flush, close). Our XamContentCreate did all its card work in the call since Kane & Lynch's fix
    (`xam_content_create_outputs_now`): the old save set aside, the new folder, its mount, the header, 50 to 75 ms of one frame on the console; XamContentClose 15 to 27 ms of a later one. The game passes no
    output pointers, the reason for that fix, so both go to the kernel's dispatch thread now (`xam_content_async`); the 300 KB write goes to the background reader's thread (`nt_write_async_min_kb`), and the new file is not looked
    for on the card first (`content_new_folder_known`). Times of every step in the log's [save] lines.
  - A correction of an earlier note: `kernel_deferred_overlapped_delay_ms` is 0 in this SDK, so the 130 to 200 ms between a save's create and close are frames of the game, not a wait of ours.
  - `ac1_stutter_ms` (`app/src/ac1_stutter.cpp`, reader `tools/stutter.py`): on the console, all game threads' stacks every 4 ms for the late frames only, to `logs/ac1_stutters.bin`.
- 2026-12-27, 03:40 to 03:50, the autosave's change on the PC (`sav1`, `route3.sh`, the autosave 25 s after the start inside the recording): create in 3.0 ms on the dispatch thread, the file made in 0.4 ms by the
  game, 307,200 bytes written in 0.3 ms by the background thread 0.8 ms after the call, closed in 0.1 ms, the content closed in 1.2 ms on the dispatch thread; one step a frame as before. No late frame there. The file is the same
  as the save it was started from, byte for byte (nothing had changed in the game yet). Self-checks 0 differences.
  - The two longest frames left in that recording are the town's first ones (62 ms: the task 82175E40 as the loading screen ends; 66 ms: the renderer makes the first textures).
- 2026-12-27, the game menu: "Distant shadows: Every frame" was not kept at the next start on the Switch: a row left out of the player's file when it had the menu's default, while the Switch's built-in value was another one
  (every third). Both of the game's rows always go into the file now. "Crowd size" has a new first choice, "Automatic" (`ac1_crowd_size = 0`, the Switch's default; as `ac1_crowd_auto` with 100), in the menu's twelve languages, and
  the menu's font takes the letters of these rows (Korean and traditional Chinese lacked some).
- 2026-12-27: README.md is the port's own now (it was the base's), `docs/ac1-near-exact.md` lists the accepted changes of the picture.
- 2026-12-27, 03:39 to 04:10: code generation, round 5 (the hooks on 829E42A0 and 821489B8 reached by every call site; 1,062 bulk copies as before, 821489B8 itself off the list since it is a hook now). 43 of 2,553 files changed.
  - **A generation can lose the PGO profile without a word.** `localize_native.py` spreads the bulk copies over 12 files by size, the largest first; with one function off the list 945 of the other 1,062 landed in another file, and GCC
    keeps the counts of a training run by object file. `tools/keep_bulk_shards.py OLD NEW` puts every copy back into the file it was in (new ones into the smallest); run after a generation, before the build.
  - The Switch build for the emulator has a folder of its own now (`E:/ac1pgo/use2e`, `RENUT_PREFETCH_PEEK` off), so that the two builds do not compile everything in turns.
  - PC checks of round 5 (04:18 to 04:35, `checks4.sh`): every copy against the original code 266.6 M calls, dead registers overwritten, everything on with 103 people: 0 differences in all three; the five functions on the keep list (another
    thread changes a value in between) at the rates of the earlier runs (c3ver, r3ver). 352 hooked addresses, none bypassed by a direct call; no function pointer without a function. In all three runs the autosave went through in the background.
  - Console run 7 once more: the Loading thread takes 0.1 % of a core in the median ten seconds, 3.5 % at most in nine of ten, 52 % in the worst: it holds a frame up by its lock, not by the processor time it takes. No yields or priorities for it.
  - `gen5` (`route3.sh`, the lock census at 0.3 ms, a Switch build running beside it): the texture memory's lock waited for once, 0.32 ms, in the whole run; 899 textures unpacked without it.
    Its one long frame in the walk (148 ms, the task 82175E40) is a restart at the checkpoint: the player was killed, the camera jumps back to the start (as the 130 to 160 ms of console run 7 at town 696 s).
  - Switch build for the emulator (04:32 to 04:53, `use2e`, NRO 993da941) with round 4's profile (`train_emu26`): of the twelve bulk files' functions 15 lost their counts, nine of them copies of the C library's memset (829BF480), four of loading
    (829DB478, 829D92B0, 829D97F0, 827D2E48), two static initialisers; renderer 0. No new training needed (`out/play/profnames.py BUILD SOURCE...` names them, 40 s for four files).
  - Emulator, 05:08 (`emu28.sh`, 650 s, the town save, NRO 993da941): no crash, no new error; the autosave written in the background (14 ms after the call, the old save set aside until then); 812 textures unpacked without the lock,
    162 ends of a frame moved no block meanwhile, none was moved under a texture being unpacked; the stutter recorder writes its file (a round 0.35 to 0.55 ms in the emulator, on the system core); sound as before.
    The game menu's two new choices are written as chosen (`ac1_crowd_size = 100`, `ac1_far_shadows_every = 1`) and act at once; "Automatic" and the help texts fit, seen in English and Korean (pictures of the window: `emu29.sh`).
  - The game menu keeps its Chinese texts though the game has none (its data: English, Japanese, German, French, Spanish, Italian, Korean), as transformers-nx does since mzy1996's pull request #1 there. Seen missing in the emulator's picture in
    Traditional Chinese: the language's name in Chinese, every text in English.
- 2026-12-27, 05:15 to 05:40: the console's build of round 5 (`use2`, NRO 7e27a951, 81,235,483 bytes): fixed registers checked, the renderer's profile complete.
- 2026-12-27, 05:30: **every town test so far was in Masyaf** (the archives in the logs), not in Damascus as the notes said (corrected). So the big cities were
  measured on the PC: a save that starts there, the player put at the developers' named points, one turn of the camera at each ("The cities, the save and the
  archives" in ac1-notes.md). All three start, load and look right; the way through a gate into the Kingdom works too. Draws a frame with 108 people, 720 lines, everything drawn every
  frame (Masyaf's test spot: 4,205 to 4,278): Damascus 1,530 to 3,730; Acre 2,860 to 3,890; Jerusalem 2,910 to 4,730.
- 2026-12-27, 06:28 on: every copy against the original code while playing in the big cities (`out/play/cityone.sh`). Jerusalem 276 M calls, Damascus 286 M: two functions
  differed, neither a fault of its copy. 82290460 (a passer-by's way on at a junction; in all three cities, both ways round) draws from the game's one random number
  ([82CB83B8] + 4, in 82290678 and 8228FEE8), which other threads draw from between the two passes. 82719920 returns nothing: what differed is what 82B69270 (integer to
  double) leaves in r3, and its one caller, 827198B0, does not read it. Both are on the check's keep list now.
  Acre 416 M calls: 82290460 alone again. The registers a copy leaves dead overwritten (Jerusalem, Damascus) and everything on as on the console with every mark checked
  (Jerusalem, 108 people): 0 differences. No crash in the six runs, eight places each, five minutes of walking, climbing and fighting.
- 2026-12-27, 07:00 to 14:40: **flat black ground (33,33,33) beside the well in Jerusalem (48.8, 72.1), in Ryujinx only: Ryujinx's fault, not the port's.** The PC draws it right.
  One draw makes it: 64 indices, vs 7B2620A7E9BDE6EB, ps 515A6CCC2DC7B073, opaque, alpha to coverage (drawn as an alpha test at 0.5). Its vertices, fetches, constants and textures are the PC's (hashes equal), its compiled
  variants in the cache equal a fresh compile. The alpha level makes no difference (0.5 to 1.5). The piece is draw 1075, the ground 1418 and 1419: it paints nothing but its depth is written, so the ground behind it fails the depth test.
  Why: the see-through draws with the same shader write no depth, so their variant asks for early depth tests (constant 909). The two variants are the same code to the last byte (487FED90F56BC8FB, C6EE979057A973F6: one byte of the DKSH differs,
  the early flag); Ryujinx takes one for the other. With `banjo_deko3d_early_z = false` the black is gone (about 17,000 flat points in the picture's part, 13 to 94 without). libdeko3d sends the flag at every bind of a pixel shader, so the console should not have
  it (read in its code; not yet seen on the console). **Emulator tests of pictures: `banjo_deko3d_early_z = false`**; the default stays on. The diagnostics used are not in the tree (`out/play/diag_black_ground.patch`), but for one line: `banjo_renut_diag_skip_shaders` now
  also leaves out the fast path's draws.
- 2026-12-27, 14:34 to 14:44: Damascus in the emulator, 610 s, eight places: no crash, no new error, the pictures right. With that all three big cities have run there.
- 2026-12-27, 14:47 to 14:59: how much the PGO training in Masyaf missed of the big cities (`out/play/profcity.sh`, the PC's profile against the training's counts): Jerusalem 0.73 % of all samples in functions
  that never ran in it and 0.16 % in ones with fewer than 500 passes; Damascus 0.76 and 0.16 %; the largest single one 0.11 %. No new training for it.
- 2026-12-27, 15:02 to 15:19: the console's build for test 8 (`use2` from 359ed44a, NRO 7572d8cd, 81,251,867 bytes; knows `go` and `turn`): fixed registers checked; the renderer's profile complete but for FastDrawLocked's
  settings lambda, which runs once.
- 2026-12-27, 16:00 to 16:18: test 8 on the console by the user (NRO 7572d8cd, Jerusalem, stock clocks, handheld 576 lines). Full crowd without a cap: 33.4 to 44.0 fps in all twelve parts. The player's settings (30 cap, even
  images, automatic crowd): 30.00 standing and turning in all six places, 29.56 to 29.86 in the seconds of a jump across the city, the walk by hand of six minutes 29.7 with 97 % of the images on screen for exactly two refreshes;
  longest frame of the walk 87 ms. 76 frames took over 45 ms of work; in most of them the Loading thread had 30 to 60 ms of a core. No error in the log.
- The user's two faults of the picture in that test:
  1. "shadow-like above Altair" in the white loading scene: his own outline, 384 lines up. The game draws in two tiles and loads c96-c99 once a tile (sub_828288D8 through sub_8214F328); c96 = the tile's corner, which six
     soft-sprite pixel shaders add to the pixel position to look the scene's depth up. Renut draws both tiles in one go and the last tile's (0, 384) stayed. Now the first tile's (`ac1_first_tile_constants`). Seen on the PC with it
     off and on: the outline is gone, the whole of his shadow is there, and the mist on the towns' ground, which was missing, shows.
  2. "a lamp that see through wall": not the same cause (first told to the user as one). A glow (sub_827C1F18; the sun's: sub_827BB930 / sub_827BBC70) draws a small square twice in occlusion queries, without and with the depth
     test, and then its light with no depth test, as bright as the second count over the first. Every answer was 1000 (the "glare's queries stay at 1000" of 2026-12-23). Now real counts, kept by the glow's own place
     for the query (`ac1_real_glow_tests`; hooks of sub_827D4520 and sub_827D45A8, whose 15 direct calls in the generated code were turned to the hooks by hand; code generation does it from now on). deko3d only: the PC
     build has no sample counts and keeps the glows as they were.
- 2026-12-27, 17:08 to 17:14: both in the emulator (`out/emu_glow.toml`, Jerusalem, 350 s): no crash, the ghost gone, lamps in plain view with their glow. NOT a proof of the lamps' fix: no false glow with `ac1_real_glow_tests`
  off either, probably because a lamp that is wholly hidden is left out with its glow (renut_occlusion_real; the PC, without counts, draws all 18 at the well). An old run (black_f) shows them just after a jump of the camera.
  `ac1_diag_nothing_hidden` makes every object visible for that test (`out/emu_glow2.toml`); it waits for memory (5.6 GB free of the 12 the emulator needs).
- 2026-12-27, 18:00: the console's build with both (`use2`, NRO testP 9feac9cc, 81,255,963 bytes); fixed registers checked; not on the console yet.
- 2026-12-27, 18:31 to 18:37: the lamps' fix PROVEN in the emulator (`out/emu_glow2.toml`, nothing hidden, Jerusalem): with `ac1_real_glow_tests` off (12 to 20 s and 40 to 48 s of the town) false glows stand on the wall
  right of the well (captures 256 to 260) and over the door by the stairs (282 to 288); with it on they are gone in the next capture (262, 291) and in all the others; lamps in plain view glow throughout. About half of the counts are 0. No crash.
- 2026-12-27, 18:42: the PC version with the glows' hooks builds and runs in Jerusalem (28 s, two places): 0 differences in the checks, no crash. Settings for console test 9: `ac1/out/console_test1/ac1_run9.toml` (free walk).
- 2026-12-27, 19:50 to 20:05: **console test 9** (testP 9feac9cc, player's settings, free walk, stock clocks): the user: "Both look right" (no lamp through a wall, no ghost above Altair). Jerusalem 29.5 to 29.8 fps in windows of 2 minutes;
  the Kingdom, entered at 540 s, 24 to 28 fps for 70 s, then near 30 (render thread 23 ms, GPU 25 ms, the frame 39 ms); no errors. New: the heap's room fell under 256 MB at 706 s: 37,101 unused prebuilt pipelines given back in one
  frame (347 ms), the spare image chunk made and given back 150 times in 80 s, 31 stutters a minute (7 to 16 before). Mended in the sources (a few pipelines a frame, from 448 MB on; the spare only with 64 MB over the limit), being tested.
- 2026-12-27, 20:30 to 23:17: the memory fix (`ac1_spare_chunk_settled`, `ac1_prebuild_release_room_mb = 448`, 64 pipelines a frame). Emulator, Jerusalem, two runs of 325 s (`out/emu_mem.toml`, `out/emu_mem2.toml`): no crash, no new
  error, the pipelines given back in portions. NOT proven there: the spare chunk's loop itself. With the limit held 8 MB under the room, the old rule made one chunk and gave it back once in 25 s, the new one made none. That
  the new rule cannot go in turns follows from its condition (made only with 64 MB over the limit, takes 32), but whether the stutters after 12 minutes are gone only the console can show, in a walk of more than 15 minutes.
  The console's build with it: testR 64beaef0 (`use2`); fixed registers checked.
- 2026-12-27, 23:00 to 23:55: why the Kingdom ran at 24 to 28 fps in test 9: the graphics chip, 28 to 34 ms a frame, 20 to 26 of them the main pass (5 to 6 M pixels shaded at 4.0 to 4.6 ns each; Jerusalem 3 M at about 3 ns, 17 ms in all). Some 50 run-time
  shader variants were compiled in the first 40 s there, but the cost of a pixel stayed high after the last one: not shown to be the cause. Which shaders cost it is not known yet: `ac1_frame_diag` (74ca9ffc) captures a frame in detail from
  the schedule, any number a run. Console build testS ff576b89 (memory fix and this), fixed registers checked. Rehearsed in the emulator from the save in the Kingdom (`out/emu_kingdom.toml`, 420 s): the schedule starts by
  itself, three captures written, pictures right, no crash. Settings for console test 10: `ac1/out/console_test1/ac1_run10.toml`; not on the console yet.
- 2026-12-28, 00:01 to 00:24: **console test 10** (testS ff576b89, player's settings, 23 minutes: the Kingdom, then the cities; stock clocks, 576 lines).
  - **The memory fix holds.** The heap's room was 442 MB after 7 minutes and 313 MB after 23 (test 9: 237 MB after 15). The unused pipelines went back a few at a time from the 448 MB mark on, 59,551 in all; the spare chunk made 10 times,
    given back 0 times (163 and 152 in test 9). The room never came under 256 MB, so the spare chunk's new rule itself was not put to the test. The stutters after 12 minutes are gone: 5 to 30 a minute (one minute 67, one 49), as before the shortage.
  - **The Kingdom is not slow in itself.** 29.2 to 30 fps there now, without the captures' own hitches (0.5 to 1.2 s each); GPU 20 to 26 ms. The same places compared by the far shadow map's origin: test 9's first 60 s
    there 28 to 36 ms, 21 to 24 ms at the same places two minutes later, 20 to 25 ms in test 10. So it is a cost of the first visit. 53 shader variants were compiled in that minute (4 to 31 a minute since), and until its
    own variant is there a draw runs the generic one: the likely cause, inferred from the timing and not seen directly. Remedy: ship those variants. The release's lists still come from an emulator run without a town (pkg1).
  - Whole run, 2-minute windows: 29.2 to 29.9 fps. 408 frames over 45 ms besides the captures; in 288 of them the Loading thread had more than 25 ms of a core: streaming is what is left.
  - Main pass, mean of the ten captured frames (24 ms): 8F44C6D4C2E3DC77 2.6 ms, 15D5B7DB055A0E57 2.5, 91A4DC843498F1C8 1.7, 4B9A31DDF44A85D7 1.7; depth resolves 1.3; the glow's shrinking 1.1.
  - Next: new shader lists from the console's own list (`out/lists/run10_pipeline_list.bin`, 104 MB). Settings for plain play without the measuring: `ac1/out/console_test1/ac1_play30.toml`.
- 2026-12-28, 00:27 to 01:20: shader lists from the console's own pipeline list after test 10 (74,099 records, 2,464 different stage variants needed by one or other pipeline). `tools/predict_curve.py`: the release's present list (pkg1, an emulator
  run without a town) reaches at most 73.0 % of them, at any size; the console's list of test 8, before the first visit to the Kingdom, 95 % at score >= 0.1925, 97 % at 0.1477, 99 % at 0.0395.
  From the list of test 10 with those scores and the release's arguments: 103,192 stage variants (95 %) and 162,746 (99 %); the present package has 79,301. `out/lists/predicted_run10_99.txt`.
  For the release: `LIST=../out/lists/run10_pipeline_list.bin PRED=../out/lists/predicted_run10_99.txt COV="--coverage 95:0.1925 --coverage 99:0.0395" make_release.sh`.
- 2026-12-28, 01:05 to 03:00: the 95 % set compiled (88 min, 102,251 programs) and lost: `write_cache` had the same dictionary fault as the reader. Fixed, and the dictionary is now tried before the first compile.
  - The set would have been useless anyway: it was made from `out/deko3d_shaders/glsl_opt` (this PC's GLSL), while the card and the emulator hold the installer page's GLSL (`deko3d_glsl.bin`, 45,334,640 bytes; 13,279 of 17,319 texts differ), and the keys are the hash of the text. Only 941 of the old cache's 79,945 programs were among the new ones: that was the sign.
  - **A cache for an installed port is made with `--glsl` = the installed package unpacked** (`tools/deko3d_package_extract.py <SD>/deko3d_glsl.bin ../out/lists/glsl_installed`). The release is not touched by this: its page compiles from its own texts.
- 2026-12-28, 02:47 to 03:25: the 95 % set from the installed text (`../out/lists/shaders95_run10.bin`): 103,192 programs, 0 failed, 329,347,916 bytes at zstd 12 (75,491 from the old cache).
  - Kingdom rehearsal in the emulator (420 s, same settings): old set 59 run-time compiles, 50 of them "prebuild waits", 1 with a draw waiting; new set 64, all in the background, none waited for. All 64 are the emulator's own: its toml has
    `banjo_deko3d_early_z = false`, so the keys lack constant 909, and the set has every one of them with 909 = 1 (`../out/play/rtcheck.py CACHE LOG...` compares by key). Pictures alike, no crash.
  - Of the 64 programs the console compiled in test 10 the set has 63. (Not a blind test: its list is the one written in that run.)
- The late frames of test 10 while something loads (289 of 379 without the captures): Loading uses 48.4 ms of processor in a frame of 57.1 ms, the five task threads 90.6, the renderer 20.9 (`../out/play/loadagg.py`); task threads stand ready without a core for up to 20 ms.
  All are at 0x3B, the lowest priority allowed on cores 0-2. `ac1_tasks_first` (`app/src/ac1_threads.cpp`, off): bit 0 raises the task threads and the sound's to 0x3A, bit 1 lets Loading use the fourth core. To be measured on the console.
- 2026-12-28, 03:32 to 03:39: the same rehearsal with `banjo_deko3d_early_z = true`, as on the console (emulator build 7bd85efd): no run-time compile at all with the new set. `ac1_tasks_first` changed 0, 1, 3, 0, 2 in the run: 10 threads up and
  back down, no crash, no standstill. The fourth core's bit does nothing there (three cores for a program in Ryujinx): first tried on the console.
- Test 11, prepared: `../out/console_test1/ac1_run11.toml`, `ac1_tasks_first` 0, 1, 3, 3, 1, 0 in steps of 45 s, late frames recorded; the shader file is the card's own and the new set together (`../out/play/mergecache.py CARD NEW OUT`).
- 2026-12-28, console test 11 (NRO 9eaf212f): **stopped after 122 s of play**, 3.2 s after `ac1_tasks_first = 3` had moved Loading to the fourth core (12:17:01.580 the move, 12:17:04.817 the stop). "Call to invalid function at 0x00000000" on a thread of the
  game, inside the game's free (0x82141FC8 -> 0x82142150): the owner found for the block 6EEF0480 (page 6EEF of the page map, owners at +440) was 1, not a heap, so its vtable's slot 20 read as 0. None of the kept logs of runs 5 to 10 has a bad call. The move as the
  cause is likely, not proven: the same fault in the memory could come from an older race that the move only made likelier. Taken out of the code; `ac1_tasks_first` keeps 0 and 1, off.
  Before the stop: 0 = 29.77 fps (95 % within 37.4 ms, longest 68.5), 1 = 29.76 fps (38.1, longest 220.7), 45 s each on different ground: no gain seen. No program compiled at run time in the two minutes with the merged shader file.
- Test 11b, prepared: `../out/console_test1/ac1_run11b.toml` = run 11's settings without any thread switch; NRO and shader file stay.
- 2026-12-28, console test 11b (NRO 9eaf212f, no thread switch, merged shader file): 21 minutes, no crash, no bad call. 272 frames over 45 ms (test 10: 418 in 23 minutes, its captures counted), 34 over 70. 45 shader variants still compiled at run time (test 10: 64), 30 of them not
  in the set at all: pipelines first seen in this run; the console's list of it is `../out/lists/run11b_pipeline_list.bin` (115.7 MB) for the next set.
  The three longest pauses, 858 to 867 ms, and 268 to 298 ms after each: the ground built anew after a jump of the view, one task (0x827CEF30): 54 % in 0x827EDD28 (directions from heights), 18 % in pow for 0x82829FE8. The four of 194 to 226 ms: 0x82175E40 / 0x8213D040,
  setting up what was loaded, spread over the game's code.
- `ac1_terrain_fast` (`app/src/ac1_terrain.cpp`, `cpu/hot/ac1_hand_terrain.h`): 0x827EDD28 with eight points at a time, the answers of 0x82829FE8 kept. `tools/tests/ac1_terrain_native` (the console's compiler, qemu): 4,440 height fields and 15,330 questions, none different; with
  the scale one bit off it finds 21 of 240. Three calls in app/generated pointed at the hooks by hand (`hook_bypass_check.py`: 0 bypassed).
- 2026-12-28, 13:42 to 15:00: the emulator check of `ac1_terrain_fast` (build 1cd4a59f; use2_testU_d8aecc12.nro is the same code for the console). **Test 12 is on hold: two stops with it on**, both in the physics (0x82AA6860 -> 0x82B6F028, a bad address), both during `go=` jumps:
  Damascus to (-351.7, 488.5, 82.0) (a place of Arsuf, outside Damascus), and the Kingdom after (781.2, -566.4, 96.0). Repeated in Damascus with the code on: no stop. With it off: none in two runs. 102 of 103 jumps of older builds stayed within 12 m.
  - Against the code as the cause: `ac1_terrain_check` (both codes on the game's own data, the game's result kept): 1,024 pieces and at least 262,144 corner questions, none different, only volatile registers differ and the callers do not read them; and in that run the
    player was thrown up as well at (781.2, -566.4), 127 m. Not compared: what the game's code leaves below the stack pointer. Not settled; to be repeated with the code off at the bad places, and on at good ones (`../out/play/terrain_rep.sh OffBad OnGood OnBad`).
  - In the emulator the directions take about 18 ns a point instead of about 91.
  - Correction: the pauses of 0.86 s come at the end of loading screens into open country (Arsuf, the Kingdom), not at view points. Damascus itself builds no such ground.
- 2026-12-28, 15:17 to 17:50: **the two stops are the jumps' doing, not the ground code's.** The Damascus jump repeated with `ac1_terrain_check` (it logs the first call of either function): the same stop (0x82AA6860 -> 0x82B6F028, a bad address) at the fifth jump, and no call of either
  function in the whole run: Damascus does not use them. The player held where there is no ground breaks the game's physics. The Kingdom's stop is the same function after the same kind of jump, taken to be the same.
  - Kingdom, 15 jumps a run: bad places with the code off: launched and dropped as well; good places with it on: stood still 15 of 15; bad places with it on: like off. No stop in the three. Pictures with the code on and off alike.
  - `go=` only to places with ground: take them from a save or a log's "a second later he is at" line of the same world.
- Test 12, prepared: `use2_testU_d8aecc12.nro` alone; settings (d7c6954b) and shader file stay. To be compared: the pauses at the end of loading screens into open country (858 to 867 ms, 268 to 298 ms in test 11b), the log line "the ground's directions".
- 2026-12-28, 18:12: test 12's NRO (d8aecc12) on the card, checksum the same; nothing else changed there.
- 2026-12-28, 18:16: the user was trapped in Arsuf; at their word the save on the card was replaced by the one of 12:15 (Damascus 44.8, 6.0, `before_run11b`, 78 bytes different, all but a few the place). The Arsuf save: `before_saveswap`. Test routes: not into Arsuf.
- 2026-12-28, console test 12 (NRO d8aecc12, `ac1_terrain_fast`): 17 minutes, Damascus, the Kingdom and Acre; no crash, no bad call. Mean of the 10 s windows 29.70 fps (test 11b: 29.63); 129 frames over 45 ms in 17.2 minutes (272 in 21.8; other routes).
  - The ground: the long pauses 322 and 299 ms, with 117 and 113 ms after them (test 11b: 878 to 894 and 279 to 298). 36 ns a point on average on the console.
  - New: one pause of 2,168 ms at 18:30:40, after 16 minutes: free memory under the low mark (242 MB of 256), and the governor cut the XMA frame cache from 256 to 128 MB at once, about 80,000 nodes, 372 of 384 samples of the render thread in `_free_r`. The base's code; not seen in tests 10 and 11b.
    Now in steps of 2 ms a frame (`banjo_xma_frame_cache_trim_us`, `TrimXmaFrameCacheStep`); at once only when memory is critical (128 MB). The base and the released ports have the same one-go cut.
- 2026-12-28, 18:45 to 20:45: builds of 513a0d62: emulator 92231911, console `use2_testV_9febaefb.nro` (test 13). The cut forced in the emulator (Damascus, low mark 1,000 MB, cache of 96 MB): 16,244 nodes in 12 steps, 24.6 ms in all, the longest step 3.41 ms; with
  `banjo_xma_frame_cache_trim_us = 0` 27 MB in one go as before. Both runs to their end. The emulator frees a node in about 1.5 us, the console took about 27: there the cut is expected to last some 1,000 frames, and only a console run can show the pause gone.
- Test 13, prepared: that NRO alone; settings, save and shader file stay. To look for: "cut back to" in the log, frames over 100 ms, 20 minutes or more of play.
- 2026-12-28, 22:25: test 13's NRO (9febaefb) on the card, checksum the same; nothing else changed there. Copies of the settings, save (Acre -140.2, 298.7) and header: `before_run13`.
- 2026-12-28, 22:23 to 22:46, console test 13 (NRO 9febaefb): 22 minutes, no crash, no bad call. Mean of the 10 s windows 29.62 fps, 110 of 132 at 29.5 or more. **The long pause is not mended: 3,583 ms at 22:41:42**, after 18 minutes, by another way than test 12's.
  - What happened: the host textures piled up (110 to 3,506, 434 MB; every place left behind keeps its own); a 16 MB upload chunk could not be made (169 MB left, the CPU side's reserve is 160): a memory emergency, 3,391 textures released in 47 ms, and as an emergency counts as critical, the XMA
    frame cache cut from 256 to 64 MB in one go: 370 of the render thread's 383 samples in `_free_r`, 342 of them in the walk of newlib's sorted list of free pieces (its cost grows with the number of pieces: `../out/play/heapsim`, the console's own allocator: 12 us a free with 36,000 nodes,
    93 with 145,000; sizes rounded to the bins do not help much, 61).
  - The cut was of no use for it: the pieces go back to newlib, never to a GPU block; 185 MB left before and after. The texture reserve counts only the heap's room, so it stayed under its 192 MB for the last four minutes and released every texture out of sight for two seconds: the 1 % lows fell
    from about 21 to about 15 fps.
  - Test 12's pause had the same start (3,492 textures released in the same second).
- 76078fc8: `ac1_texture_trim_free_mb` (448; `_keep_mb` 192, `_idle_frames` 900): under that much free memory the textures longest without a draw go, at most 48 every 64 frames; `ac1_texture_budget_region`: the reserve counts the GPU region's largest free range; the XMA cache cut by the CPU side's
  marks alone and always in steps (three times the time a frame while critical). SASRT's `sasrt_texture_long_idle_frames` hung its GPU docked with releases of this kind (cause open); here two console runs released 3,400 at once and one went on for four minutes without it.
- 2026-12-28, 23:33 to 2026-12-29, 00:31: console build of 76078fc8 (`use2_testW_6804e28e.nro`), and four emulator runs (build 1b92f9c3, Damascus, 440 s each, `../out/play/mem_rep.sh`):
  - Trim (heavy release and new upload): 1,888 textures released, no hang; the 13 pictures compared look the same as NoTrim's. Cpu (the CPU side's marks at 1,000 and 900 MB): the cache cut to 48 MB in 10 steps, 16,869 nodes, 21.6 ms in all, the longest step 4.12 ms. NoTrim: the reference.
  - Short (reserve 1,000 MB): no block was refused (the heap stayed at 1,042 MB or more), so nothing was tested. Short2 (1080 lines, reserve 1,024, the CPU side's marks raised): the governor released textures before anything was refused.
  - **Short3 (1080 lines, reserve 1,024, the marks as they are): the emergency came at once in town, and the game stopped 0.8 s later**: 514 upload chunks refused, then a block for the command list refused; deko3d writes on through a null pointer (`appendRawGpfifoEntry`, from `Deko3DCommandList::addMemory`).
    The console's emergency in test 13 went well because one release made room at once; it could have stopped the same way. `BAD_SHORTMEM_use2_testW_6804e28e.nro` has the fault: not for the console.
- 0c0dce08: "command memory" and "transient data" blocks may take the CPU side's reserve down to 32 MB; an upload chunk's last tries (4 MB or less) half of it. The base and the released ports have the same reserve (from SASRT 1.0.1) and the same fault.
- 2026-12-29, 00:50 to 01:35: builds of 0c0dce08: emulator 1407336b, console `use2_testX_441406bc.nro` (test 14; sha256 441406bc3f0b380e…). Short3 again: two memory emergencies (17:07:29 and 17:07:31 in its log), 5 upload chunks refused (514 before), two of 4 MB made from half of the reserve, 107 blocks placed outside
  the region, no failed upload; it ran to its end, the longest frame of 201 ms in the 7 s after (the 2.3 s frame before them is the town's loading, the same in NoTrim). Trim again: to its end, no hang. Pictures of both as NoTrim's, but for moments right after a jump.
  Not shown by the emulator: how long the console takes to free memory (about twenty times slower a piece). `fixed_ctx_check`: 0 and 0.
- Test 14, prepared: `use2_testX_441406bc.nro` alone; settings (d7c6954b), save and shader file stay. 25 minutes or more in one session, cities and the Kingdom in turn, not Arsuf. To look for: "old textures" lines, "memory emergency" (hoped: none), "cut back to", frames over 100 ms, the 1 % lows late in the session.
- 2026-12-29, 10:11: test 14's NRO (441406bc) on the card, checksum the same; nothing else changed there. Copies of the settings, save (Damascus 72.5, 67.8) and header: `before_run14`.
- The base moved from 5c5e409a to f06d9eab (ports 988 to 2082; no render thread by default, port 1800). To be synced after test 14, on a branch, by the base's `docs/syncing-a-port-prompt.md`. Its port 2026 (spare and smaller command blocks) meets the crash 0c0dce08 mends in another way: compare the two.
  The one-go cut of the XMA cache is still in it.
- 2026-12-29, 10:18 to 10:32, console test 14 (NRO 441406bc): 29 to 30 fps, the old textures released a few at a time (1,033 by 10:29:15, 390 MB free, no emergency), then **the game stood still for good at about 10:29:36, riding into the Kingdom**. Sound went on, no line in the log, no crash report.
  - The profile from that moment: one worker (TaskThread2) at 99.5 % of a core, all others waiting; 125,000 faults a second in "SDK handler" (0 before), none emulated, no page mapped. "watching: unmapping (every read faults)": on this console a watched page is unmapped and each read of it is replayed by the fault handler.
  - The handler could not replay exclusive loads (`ldxr`, `ldaxr`: reference counts and locks, 2,807 of them in the game's code), vector loads with a register list (`ld1` to `ld4`) and load-acquires. For these the memory watch's handler found the page readable and answered "try again": without end. An alignment fault went the same way.
  - **Which of them it was is not known**: the stack sampler was off, and the recorder keeps only frames that end. In the last recorded frame that worker was in 827D1250 (the frame's end, which moves blocks of the GPU memory). No failed page mapping in the log ("[gm] fallbacks": none), which speaks against a page wrongly counted as mapped.
  - The defect is older than test 14 (from the base; also in f06d9eab and the three released ports). Whether the new texture release made it likelier is not known.
- 2757d921: list loads, load-acquires and LDNP are replayed; an exclusive load counts as the write it is made for, which ends the watch; an alignment fault, or the same fault for 2 s and 20,000 tries, ends in a crash report with the place (`fault_retry_rule.h`). `rex_profile.log` says "watched pages so far: ..." once one of the two kinds has been met.
  Checked with `tools/tests/rex_decode_test.py` against QEMU's Arm model: three seeds, 8,000 cases for each of nine forms, none wrong. The emulator cannot show it: it has no watched pages.
- 2026-12-29, 10:54: builds of 2757d921: console `use2_testY_a2cdd1d6.nro` (sha256 a2cdd1d6e7d0ae68...), emulator a719200c; `fixed_ctx_check` 0 and 0. Emulator, the Kingdom, 420 s (`out/emu_t15K.toml`, texture release forced): to its end, 804 textures released, no emergency, no bad call, pictures right. It has no watched pages, so it says nothing about the fault itself.
- Test 15, prepared: that NRO alone; settings (d7c6954b), save and shader file stay. Ride from a city into the Kingdom and back several times, 20 minutes or more. To look for: "watched pages so far" in `rex_profile.log` (exclusive loads or list loads there = the freeze's cause met and survived), `rex_crash.log`.
- 2026-12-29, 16:05: test 15 put on the card at the user's yes: the NRO alone (a2cdd1d6, hash compared), in place of 441406bc. Settings d7c6954b and the shader file unchanged. Save, header and settings copied first to `out/console_test1/before_run15` (the save is in the Kingdom, world 1bcb96c4). The game had not been started since the freeze.
- 2026-12-29, 16:06 to 16:30, console test 15 (NRO a2cdd1d6): no freeze, no crash report, no emergency; `run15` in `out/console_test1`. **It does not prove the mending of 2757d921**: "watched pages so far" never appeared, so neither kind of read was met, and the "SDK handler" rate was 0 in all 140 windows (as in test 13; in test 14 it was 0 until the freeze).
  - The Kingdom was entered three times: at the start, 16:18:23 and 16:26:24 (both from a city); then Acre at 16:29:34. The old app also got in three times (two in test 13, one in test 14) before the fourth froze. So the freeze is rare, and three clean entries say little. If it comes back, 2757d921 should leave `rex_crash.log` with the place.
  - Speed, the best so far: 10 s windows mean 29.85 fps, median 29.98, 129 of 140 at 29.5 or more, none under 28 (test 13: 29.62, three under 28). Frames over 45 ms: 89 in 23.6 minutes (test 13: 218 in 22.2); routes differ. Longest 321 ms, twice, the ground's building on entering the Kingdom; no pause of seconds (test 13: 3.6 s).
  - Old textures: 2,846 released (343 MB), 191 MB kept, 375 MB free at the end.

## Sync with the ultimate base, 5c5e409a -> f06d9eab (begun 2026-12-29 16:35, branch `base-f06d9eab`)

- Base commits: 9c895ec8 (ports 988 to 2079), 1626d3d0 (2080), f06d9eab (2081, 2082, Katamari 1.0.4's settings). 2,566 files. The base's checkout was pulled to f06d9eab (its port 988 has the parenthesis that was mended there by hand).
- What it asks of this port: code generated again from the raw output (generator and post-codegen changed; 1291, 1986, 1992, 1996); `copy_writeback_check.py` 0 (1240), `duplicate_hooks_test.py` (1244), `leftover_addresses.py` (1168), `data_code_ptrs.py` (1274), `list_pop.py` (2040); shader package, uam tool and DKSH cache again (uam and the translator changed); `renut_direct_verify` once and `renut_direct` true / false on the console (1800); natives against the 80 % rule (`tools/native_bench/cycles.py`).
- Of interest for this game: no render thread (1800), the draw's short ways (1600 to 1897), guest memory away from the threads' own pages, "could freeze the console at some starts" (1300), a page the system would not map (990), transient faults tried again (1260, 1292), spare command memory (2026), the XMA cache's floor (2028), Loading's file name look-ups (988 to 1034), interlocked list pops (2040).
- Taken with `ult_port_sync.py --one-step`: 575 clean, 1,233 new, 50 files in conflict, 13 by hand, 2 deleted, 693 skipped (docs, Katamari's own, profiles).
- 2026-12-29, 17:53: the game's code generated again (139 steps, exit 0). Its checks are in `docs/ultimate-sync.md`; `copy_writeback_check.py` is 0 of 1,083 copies after the tool learnt lines with several branches, the
  cases of a switch and what a callee writes on every way (its own test has 11 cases more). The one copy named to the end, 82849318, was named in the tree before the sync too (test 15's build) and is right.
- 18:06: first PC build of the merged source. It made the generator again, and so the build generates the code once more by itself (same inputs; to be compared with the first run's log).
- 19:33: that build's own generation gave the same code (post_codegen: "1458 of 1458 generated files unchanged"). `copy_writeback_check` 0 of 1,083, `hook_bypass_check` 0, `duplicate_hooks_test` ok, `abi_breakers` the same
  14 on the final tree; `member_writeback_check_test` ok. The build then stopped at `ac1_sampler_native.cpp`: the base took `Device::SetWordsCompared` out (port 1404), so the file has its own now.
  A check of the merged sources with the Switch's compiler found one more: `OpCall` had grown to 72 bytes (this port's `binding` and port 1183's `own_declaration` in the same padding). The declaration's number shares
  a word with the primitive now; a recorded draw is two lines again.
- 19:53: PC build done (exit 0). Its first start with the self-check on (`banjo_hot_guard_*`) crashed after 9 s, and without it after 5 s. **Two faults, both the base's own** (its other ports at f06d9eab may have them):
  1. **A switch written over several lines** (`case 0:` on one line, `goto loc_X;` on the next) in batch 9's rules `q`, `q808`, `q842`, `q896`: the flow of the values took the first case's jump for the end of every
     way behind it. In sub_82849318, 101 of 184 labels were "never reached", so a register became a constant that it is not (three table looks at a wrong address: the crash). The page-card rule had the same
     mistake and could name a wrong page as written (old graphics left on screen). 167 of the 1,083 copies have such a switch (394 switches, 12,033 jumps). Mended by `_next_case`;
     `tools/tests/codegen_batch9_switch_lines_test.py` (3 of its 5 tests fail with the base's rules).
  2. **`REX_BULK_FILL` / `REX_BULK_FILL_WORDS`** (batch 9, rules 2020 to 2029, `z.py`): the block fill that replaces a fill loop did not go through `s.Note`, so the self-check neither undid nor compared it (99 places in
     69 copies): a false difference in sub_829D5FF8, then a crash in the unpacker, only with the check on. Both forms ask `s.Note` now (always true on the Switch: no code). New check
     `tools/unrecorded_stores.py` (exit 1 names such a macro; 0 on the code before the sync) with `tools/tests/unrecorded_stores_test.py`.
- 20:13 to 20:18: that PC build with the 221 copies named by the two faults switched off, self-check on, town, 200 s walking: no crash, 268 M calls compared, all [verify] lines 0 differences, and only 826A1C48 went off
  (a known one). The other copies of the new base are right.
- This port's own native tests (`tools/tests/ac1_*_native*`): the base had moved some of what they stand in for. One file for all now, `tools/tests/native_standins.h`. The physics test compared the game's code with itself (the
  key's table was never filled); it compares again. The sampler test takes the hooks' short way too (`RENUT_QUICK_HOOK`, port 1402; 224,307 of 400,000 calls). All nine: 0 different.
- 21:02: code generated with both faults mended (steps 1 to 128 once, 129 to 139 with the mended rules). Against the tree before: 8 copies and the shared header differ (823D89A8, 828458E8, 82849318, 82A87C50, 82A8DA20,
  82AB3930, 82AB4828, 82AC0550). The checks again: `copy_writeback_check` 0 of 1,083, `hook_bypass_check` 0 of 357, `duplicate_hooks_test` ok, `list_pop` 0, `abi_breakers` the same 14, `unrecorded_stores` 0. All 33 tests
  of batch 9 pass (nine of them only with the compilers' environment of `out/play/b9again.sh`). `keep_bulk_shards.py`: 972 of 1,062 copies back in the shards the training profile knows.
- 21:17: PC build with it, exit 0. 21:17 to 22:12, the self-checks in the cities, every copy on (`out/play/cityall.sh`; before the sync: `out/play/ref_before_sync`): Jerusalem and Damascus with the guard (175.9 and 149.4 M
  calls compared), dead registers overwritten in both, and Jerusalem as on the console: all [verify] lines 0 differences, no crash; off after differences only 8215FF38, 821C4058, 82290460, 826A1C48, 82804698, all known.
  Acre reached the town only at the end of its time (the shaders were compiled beside it): repeated.
- 22:33: Acre again, to its end: 324.6 M calls compared, 0 differences in every [verify] line, off only known ones (the five above and 82719920). All six city checks are as before the sync.
- 22:34 to 22:45, PC, town, 153 s of walking each: with `banjo_renut_snapshot_deltas_verify` (no difference; it shuts the direct way's short path) and with `renut_direct_verify` alone (no render thread, port 1800):
  81,000 to 107,000 looks in 10 s, 0 differ. Marks of the setters: 0 chunks changed without a mark in 494,456 whole checks.
- 23:08: the shader package with the new translator and uam: 17,319 shaders, 0 failed; 9,364 texts changed.
- 23:28: the first Switch build (`use2e`) stopped at the link: "conditional branch out of range" (event_word.h's `tbnz` in sub_8226CE60, 50 KB from its label): the third fault of the base, mended (docs/ultimate-sync.md).
  `pgo_profile_check`: textures.cpp, draw.cpp and queued.cpp LOST (942 functions of draw.cpp are not in the profile, 383 changed). So the sync gets a training of its own, in the emulator as the one before
  (`out/train30.sh`, then `out/emu30.sh 960 emu30` without a render thread and `emu31` with one: `renut_direct` acts at the start only, and the console is to compare both), merged with `pgo_merge.py --all`.
- 2026-12-30, 00:19: the training NRO (82,271,771 bytes, 43 min beside the shader compiles): fixed_ctx_check 52,975 functions, 0 bad; 100,787 counter arrays, the hot copies' among them. Dry run of the console's
  shader set (test 13's pipeline list, the 95 % predictions of test 10): 252,407 pipelines, 117,671 variants (103,192 before). The emulator's own 32,196 first, for the training.
- The user, 2026-12-30: no docked test on their console; the public tries it and reports by issue. The release notes say that docked has not been tried on a console; an emulator run docked comes before the release.
- 00:29 to 01:01: both training runs in the emulator (`out/train31.sh`; 960 s each, the town with up to 108 people): emu30 without a render thread, emu31 with one; no crash, no error line, the pictures right. The first
  time the synced tree ran as a Switch program. Merged with `pgo_merge.py --all` into E:\ac1pgo\pgo-inplace (604 files; the profile before it is kept as pgo-inplace-emu26). Then `out/final30.sh`: use2e, use2.
- 01:03, read in the training runs' counters: **the base's fastest draws do not reach this game.** Of 236,000 fast draws in 10 s only 13,722 were steady (port 1600), none restated by a state's object (port 1801), and behind
  205,019 no draw could be: `can` in FastDrawLocked asks `!tex_objects`, and this game records its draws into command buffers on several threads and replays them, each with its textures' objects from the recording
  (`banjo_renut_resource_objects`). Katamari has no command buffers. To measure first in the emulator, then on the console: `banjo_renut_resource_objects = false` (no code; the recording threads save ~800,000
  lookups in 10 s too, the draws that are not steady look their textures up themselves). The open occlusion queries (SteadyMakeLocked) are the next question behind it; `banjo_renut_fast_draw_verify` names each refusal.
- 01:01 to 01:54, the final builds with the new training: `use2e` 61,165,083 bytes (9d593b8e) and `use2` for the console 61,058,587 bytes (b99eff4b); test 15's NRO was about 81 MB. fixed_ctx_check 53,165 and 53,742
  functions, 0 bad; no function of draw.cpp, textures.cpp and queued.cpp without its counts. Lowest free commit 13.0 GB beside the shader compile.
- 02:14: the console's new shader set `out/lists/shaders95_sync.bin`: 117,671 programs, made with the new uam from the new texts (`--glsl out/deko3d_shaders/glsl_opt`). It belongs to `app/out/renut_switch/deko3d_glsl.bin`
  (47,008,816 bytes); both go onto the card with the synced NRO, neither fits test 15's.
- 01:54 to 02:04, emulator, Jerusalem with 108 people, `banjo_renut_fast_draw_verify`: no difference in the state (the "kept or cached pipeline" lines, first byte 472 of 472, were there before the sync too: a pipeline that was
  still being made). 0 looks of `renut_direct_verify` beside that key (every held draw is run early for it): a run of its own.
- 02:34 to 03:11, emulator with the finished shader set: Kingdom (480 s), Jerusalem docked at 720 lines with a player's settings (560 s), Jerusalem with `banjo_renut_resource_objects` on and off (560 s each). No crash, no error line. On/off: 15.2 and
  15.3 us a draw (middle values of 32 reports each): the key stays on. A picture 1.9 s after one of the schedule's jumps has the robe pulled to where the player was: the build before the sync has the robe gone at the same place 1.6 s after a jump
  too (black_d, 27 December). A comb pattern of shadow on a wall 0.8 s after a jump (sj_dver): no older picture of that moment, so the same jumps run with both builds (`out/play/jumps2.sh`).
- 03:16: **fourth fault of the base**: 658 variants compiled by the game beside the finished file. Constant 1315 is declared twice in 5,411 texts, the renderer counted it twice, the tool once: other keys. Mended in `plume_deko3d.cpp`, test added; both
  builds made again.
- 03:12 to 03:26, the same twelve jumps in Jerusalem with the build before the sync (`jumps_old`, its own shader files) and the synced one (`jumps_new`), a picture a second (`out/play/jumpcmp.py`): the comb pattern of shadow is in the old build's
  too (0.5 s after a jump to 14.1, 161.8), and the robe is gone in both for up to 2 s after a jump: the jumps' doing, not the sync's. From 3 s on the pictures are alike.
- 03:26 to 03:44: both builds again with the single count (use2e 82ca9b8f, use2 660d073f, 61,058,587 bytes = `use2_testAA_660d073f.nro`): fixed_ctx_check 0 bad, no function of the three renderer files without its counts.
- 03:45 to 04:12, emulator, the finished shader file afresh for each run: programs the game added: Kingdom 116, Jerusalem docked at 720 lines 0, Masyaf 0 (before the mend 658 in four runs, the first two alone 585); no draw waited for a compile;
  no crash, no error line, pictures right. The Kingdom's 116 are gaps of the list (test 13's, hardly any Kingdom): the emulator's list merged in, `shaders95_sync2.bin`.
- 04:21, put right: the Kingdom's 116 are no gaps of the list. The emulator's list merged in gives 20,359 pipelines more and not one variant more (`shaders95_sync2.bin` was `shaders95_sync.bin` byte for byte, deleted). They are asked for 5 s after the
  start, by the prebuild: the run's settings file (`out/sk_def.toml`, from test 15's Kingdom run) has `banjo_deko3d_early_z = false`, so every variant is without constant 909. None of the console's settings files has that key. The Kingdom again without it: `sk_fix2`.
- 04:22 to 04:30, `sk_fix2`: the Kingdom without that key: 0 programs added, no crash, pictures right. The shader file is complete for the shipped settings.
- **Console test 16, to be asked for**: `use2_testAA_660d073f.nro` with `shaders95_sync.bin` (as deko3d_shaders.bin) and `app/out/renut_switch/deko3d_glsl.bin`, all three together; the settings stay test 15's (`ac1_run11b.toml`); the card's three files saved first.
- 09:35: **console test 16 is on the card**, at the user's yes: `use2_testAA_660d073f.nro`, `deko3d_shaders.bin` 9d15d09e (435,061,248 bytes), `deko3d_glsl.bin` 39638b94, each compared by hash on the card; settings (d7c6954b) and save untouched. Test 15's files, compared by hash as well, are in `out/console_test1/before_run16`.
  The card's pipeline list after tests 14 and 15 has 1,536 records more than run 13's; all 34,471 variants of it are in the new file.
- 09:39 to 10:01, **console test 16** (`run16` in `out/console_test1`): no freeze, no crash report, no emergency, the Kingdom entered several times. **Slower than test 15**: 29.27 fps mean (29.85), 533 late frames in 20.6 min of the second log (89 in 23.6 min). The route was another one (three worlds, many loadings), so the same
  places only (`out/play/near.py`, 41 windows of 10 s in the Kingdom, each beside test 15's nearest): 29.41 against 29.93 fps, 16 windows under 29.5 against 1; render 11.2 against 12.1 ms, GPU 25.0 against 25.5 ms. CPU in all 190 % against 218 %.
  Cause, most likely: `renut_direct` (port 1800, the base's default): no render thread, so those 11 ms lie on the game's own drawing chain. The base's text says the same of games whose drawing thread is the limit. 5 shaders were compiled during play; run 16's list has 34,497 variants, 9 of them not in the file (to add with the next one).
- 10:04 to 10:18, emulator, the finished build with `renut_direct = false`, the finished shader file afresh: Kingdom and Jerusalem without a crash or a new error, 0 programs added, pictures right. Kingdom 12.4 us a draw (11.8 without a render thread). Jerusalem ran at a third of the speed with everything slow, the menu too: a browser tab
  held 7.6 of the computer's 12 threads at that time, so that run says nothing about speed; to be repeated.
- **Console test 17, to be asked for**: the settings file alone, `out/console_test1/ac1_run17.toml` (1703e9a8) = the card's d7c6954b and `renut_direct = false`. At least as good as test 15 or its three files go back.
- 11:22: **console test 17 is on the card**, at the user's yes: `ac1.toml` 1703e9a8 (`renut_direct = false`) in place of d7c6954b, compared by hash; game app and shader files as in test 16. The save and the settings before it are in `out/console_test1/before_run17`.
- 11:22 to 11:44, **console test 17** (`run17`: test 16's build with `renut_direct = false`): no freeze, no crash report. 29.80 fps mean with a town and eight windows of loading in it; lowest window 28.08. In the Kingdom at the same places as test 15: 29.92 against 29.92 fps (37 pairs), a window under 29.5 each, render 10.8 against 11.8 ms;
  a town against test 16: 29.62 against 28.33 (16 pairs). 144 late frames (test 16: 533). Input to display 63.8 ms (test 15: 65.7). 4 shaders compiled during play. **The sync stays**; `renut_direct = false` is the Switch's default from here on, `master` goes forward to it.
- Play settings for the 660d073f build: `out/console_test1/ac1_play30_rt.toml` (ac1_play30 and that line). To do before a release build: the variants of the pipeline lists of tests 14 to 17 into the shader file (9 of test 16's are not in it), all in one go.
- 2026-12-30, 11:49 to 13:30, release preparation (nothing published). Builds 820804ad: console `use2_testCC_ac22da4b.nro`, emulator 11ae1e1b; `fixed_ctx_check` 0 and 0. The installer is synced to the template 3f1aa30 (branch `sync-3f1aa30`).
  - Pipeline lists of tests 13 to 17 merged (`out/lists/ship17_pipeline_list.bin`, 90,791 records; 2,675 different stage variants). The list of test 10 had 92.1 % of them, that of test 13 99.6 %. Release levels, cuts as before (0.1925 and 0.0395): 121,313 and 181,390 variants. The percentages are of what was played, not of the whole game.
  - The page's uam rebuilt: the same bytes as the PC's on all 17,319 shaders.
- Frame generation (LSFG), asked for by the user (own Lossless.dll 3.2.2): the base's gate wanted a frame cap of 40 or more, this port's is 30, so the menu's row did nothing; now 30 or more (820804ad). In Ryujinx, Jerusalem, 400 s each: off 9 to 20 fps; 30 x2 8.5 to 19 real, twice that shown; dynamic 9 to 17 real, 26 to 51 shown; every `renut_lsfg_check` the same bytes, no error.
  - Pictures written with the whole chain (`sj_lsfgd`): the generated one lies halfway, no holes. HUD text over a moving picture shows double (the network sees the finished picture only).
  - Not measured on the console: test 17's GPU time is 21.9 ms a frame at the median, 25.6 at 90 %, 30.4 at most, of 33.3. Test 18 prepared: `out/console_test1/ac1_run18.toml` (94bdcb6c), `put18/lsfg` (52 files, for the port's own folder).
- 12:57, the user reported a freeze after a leap of faith from a view point. It was not one: the game ran at 30 fps behind its own message "VIEW POINT ... A Continue", which waits for the Xbox A, the Switch's B. README: a table of the buttons.
- 2026-12-30, 11:55 to 13:27, story play on test 17's files (`run_story1`): 545 windows, 29.83 fps mean, no error, no emergency; the pipeline list grew by 3,437 records (`out/lists/ship18_pipeline_list.bin`, 94,228).
- 13:30 to 13:49, **console test 18, frame generation** (`run18`: NRO ac22da4b, `ac1_run18.toml`, the 52 shader files in the port's own `lsfg/Cache`; off until 13:39:45, then 30 x2 by the menu): no crash, no error. 28.0 to 30.0 real and 56 to 60 shown a second.
  - It costs 2.4 ms of GPU a real frame (1.25 the generator, 1.15 the two pictures shown) at stock clocks, handheld, light form, 1280x720, flow 1/4.
  - The heaviest places of the first half (30 to 32.9 ms of GPU without it) were not visited with it on: there it would not fit in 33.3 ms. The menu's help or the README should say so.
- The user on test 18: "Good, keep it". Frame generation is in the release, off by default; the installer page's step is on (`game.json` "lsfg").
- 13:51 to 15:01, story play on test 18's files with frame generation on, 30 x2 (`run_story2`, 70 min): 29.85 real and 59.70 shown a second (416 windows of 10 s; lowest 27.0 real, 34 under 29.5); GPU median 20.6 ms, 90 % 25.5, max 30.7; no error, no memory emergency.
- The pipeline list with this session and test 18's: 99,469 records, 5,241 new (`out/lists/ship19_pipeline_list.bin`).
- The installer: a full install at the 99 % level in Node, all files checked (181,357 variants, 486,814,833 bytes: 2,684 a variant, 5,527 s at low priority on 12 threads); the size estimates in the manifest corrected (311 and 464 MB). The page's steps in a browser: right for the whole game, a missing file, a short file, no default.xex and another default.xex; `Lossless.dll` gives the 52 files in 20 s.
- The menu's frame cap help no longer speaks of race tracks (1ae8b33d): in the next build.
- The predictor checked on play it had not seen (`out/lists/curve_17_19.txt`: the list to test 17 against the one with the two story sessions and test 18): the list itself had 89.4 % of the 2,993 stage variants, with the predicted ones at the release's cuts about 97 % (0.1925) and over 99 % (0.0395). The cuts stay. The prediction from the newest list: `out/lists/predicted_ship19.txt`.
- The installer in a browser (15:02 to 16:23, the default 95 % level): all 121,313 variants made in 4,794 s on 12 threads, 354,513,060 bytes (338 MB on the card: 2,922 a variant, so the 311 MB estimated from the 99 % level was too low; the predicted ones are smaller). Unpacked, every one is the same bytes as the Node install's (`out/play/cache_same.py`), the GLSL package too (21e823f3).
  - The test then stopped 3 GB into the zip: one connection to the local test server timed out (`net::ERR_CONNECTION_TIMED_OUT`; the test's own way of saving the zip, not the page's). Every file written before that has the right CRC. The test page now sends a dropped write again; a second run without the compile checks the movies and the whole zip.
- The second browser run (18:33 to 19:29, without the compile): the whole zip, 6,929,090,596 bytes, 40 entries, `check_zip.py` OK (37 game files right, the GLSL the reference's). The test server's connection dropped three times and each write was sent again.
  - The four Bink movies became H.265 in the browser: 302.3 to 130.3 MB (43 %). Unpacked (`out/play/unzxc.c`) and checked with `tools/bik_hevc_pack.py --check`: every byte outside the pictures the original's, all frames there, mean PSNR 40.6 / 40.9 / 48.6 / 49.1 dB. The intro's lowest is 31 dB in a few fast, noisy scenes (54 s, 90 s); side by side they look the same.
  - `check_zip.py` did not know the name `NAME.bik.hevc.lz4b`: added. The page's size for a level is from now on the real cache's (`test/full_node.mjs --reference` writes `card_bytes`).
  - The 50 Hz intro's four encodes took 696 s in that run, its near-twin's 59 s. By itself the same movie took 56.6, 56.4 and (a loop on the encoder's events instead of 1 ms timers, not kept: no gain) 48.5 s, the result the same each time: something else on the computer in those minutes, not found.
- 2026-12-30, 19:51 to 23:04, **the final files** (nothing published): console build 142e933d (61,058,587 bytes, version 1.0.0, PGO + LTO, `fixed_ctx_check` 0, no function without its counts), emulator build 1e0efcd2. Release lists from `ship19_pipeline_list.bin`: 123,816 variants at the 95 % level, 184,853 at 99 %.
  - Full installs in Node, every file checked (`check_zip.py` OK): 99 % 7,736,140,464 bytes, cache 487,182,239 (465 MB); 95 % 7,604,381,074 bytes, cache 355,422,849 (339 MB). 35 of the 99 % level's variants give the text of another one, so 184,818 programs. The 99 % level took 3,951 s to compile and the GLSL 2,798 s, at low priority: up to two hours in all.
  - The 95 % package in the emulator as a new player has it (`out/play/new_player.sh`: no save, no settings file): it writes the shipped `ac1.toml` at the first start; a new game from the title through the first scene and the walk in the Animus to the laboratory, 420 s, no crash, only the known `ResolvePath` line; 0 programs added to the 123,816; pictures right.
- 2026-12-31, 10:02 to 10:18, **console test 19, the final files** (`run19`: NRO 142e933d and the installer's own `deko3d_glsl.bin` 21e823f3 and `deko3d_shaders.bin` 42f4e29d, 95 % level; frame generation on): the user: "Test done, all fine". No crash, no memory emergency, 0 shaders compiled in 16 minutes. 29.86 fps mean in play (84 windows of 10 s, lowest 29.0, longest frame 76 ms), 29.81 with the start and the loading; GPU 20.4 ms at the median, 31.4 at most.
  - The index of the old shader file was refused and written again at the first start (4.95 s, once). These are the files to publish.
