# The ultimate base this port is at

**NEWEST: f06d9eab** (base ports up to 2082). Before: 5c5e409a (up to 987), the base the port was made from (commit 4613e36b).

How: `docs/syncing-a-port-prompt.md`. The day by day account is in `docs/progress-log.md`.

## 5c5e409a -> f06d9eab (2026-12-29, branch `base-f06d9eab`)

### Commits

| Commit | What |
| --- | --- |
| 9c895ec8 | Ports 988 to 2079: 28 released Switch ports' fixes and optimisations, no render thread, new menu, TAA, CMAA2, FSR 3.1 |
| 1626d3d0 | Port 2080: the cycle counter leaves its own call table out of the comparison |
| f06d9eab | Ports 2081 and 2082, and Katamari 1.0.4's settings and profile |

All three taken, nothing left out but Katamari's own files (settings, profile, notes): `tools/ult_port_sync.py --one-step`: 575 files clean, 1,233 new, 50 in conflict, 13 by hand,
2 deleted, 693 skipped.

### What matters for this game

- No render thread (1800, `renut_direct`, on), and the draw's short ways around it (1600 to 1897, steady draws and state objects).
- A page the system would not map is served another way and reported (990): a second net under the freeze of console test 14 (the first is 2757d921).
- Guest memory away from the threads' own pages, "could freeze the console at some starts" (1300); transient faults tried again (1260, 1292).
- Spare and smaller command blocks (2026), the XMA cache's floor (2028), interlocked list pops (2040), cached read-back memory (1086).

### Conflicts, how they were resolved

The base's form with this game's part put back, unless named here.

| Where | Kept |
| --- | --- |
| `render/draw.cpp`: `ac1_render_keeps` | Bits 8 (a buffer's answer for every shader of its layout) and 16 (the spec answers by "a base index or none"). Bits 1, 2 and 4 went: steady draws and state objects keep more. Default 24, was 31 |
| `render/draw.cpp`: the glow's read-back | `ac1_readback_last_only`. The copy of each row to the stack went: port 1086 reads from cached memory |
| Transformers' `transformers_renut_tiled_strips`, `transformers_renut_level_textures`, `transformers_deko3d_files_folder` | Gone. No log of this game ever had a line of the first two |
| Kane & Lynch's `stfs_contiguous_fast`, `xam_content_create_outputs_now`, frame generation without its file, the neutral pad | The base's own versions of them (1010, 1014, 1023, 1114). The merge had left two of them in twice |
| `sdk/src/audio/xma_context.cpp`: `audio_xma_direct_decode` | The base's `renut_xma_direct_decode` |
| `tools/inline_save_rest.py` (from Transformers) | Gone. The base names it as the suspect behind Kane & Lynch's copy with a wrong r3 (1240); 596 calls here |
| `sdk/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp`: `ac1_lock_census_us` | Gone, a PC diagnostic that did its work. The base has `prototype_watch_critsec` and `renut_watch_critsec_sites` |
| `sdk/src/system/xobject.cpp`, `xboxkrnl_ob.cpp`: objects without a dispatch header found by their handle | Ours. The base has no form of it |
| `game_menu.cpp` | The base's new menu; this game's defaults: cap 30 on the Switch and 60 on the PC, 1024x576 in handheld mode, MSAA off |
| `ac1_keys.cpp` (the frame limiter) | The base's limiter; our debt rule, `HoldImages` and `CrowdFrame` |
| `hooks/device.cpp` | The base's; the hold of a picture is still read at every frame, so that a test schedule can change it |

Check for lines the merge dropped without a word: `out/play/lostlines.py` (outside git) lists every line this port had added to the base's files that is in no file any more. 948 of 17,828, read
one by one. One was a mistake: the call that hands `ac1_texel_step_memo` to the deko3d layer. The key was on by default, so only its "false" had stopped working. Put back.

### By hand (the per-XDK files)

`d3d.h`, `d3d_native.h`, `d3d_native_setters.h`, `d3d_native_state.cpp`, `hooks/device.cpp`, `draw.cpp`, `resource.cpp`, `state.cpp`, `shader.cpp`, `shader_order.h`, `banjo_hot_guest.cpp`,
`banjo_hand_natives.h`. This XDK (2.0.6274) has the device's fields from about 0x34A8 on 8 bytes further than Katamari's, from about 0x56F8 on 16 bytes. Places that needed this game's own value:

- `SwapParameters` 0x3538, the vertical blank's callback 0x4090 and count 0x4094, the present interval 0x350C.
- An occlusion query's state is the byte at +16 (`QueryForm::kByteAt16`), not the bit at +20.
- `AddRef` 8214EFE8 and `Release` 8213AC78 through `QuickHook`; the raw hook of `SetStreamSource` (821375D8) got its short way by hand.
- Katamari's hand natives stay out; `kNatives` is the base's 16 and this game's own.

### What the base's own tests found (python, 485 of them)

- `deko3d_words_test`: `aliasOf` stood twice in `plume_deko3d.h`, once from this port and once from port 1454, which moved it to the same place. One left.
- `steady_draw_test`: port 1600's short way for draws ends at an occlusion query's begin and end, but this game's queries come from its recorded buffers (`OcclusionReplayMarkLocked`), which did not end it.
  Now the replay ends it when the open query's state differs before the next draw (an END with the next object's BEGIN behind it moves nothing).
