# What is not exact in Assassin's Creed, by census

Step 1's census run of the porting prompt: `tools/cg13_census.ps1` on the PC build, `cg13_1` (2026-12-22, 420 s: title,
loading, the tutorial's memories, the laboratory, the Animus; unattended presses). Keys as in the prompt. Step 7 decides
the switches from these numbers. The cities are not in it: run it again there.

## CG-13: one flush mode (BLUR_FPCR_ONE_MODE): OFF for this game's Switch build

- 41 windows of 10 s, about 72,000 flush-mode switches a second. 39 windows met a denormal (at most 500 regions and 671
  any-mode cold paths a second).
- The scalar regions behind the sites are mostly in `sub_8283D748` (a sum of single floats before its first vector
  product; 78 %), the audio kernel `sub_828B51E8` (6 %) and `sub_82803A00` (1.5 %, floats loaded from its frame). None of
  the three was shown to matter.
- What decides it is the next section's count: 60,835 denormal singles went through plain float copies. An integer of up to
  2^23 carried in a float register looks like that, and the flush makes it 0. SpongeBob's census showed 6,043 of them, was
  judged harmless, and the Switch build then lost four of its five heroes. So the Switch folders are configured with
  `-DBLUR_FPCR_ONE_MODE=OFF`. The price is the `msr fpcr` of those 72,000 switches.
- Since 2026-12-26 the exact way is used instead: 37 functions whose scalar arithmetic stands between vector code are written in
  forms that give the same bits in either mode (`fp_any_mode_functions`, docs/ac1-any-mode.md). In the town the switches had cost
  3.2 to 3.7 ms of the game threads' time a frame.

## The relaxed floats and the float copies' flush

- Denormal singles through float copies: 60,835. The copies' flush (step 7 h) stays **off**.
- Single operations with an input that is not a single: 15,001 of 40.0 M; 322 within one ulp, 0 more, 0 NaN or infinite
  where the exact one is finite (step 7 g).
- Float compares with a NaN 2; vector max / min with a differing lane 1 of 9.7 M; no signalling NaN at a copy, no division
  by zero, no FPSCR write.

## The delta chain

- Delta layout guard: 32 clean looks (3,072 marked groups, 201 changed, every change marked), retired: d3d.h's layout holds.
- Recording from marks: 0 chunks changed without a mark in every window (`banjo_renut_tags_check` can go to 256).
- Fetch cache verify: 0 differ. Begin*Vertices draws checked on the render thread: 0 drawn with other shaders.
- `sasrt_gpu_skip_inert_draws`: 1,031-2,110 in 10 s, so it stays on. No `banjo_renut_stream_redeem` line.

## The calls

- r1 mirror 587 M calls, stack forwards 1.68 M, call reload forwards 0.95 M: 0 differences.
- Indirect calls: 6,486 sites, 81.9 % of the calls to their site's most frequent target. 331 sites promoted (75.0 % of the
  calls caught, 70 sites with two or three targets), 24 polymorphic sites without the cache word.

## The audio

All six channels are filled. The second half of step 5's check (audio_speaker_config = 1) is a run of its own.

## The threading keys (ports 401-404)

Handle lookups 11,364 a second (149 found the lock taken), critical-section waits 2,480, mutant waits 8, PulseEvent and
SignalObjectAndWait 0. Census fine for `kernel_handle_lookup_striped` and `kernel_critsec_direct_futex`; each goes on after
its own clean run.
