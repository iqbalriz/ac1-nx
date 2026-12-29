# Assassin's Creed port: notes

Title ID 555307D4, the USA / Europe disc, Rev 1 (media ID 15C1FA47, version 0.0.0.7). Started 2026-12-21 from
renut-ultimate's base (5c5e409a) with the base's `docs/porting-a-360-game-prompt.md`, as kanelynch-nx, transformers-nx
and spongebob-nx were. The game's files are never in this repository and are never distributed.

## Decisions (made without asking, as the request said)

- Short name `ac1`; SD folder `sdmc:/switch/ac1-nx`; the player's toml `ac1.toml`.
- NRO author Iqbalriz, version 1.0.0, the cover as the icon (git-ignored). Frame cap: 30 on the Switch with every picture held for two refreshes (`ac1_even_images`; the user's choice, 2026-12-27, after console test 7), 60 on the PC.
- The Switch tomls written as SpongeBob's: only the renderer, the pixel-identical keys and the release build's quiet
  keys. Another game's measured choice comes back only after this game's own census or A/B. SMAA off in both modes.

## The game

- One XEX, no title update and no DLC. Base 0x82000000, entry 0x828E4700, code 0x82130000-0x82BA58C4.
- XDK 2.0.6274, **D3D9LTCG** and XAUDLTCG: Direct3D functions are specialised to this game's calls.
- 22 `.forge` archives (LZX runs; `tools/ac1_forge.c` reads them) and 14 Bink files.
- **The streamed sounds are all XMA** (format tag 0x0165 in the `BAO` headers; the entries without a header are whole
  2,048-byte packets): counted over both kinds of archive (477 and 5,979 entries). So the installer has no Opus step.
- The shader scan (`tools/ac1_shader_scan.py`) finds **17,227** distinct shaders in the archives (4,672 vertex, 12,555
  pixel), far more than the earlier ports'.
- **The executable holds 91 more shaders** (101 containers from 0x8206E658 on; 16 vertex, 75 pixel), none of them in the
  archives: 17,318 in all. The first PC build (2026-12-22) lacked them. After a new image always scan it too:
  `tools/ac1_shader_scan.py --image out/renut_image.bin --out out/renut_shader_dump`.
- `tools/ac1_shader_records.py` finds the archives' 17,227 in 56 of the 443 runs that hold shaders (137 MB of the disc's
  files, 216 MB unpacked): what the web installer reads.
- Movies: 14 Bink files; four hold video (DemoIntro 100.8 s and UBI_LOGO 8.6 s, each at 29.97 fps and, in Pal50/, 25 fps;
  1280x720, 8 to 12 Mbit/s, four sound tracks), ten are two-frame stills (the notices, by language).
- `Data360_StreamedSounds1.forge` is a byte-identical copy of `Data360_StreamedSounds.forge` (469 MB). The game opens both
  names, so both are installed for now.
- A forge LZX chunk may end in an uncompressed block of odd length without the pad byte libmspack skips.

## Renut at this game's Direct3D (`tools/ac1_renut_remap.py`)

- **The device layout is Project Gotham Racing 4's** (`_refs/pgr4-nx`): Katamari's up to 13440, +8 from 13480 to 22248,
  BehaviorFlags +16 (22280), 22400 bytes. 67 of 70 moved values agree between pgr4-nx and Kane & Lynch's zones; the
  other three were read in this game's code and are pgr4-nx's.
- Guest data: render / sampler state tables 0x82C31A80 / 0x82C31F40, XDK qword 0x82C9E830, VdGlobalDevice's slot
  0x82000594, D3DCAPS9 0x820843F0, the full viewport 0x820008C0, the format table 0x820842E8, XPhysicalAlloc's flag
  0x82C9E9B4, the HiZ owner 0x82CAD510.
- The hooks come from Kane & Lynch's by signature, state tables, call pairs and by hand (`tools/ac1_hook_match.py`).
- **The title device is made in place.** The game inlines CreateDevice in its start-up (sub_82145FB0), so CDevice's
  initialiser (sub_82155E50) is hooked and Renut sets up the block the game allocated. The linked CreateDevice
  (sub_8214E890) only makes the five recording devices (DeviceType 2, sub_8282BC80).