- Stand-ins and addresses of this game added to `spec_sizes_test`, `deko3d_retired_test`, `localize_batch1_test`, `frame_looks_test`, `peer_round_1212_test`, `steady_draw_test`.
- `ac1_sampler_native.cpp` (the two loops over the state setters) used `Device::SetWordsCompared`, which port 1404 took out: its replacement, `Device::SetWords`, takes 2 to 8 words, the loops' groups have up to 16.
  The old function is in that file now, unchanged.
- `OpCall` (a recorded draw): this port's `binding` (2026-12-26) and port 1183's `own_declaration` both stood in the four bytes before `state_key`: 72 bytes, a third line for every recorded draw. `own_declaration`
  (at most 4096) is half a word beside `primitive` now: 64 bytes.
- Not passing, and not before the sync either: `port_natives_test`, `hand_b16_test` (Katamari's own natives), `fnv_v11_ports_test`, `present_after_submit_test`, `pacing_tools_test` (this port's form of the
  present), `hot_layout_pgo_test` (three of the Xbox copies are also in `app/config/hot_functions.txt`: for the next optimised build).
- `ab_reports_apart_test` wants `log_file_writer = true` in the Switch's toml, as Katamari has it; here it stays false.
- Slow ones, each run to its end: `codegen_batch9_counts_test` (7 of 7, 439 s beside a build), `codegen_batch9_first_bytes_test` (5 of 5, three times; before that `test_faults_are_found` failed once in a run cut off after
  105 s with the computer fully loaded, cause not found), `member_writeback_check_test` ok.
- Not run for want of the compiler they ask for or a package: `log_statement_test`, `mods_folder_test` (mingw clang), `rex_decode_test` (unicorn).

### The generated code's checks (generated 2026-12-29, 139 steps)

- `hook_bypass_check` 0 bypassed (357 hooked addresses), `duplicate_hooks_test` ok, `cold_callers` 0, `list_pop` 0 (this game has no lock-free list pops), `check_inlined_args` 0 of 4,503.
- `copy_writeback_check` 0 of 1,083 copies, but not with the base's form of the tool, which named 24: it read a line with several branches (`if (a) { .. } else if (b) { .. goto .. }`) straight through, as if each
  branch had run before the next. This port's form:
  - follows each branch of such a line from the state in front of it, and the joined branches of batch 9 (`t5_0`, rules 1167, 1205c, 1211) from the state in front of their flag;
  - follows every case of a `switch` (only the first was) and ends a way at `__builtin_unreachable()` and `__builtin_trap()`;
  - knows a tiny callee's result given to the context and the local at once;
  - for what is left, proves that the callee writes the register on every way through it (`surely_written`: the whole tree, to a fixed point). Six copies: 82162DE0, 827E1B90, 82812970, 82846EF0, 82B27228, 82B274E0.
  Faults planted in 549 copies of the tree before the sync (one store taken out of each): the base's form names 449, this one 490, and none that only the base's names. To hand back to the base.
- `abi_breakers` 14 functions, the same 14 as before. (The tree before lists 254 more, only because the tool does not know the `REX_INL_SR(..)` calls `inline_save_rest.py` wrote.) `nonvolatile_clobber_scan`: the same as before.
- `leftover_addresses`: 6 of the base's addresses are the start of a function here. Five stand behind `KATAMARI_BANJO_ADDRESS_HOOKS` (0), the sixth is a declaration nobody calls (`banjo_d3d_native.h`, as before the sync).
- `prefetch_ahead`: 56 of the 58 places. The other two, 82802398 (0.18 % of the cycles in the PC's miss census) and 827E5578 (0.03 %), are the first load behind a label; the tool did not take them before the sync either.
- The first PC build makes the generator again, and a new generator makes the build generate the code again (`app/CMakeLists.txt`, `renut_codegen`): once, and not in the Switch builds, which have no such rule.
  Its result was the same, all 1,458 files; the checks above were repeated on it.

### Four faults of the base found here, to hand back

The first two are in the code generator's batch 9 as it stands at f06d9eab, so the base's other ports made from it may have the same wrong copies.

1. **A switch over several lines** (`case 0:` / `goto loc_X;`): `_flowvals` in `tools/batch9/q.py`, `q808.py`, `q842.py`, `q896.py` and `_sinkw` in `q842.py` took the first case's jump for the end of every way behind it.
   Registers became constants that they are not, and the page-card rule could name another page than the one written. This game: 167 of 1,083 copies have such a switch; the PC version crashed 5 s after its start
   (sub_82849318, three table looks at a wrong address). Mended with `_next_case`; `codegen_batch9_switch_lines_test.py` fails in 3 of 5 with the base's rules.
2. **`REX_BULK_FILL`, `REX_BULK_FILL_WORDS`** (`tools/batch9/z.py`, rules 2020 to 2029) wrote guest memory without `s.Note`. Only the PC's self-check is hurt: it neither undid nor compared those bytes, named a
   difference that was none (sub_829D5FF8) and crashed the unpacker. Both forms ask now; on the Switch `Note` is always true and no code. `tools/unrecorded_stores.py` finds such a macro.

3. **`rex/thread/event_word.h`** (port 1671): `Reset` and `TryTake` left their asm for a C label by `tbnz` / `tbz`, which reach 32 KB. This game's largest copy (sub_8226CE60, 88 KB of machine code) holds such a wait
   50 KB from its label: the link stopped with "conditional branch out of range" from an LTRANS part's assembler. `tst` and `b.ne` / `b.eq` now (1 MB), as the other asm jumps of the SDK. `event_word_asm_test.py` knows
   the new forms (111,360 cases ok); new `asm_goto_reach_test.py`. `out/play/branch_reach.py` (outside git) measures the branches of the assembler files a link with `-save-temps` leaves.

`tools/copy_writeback_check.py`'s better form (above) is for the base too.
4. **A constant declared twice in a shader text** (`plume_deko3d.cpp` parseSpecDefaults with port 1173's pass pcfgather, which declares 1315 ahead of the conversion pass's own declaration): the renderer put the `#define` twice into a variant's
   text, `tools/deko3d_variant_cache.py` once, so the keys differ and every such variant is compiled at run time although it is packaged. 5,411 of this game's 17,319 texts; of the 658 variants the emulator runs added to the finished
   file, 125 of the 192 in the logs had it; after the mend Jerusalem and Masyaf add none (the Kingdom 116, asked for by its settings file's old `banjo_deko3d_early_z = false`, not by the shipped settings). Mended in the renderer's parse (once, the last value), so the packaged file stays right. Test: `tools/tests/spec_defaults_once_test.py`.

### Shaders

uam made again (MSYS2's gcc). 300 of this game's 17,319 shaders, old uam against new: no failure, machine code 3,376,640 -> 3,098,368 bytes (-8.2 %), 295 shorter, none longer.

`switch_shaders.ps1` (20:41 to 23:08): 17,319 shaders, 0 failed, package 47,008,816 bytes (45,907 KB; 49,551,440 bytes before). 9,364 of the 17,319 texts are not the ones before the sync, so a console with the old
`deko3d_glsl.bin` and `deko3d_shaders.bin` needs both files anew with the synced NRO.

### Natives

`natives_find.py --xdk 2.0.6274`: 236 functions of this game are the same as one the library has a native for, 296 more are short ones to check by hand. Against the last console profile with samples (the walk
through Jerusalem, test 8's build), eight of the 236 not yet replaced have any samples among the 400 busiest functions, 1.0 % of all together:

| Function | All samples | What |
| --- | --- | --- |
| 828B8800 | 0.3 % | XAudio, a voice's gains under the lock |
| 828B05F0 | 0.2 % | XAudio, a voice category's volume |
| 82141E18 | 0.2 % | the game's VMX memset |
| 829D92B0, 828B9EB8, 828BA680, 828B0AA0 | 0.1 % each | LZX code lengths; XAudio glue |
| 829D89D8 | under 0.05 % | LZX, the first bytes of a block |

None put in: below the guide's gate (3.1). The next ones to count if a profile ever shows them: 82141E18 and 829D92B0 (loading).

### Training and builds

The base's rewrite left draw.cpp, textures.cpp and queued.cpp without the counts of the old profile, so the sync has a training of its own, in the emulator as the one before: two runs of 960 s in Masyaf with up to 108 people,
one without a render thread and one with it (`renut_direct` acts at the start only), merged. The final builds: 61.2 MB (emulator) and 61.1 MB (console), test 15's was 81 MB; `fixed_ctx_check` 0 bad of 53,742 functions; no
function of the three files without its counts. No compiler flag and no clock changed.

The console's shader set: 117,671 programs (test 15's 103,192), 435,061,248 bytes, from the new texts with the new uam and test 13's pipeline list.

### Keys

The base's defaults, and this game's own settings file as it was. Off or on by this game's own reasons: `RENUT_WMV3_DECODER` OFF (Bink movies). Looked at and left alone:

- `banjo_renut_resource_objects` stays on. **The base's steady draws and state objects hardly reach this game with it**: 13,700 of 236,000 draws in 10 s, because a draw replayed from a command buffer brings its textures' objects and
  `can` in FastDrawLocked refuses those. Off, 162,000 were steady or restated in one report, but `banjo_renut_fast_draw_verify` then names one draw a frame of two shader pairs (867AAC083840AEE5 / EEED016E1C1D5E2E and
  CAA9367B0081BEE0 / CBC53905432B3678: "FastDrawLocked did not draw it"), and the in-run A/B 45 in the emulator (17 pairs of halves with over 1,000 draws a frame) has the draws no cheaper: 14.8 us each on, 15.9 off (middle values).

### On the console (2026-12-30)

Each pair is 10 s windows at the same places (`out/play/near3.py`, 37 to 41 pairs in the Kingdom, 16 in a town); fps means.

| | Kingdom | windows under 29.5 | town | late frames over 45 ms |
|---|---|---|---|---|
| Test 15, before the sync | 29.93 / 29.92 | 1 | not visited | 89 in 23.6 min |
| Test 16, the sync with the base's defaults | 29.41 (test 15 there: 29.93) | 16 | 28.33 | 533 in 22.3 min |
| Test 17, the same build with `renut_direct = false` | 29.92 (test 15 there: 29.92) | 1 | 29.62 | 144 in 21.6 min, a town among them |

The sync stays, with a render thread: `renut_direct = false` is in `app/ac1_switch_defaults.toml` (built in from the next build on; the 660d073f build needs the line in its settings file). The drawing thread is what a frame waits for here.
Longest pause of the ground's building 297 ms (test 15: 321). Input to display 63.8 ms (65.7; 60.9 without a render thread). No freeze and no crash report in tests 15 to 17.
`renut_state_objects = 2` was not tried: it shortens the render thread's work, which no frame waits for (31.8 % of a core).

### Later

- The draws replayed from command buffers on the short ways (above): let `can` and the refill take a recording's texture objects, then the open occlusion queries (`SteadyMakeLocked`), each with its own key and the verify clean.
- `tools/native_bench/cycles.py` for this port's own natives (needs recorded calls of each; their gain was measured on the console when they went in).
- Run-ahead rules for `app/src/cpu/hot/prefetch_ahead.txt` (needs a recording of misses and a console A/B with `RENUT_RUNAHEAD_AB_POSTS`).
- The Arm forms of the native tests (`build_run_arm.py`, qemu).