- **Command buffers are used** (Begin / End / Run / SetCommandBufferPredication), with predicated tiling.
- **Constants the compiler folded** (the function no longer reads the register, and `tools/dead_ctx_defs.py` may then drop
  the caller's store) are written out in the hooks: SetStreamSource's offset, DrawIndexedVertices' base vertex, the GPR
  allocation's flags, Clear / ClearF's stencil, Resolve's level, slice and parameters, Swap's parameters.
- **Shader constants loaded by the GPU**: the game writes LOAD_ALU_CONSTANT packets for its bones (sub_827E1F08) and for
  pixel constants 96-99 (sub_8214F328). Renut runs no packets, so the hooks copy the constants into the device.
  Two things the Xbox's order gave for free have to be done by hand (`app/src/ac1_bones.cpp`): the game's own notes of the
  constants it set (its device object + 16) must learn of the copy, and bones another thread is still writing must be waited for.
- **Constants loaded once a tile** (sub_828288D8, c96-c99): the first tile's are kept (`ac1_first_tile_constants`), as all tiles are drawn in one go; c96 is the tile's corner, added to the pixel position by the soft sprites.
- **Glows of lamps and the sun** (sub_827C1F18, sub_827BB930 / sub_827BBC70) are drawn with no depth test, as bright as the share of a small square that is not hidden, by two occlusion queries: real counts, by the
  glow's own place for the query (`ac1_real_glow_tests`, needs renut_occlusion_real: deko3d only).
- Vertex declarations: the game's helper (sub_827AB0D8) is hooked; SetVertexDeclaration is inlined (device +11812).
- Occlusion queries: the state byte is at +16 in this XDK (1 ended, 2 begun), not bit 0x40 of +20. The game draws a depth
  pass with a query an object (sub_82136E80, r9 = 1), then leaves out of the main pass every object with 5 % or less of
  its samples passed (0x8206AD3C). See "Found on the first runs".
- Not linked or inlined: Present (the game calls Swap), AddRef / thread ownership, InsertCallback, DrawVertices,
  DrawIndexedVerticesUP, buffer creators and locks, the export pair.

## Found on the first runs (2026-12-22, PC)

The game boots, plays its movies, and runs from the title through a new game into the tutorial's areas.

1. **Two functions the code generation missed**, reached only through vtables: 0x828BCE00 and 0x828BCE08 ("Call to invalid
   or unregistered function" 1.3 s in). Registered by hand in `app/src/renut_branch_thunks.cpp` until the next full code
   generation takes them from `app/overrides.toml`.
2. **91 shaders in the executable** were not in the first shader set: a black picture.
3. **Pixel shaders created past the hook**: sub_827AACB0 has XGRegisterPixelShader inlined, so Renut never heard of the
   shaders: a white picture. It is hooked now (d3d/hooks/shader.cpp).
4. **The bones' constants were never read**: the device is one step further in (context +4, then +4).
5. **An empty main pass**: the game's D3DQuery_GetData ends by putting 1 over the samples passed when the device has no
   hardware (Flags1 bit 2, which Renut sets). 1 of 1,000 samples is under the 5 % above, so every object was hidden. The
   hook puts the answer back (KeepOcclusionAnswer). Any game that compares the count, not just "not 0", needs this.
6. **The recording threads share one ring** (RewindRing gives every device the same sink), so a hook that reads back what
   the game wrote there can read another thread's packet. sub_827E1F08's hook gives the call its own piece of the stack.

Not a fault: a band about 25 pixels wide at the right edge and 9 at the bottom in the tutorial. It is the game's double
vision (pixel shader 83ca8324b0bffdfb): a shifted copy blended in, with the border address mode, so black outside.

Diagnosing: RenderDoc 1.46 attaches to the PC program on Vulkan, but both ways of triggering a capture gave none. What
worked: `banjo_renut_diag_draw_log_s`, `banjo_renut_diag_skip_shaders`, and `banjo_renut_diag_show_texture` with a list.

`soak1` (300 s, unattended presses, 2026-12-22): title, the tutorial's memories, the laboratory's scene, the Animus and its
memory timeline. No crash, no missing function, no shader outside the set (17 captured at run time, all of them known).

## Calling convention (step 2; 2026-12-22)

- `tools/cc_entry_census.py`: 29,271 pointer-reached functions, "reading v0 or v32-v63 on entry (must be none): **none**".
- `tools/cc_exit_census.py`: 25,802 indirect call sites, 311 with an EXIT_DEAD register read after the call, all r0. Every
  reader (941 instructions) is `twi 31,r0,22`, the compiler's unconditional trap, whatever r0 holds. Value-independent: the
  exit ABI liveness stays on.
- Code pointers in data without a function (1,306 values): 26 follow a terminator; the two of the audio library above were
  functions, the other 24 point into function bodies (exception tables).

## Library natives (step 6, first look; 2026-12-22)

`tools/natives_find.py out/renut_image.bin --xdk 6274`: 531 matches, 236 of them instruction for instruction (169 with code
in PGR4's sdk header, 31 in the base's own). None is in yet.

## The frame of the renderer (2026-12-25)

One renderer object; sub_8282DED8 makes its stages, all reached through pointers (so `SetFunction` at the start is enough to
replace one, without code generation):

| Stage | Function | Draws in the captured town frame |
|---|---|---|
| FrameInit | 8282D8C8 (828301B0 clears the bit tables, 8282BFC0 chooses the job size) | |
| SplitNodes | 8283CA60 | |
| VisSetup | 8282DA58: the jobs of the test of what is hidden | 828 |
| VisRunAndShadowSetup | 8282DB18: runs them, makes the jobs of the four shadow maps | |
| ShadowRun x 4 | 8282DC28, DC30, DC38, DC40 | 95, 525, 215, 770 (maps 3, 2, 0, 1: up to 4 m, to 24, from 92 to 256, from 24 to 92) |
| MainSetup | 8282DCD0 | |
| MainRunAndFinalize | 8282DDB0 | 879 + 176 |
| the HUD | | 181 |

- 8282C068 cuts a list into jobs of 32 (shadows, most of the picture), 64 or 128 objects, times renderer + 0x2A08; 8282C370 is
  a job: a command buffer begun, some 300 state calls (821334D0), the draws, the buffer ended.
- The view at renderer + 0x1C64 holds nothing of use until the byte at renderer + 0x110 is set.
- The crowd: 82521EB8 gives the density of passers-by (reached by its vtable only), 82521A20 the placed groups; the limit for all
  (120) is at [82CB7E1C] + 0x28; a herder's people are the word at + 0x1C, shifted right by 18.

## Threads, loading and the autosave (2026-12-27)

- "Main XThread" sleeps the whole session. The game's main loop is a task like the others on TaskThread1 to 5: 828705C8 takes tasks, 82172030
  and 82176278 run one (82172030 with the task object's own lock held, so a long hold of that lock in a census of the locks (`prototype_watch_critsec`) is
  only a long task). A frame's last task: 827A8AF0 > 827D2508 > 827D3F60 (drawing) and 827D1250 (the end of the frame).
- The thread "Loading": 828445F0 > 82844138 > 82843060 > 82841768. "Gear::AsynchDevice" (828FC638) reads the files. What a frame does itself for a new
  district is the task 821747C8 (> 8213F1F8 > 8213FC70 > 8213FCF8: buffers made and freed).
- The GPU memory has a manager, [82CB7DDC]; its first word is its lock. 827D2E48 makes a texture under it: gets a block, unpacks into it
  (829E42A0, 82 functions, no static memory written), copies into a smaller block if there was more than needed. 827D1250 moves one block a frame into a gap
  (821489B8). `app/src/ac1_textures.cpp` lets the lock go while 829E42A0 works.
- The autosave: 8289CEE8, a step a frame, each waiting for the overlapped of the one before: XamContentCreate, CreateFile, one WriteFile of 307,200 bytes
  (8289D468 asks for its end), flush, CloseHandle, XamContentClose. It passes no disposition or license mask pointer. About every five minutes on foot,
  and some 25 s after a save is loaded.
- Critical sections: 82130748 enters, 821307E0 leaves; 828EB838 is WaitForSingleObjectEx.

## The cities, the save and the archives (2026-12-27)

Every town test up to 2026-12-27, on the console, in the emulator and on the PC, was in **Masyaf** (the archive read is `Data360_Masyaf.forge`), the
Assassins' own town; earlier notes said Damascus. The big cities are Damascus, Acre and Jerusalem.

- **The save** (`assassin.dat`, 307,200 bytes, big-endian, nothing found that checks it): the world's file id three times from 0x3B2, the player's
  matrix at 0x3D7, his place at 0x407 (three floats). Worlds: Masyaf 18E63FF1, Damascus 1A0D49D6, Acre 1A394504, Jerusalem 1AB6F345, Arsuf 1ED8758C, the
  Kingdom 1BCB96C4. With another id in all three the game starts in that world. For the three big cities it leaves the place out and starts in the
  Assassins' bureau there. The story stays where it was, so a city's mission blocks are not loaded.
- **The player**: [[82CBAAC0]] is his entity (class 820862E8), its matrix at +0x10, his place at +0x40. Written there every few milliseconds for 6 to 12 s,
  until the streets around are loaded, he stays there afterwards. `ac1_set_at` does it (`go=x,y,z,seconds`; `turn=seconds` leads the camera around).
- **The archives** (`.forge`, "scimitar", version 25, little-endian): the data header at 0x416, 16 bytes an entry of the index (offset 64, id 32, size 32),
  188 bytes an entry of the names (the name at +44); a file's data has a header of 440 bytes ("FILEDATA" and the name) that the size leaves out.
  An entity in the unpacked data: its name with the length before it, its id, the class 0984415E, 16 floats (the last row its place).
- **Named places**: each world's `*_MultiWorld_DataBlock` has the developers' own points. Those at a gate or on the way out lead into the Kingdom
  (Damascus Exit_01, Multi_05; Acre Multi_10; Jerusalem Exit_01, Multi_05, Multi_10, Multi_15). Busy ones: Jerusalem Multi_01 (94.8, 139.4, 2.0), Multi_09
  (48.8, 72.1, 2.0), Multi_11 (117.0, 185.6, 4.0), Multi_12 (69.5, 68.7, 2.0), Multi_13 (142.2, 225.3, 14.0); Acre Multi_04 (10.1, 88.9, 10.0), Multi_08
  (-59.8, 119.6, 14.0), Multi_02 (-49.9, 102.3, 13.0); Damascus Multi_04 (-144.5, 42.5, 8.0), Multi_03 (-102.1, -20.4, 19.9).
- `renut_occlusion_real` works with the Switch's renderer only: the PC draws every object the game asks about, about a third more at the start of
  Masyaf (3,270 draws against 2,460 on the console with the same settings and the full crowd). Compare places on the PC with one another, not with the console.
