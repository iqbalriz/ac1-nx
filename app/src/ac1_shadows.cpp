// ac1-nx (2026-12-25): work of the renderer done in turns instead of at every frame, two options, both off:
// 1. the two far shadow maps, each drawn every second frame or less often (ac1_far_shadows_every, a picture change);
// 2. the test of what is hidden, every second frame or less often (ac1_hidden_test_every).
// With both at 3 every frame has one of the three: far map 1 (770 draws in the captured frame), the test (828), far map 0
// (215); with both at 2, map 1 in the one frame, the test and map 0 in the other.
//
// 1. The far shadow maps
//
// The renderer draws the sun's shadows into one 4096x1024 texture, four maps side by side, every frame. They are squares
// around the camera: map 0 (x = 0) counts from 92 to 256 m, map 1 (1024) from 24 to 92 m, map 2 (2048) from 4 to 24 m, map 3
// (3072) up to 4 m. In a captured frame of Damascus the four are 1,605 of 3,689 draws, the two far ones 985 of them.
//
// Why a far map can be kept: the maps' texels are fixed to the world (the game moves a map by whole texels), so for all
// that stands still the next frame's map is the same but for where it lies. That is a shift, and the shaders take one per
// map: they multiply the place seen from the light (one matrix for all maps, the camera at its origin) with the map's
// scale and add its offset. So a kept map gets the offset it was drawn with plus scale x (its frame's origin - this
// frame's), exact but for rounding. The depth has one origin for all maps; it is held still here (all maps are drawn and
// read with the held one, and it follows the camera only when 4 m are between them; both far maps are drawn again then).
// What is left of a difference: the shadow of something that moves, 24 m away or more, is that of the frame before.
//
// The game leaves out of a map what throws no shadow into the picture (0x827D8428: the object's box, swept along the light,
// against the planes of the view), so a kept map can lack shadows in what a turn of the camera has just brought into the
// picture. Both maps are drawn while it turns fast (kFarthestTurn between a map's frame and this one, by the view's planes).
//
// Measured on the PC (Damascus, half the crowd, both ways side by side, 54 people each): 3,815 -> 3,341 draws, 155.2 ->
// 147.2 ms of CPU time a frame, 32.7 -> 28.6 ms of GPU time. Over 700 frames of walking the kept maps were read within
// 0.0002 texels and 0.06 mm of depth of where they had been drawn.
//
// Leaving out more casters with the same picture gains nothing: with the sweeps cut where they fall below everything in the
// picture, 0 of 1,181 fell away in that frame (ac1_casters_at_s; the terrain's pieces lie under all of it).
//
// 2. The test of what is hidden
//
// Before the shadows the renderer draws the objects in view once into a depth buffer of the picture's size (up to 300 as
// they are, a box for each other one), with an occlusion query around each. The buffer is thrown away; the main pass then
// leaves out every object whose query counted nearly no samples (0x82136E80 with mode 2). In a captured frame of Damascus
// the test is 828 of 3,688 draws, and saves 959 of the main pass's 2,014.
// The renderer here answers each query with the object's newest count, a frame or two old, and not older than 4 frames; an
// object without one counts as visible (d3d/hooks/state.cpp). So the test can be left out of a frame, and the main pass gets
// the counts from before: what comes out from behind something appears a frame later at most (for "every second frame").
// It is not left out when the camera has moved more than half a metre since the last one (a cut, a fall).
// How: the game has a switch for it, the renderer's byte +0x109, set anew at every frame start. It is off here for the two
// stages alone, so the main pass (its mode at +0x10C, made at the same time) still asks for the counts.
// - 0x8282DA58 "VisSetup" makes the test's drawing jobs; its job group (+0x31BC the jobs, +0x31C0 their number, +0x31C4 those
//   left, +0x31C8 and +0x31C9 its state) is made empty here, as the stage itself makes it with nothing in view.
// - 0x8282DB18, the shadow setup below, runs their command buffers first (0x8282CC10, which also counts the run at +0x1C54).
// - The main pass finds an object's query in a map by the object's number (+0x292C, 8,192 numbers of 2 bytes: the job << 13
//   and the place in the job's +0x28F0 list), which each test fills in for what is in view and which the game never clears.
//   Something that came into view after the last test had whatever was in that memory (a crash when Damascus loaded), so the
//   map is cleared once: 0 is the first job's first query, and the object, without a count of its own, is visible.
//
// 3. The size of a drawing job (ac1_job_size; exact)
//
// The renderer cuts its lists into jobs of 32 objects (the shadows, most of the picture), 64 or 128 (the test's boxes), times
// +0x2A08: 1, and 2 when the command buffers of a frame took more than 4 MB, until they take less than 3 (0x8282BFC0, in the
// first stage here). Each job begins with some 300 calls that set every state (0x821334D0), a command buffer's begin and end
// around it, and the renderer here copies the whole state for a buffer's first draw. Larger jobs draw the same in the same
// order. Only the shadows' and the picture's jobs, made after the first stage: the test of what is hidden keeps the game's
// size, for each of the five recording threads has 1,536 queries (0x8282BC80) and nothing checks that.
//
// The stages of the renderer (0x8282DED8 makes them) reach their functions through pointers, so the function table is
// enough: no code generation.
// - 0x8282DB18 "VisRunAndShadowSetup" makes each map's list of drawing jobs from the objects the map sees (their number at
//   +0x470 + 0x78 i): with none, no job. The job group's count is at +0x3270 + 0xB0 i.
// - 0x8282DC28, 0x8282DC30 "ShadowRun" of maps 0 and 1: run the map's command buffers, copy the map into the texture and
//   clear the depth buffer for the next: left out for a kept map, the depth buffer is clean then.
// What a map means is in the object at the renderer's +0xDC: +0x40 the matrix (its last row is the origin), +0x90 and +0xA0
// the scales, +0xB0 and +0xC0 the offsets, +0xD0 and +0xE0 the distances from and to which a map counts, +0xF0 + 64 i the
// matrix map i is drawn with. 0x82136318 hands them to the shaders in every drawing job of the picture. The view is at the
// renderer's +0x1C64: +0xC0 its six planes, a normal and a distance each.
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

REXCVAR_DEFINE_INT32(ac1_far_shadows_every, 1, "Assassin's Creed",
                     "NOT exact unless 1: each of the two shadow maps for what is more than 24 m away is drawn every so many "
                     "frames, in turns (a kept one is read where it belongs, so nothing that stands still changes; the "
                     "shadow of something that moves out there is a frame old or more; both are drawn while the camera "
                     "turns fast). Fewer draws: less CPU and GPU work. At once")
    .range(1, 4);
REXCVAR_DEFINE_INT32(ac1_hidden_test_every, 1, "Assassin's Creed",
                     "NOT exact unless 1: the game's test of what is hidden behind something (it draws all in view an extra "
                     "time for it) runs every so many frames; in between the last answers hold, so what comes out from "
                     "behind something can appear a frame later per frame left out. Fewer draws: less CPU and GPU work. "
                     "At once")
    .range(1, 4);
REXCVAR_DEFINE_INT32(ac1_job_size, 1, "Assassin's Creed",
                     "The drawing jobs of the shadows and of the picture hold this many times the game's own 32 or 64 objects "
                     "(1: the game's choice, which is 2 in frames with much to draw). Exact: the same draws in the same "
                     "order, with fewer state resets, but less to share out between the threads. At once")
    .range(1, 8);
REXCVAR_DEFINE_INT32(ac1_far_shadows_hold_from_s, 0, "Assassin's Creed",
                     "Diagnostic of ac1_far_shadows_every: from this many seconds after the start the far maps are not drawn "
                     "again at all, whatever the camera does (a mistake in where they are read would show). 0: off");
REXCVAR_DEFINE_INT32(ac1_far_shadows_hold_s, 20, "Assassin's Creed", "ac1_far_shadows_hold_from_s: for how many seconds");
REXCVAR_DEFINE_INT32(ac1_shadow_log_from_s, 0, "Assassin's Creed",
                     "Diagnostic: from this many seconds after the start, the shadow maps' numbers of each frame go to "
                     "ac1_shadows.bin in the program's folder. 0: off");
REXCVAR_DEFINE_INT32(ac1_shadow_log_frames, 600, "Assassin's Creed", "ac1_shadow_log_from_s: how many frames");
REXCVAR_DEFINE_INT32(ac1_casters_at_s, 0, "Assassin's Creed",
                     "Diagnostic: this many seconds after the start, one frame's visible objects and shadow casters go to "
                     "ac1_casters.bin in the program's folder. 0: off");

REX_EXTERN(sub_8282DA58);
REX_EXTERN(sub_8282DB18);
REX_EXTERN(sub_8282DC28);
REX_EXTERN(sub_8282DC30);

namespace ac1 {
void ScheduleFrame(const float (&eye)[3]);  // ac1_schedule.cpp
}

namespace {

constexpr uint32_t kHiddenSetup = 0x8282DA58, kSetup = 0x8282DB18, kRun0 = 0x8282DC28, kRun1 = 0x8282DC30;
constexpr uint32_t kFarMaps = 2;         // maps 0 and 1
constexpr float kFarthestShift = 0.5f;   // metres: map 1 reaches 0.68 m further than it counts, map 0 2 m
constexpr float kFarthestDepth = 4.0f;   // metres between the held depth origin and the camera's
constexpr float kFarthestTurn = 0.99939f;  // the cosine of 2 degrees
constexpr double kOldest = 0.25;         // seconds
constexpr float kFarthestStep = 0.5f;    // metres of the camera between two tests of what is hidden

using Clock = std::chrono::steady_clock;
const auto g_start = Clock::now();

uint32_t Load(const uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<uint32_t>(base + address); }
void Store(uint8_t* base, uint32_t address, uint32_t value) { rex::memory::store_and_swap<uint32_t>(base + address, value); }
float LoadF(const uint8_t* base, uint32_t address) { return std::bit_cast<float>(Load(base, address)); }

struct Map {
  bool drawn = false;           // the texture holds it, drawn with:
  std::array<float, 2> origin;  // the matrix's origin, x and y
  std::array<float, 2> offset;
  std::array<float, 18> planes;  // the normals of the view's planes
  Clock::time_point when;
};

struct Written {
  uint32_t address, own, put;
};

struct State {
  uint32_t data = 0;
  std::array<uint32_t, 9 + 8> fixed;  // the matrix's directions and the maps' scales: with others nothing is kept
  bool held = false;
  float depth = 0;  // the depth origin held
  std::array<Map, kFarMaps> maps;
  std::array<Written, 9> written;  // the numbers of the game this file wrote over
  uint32_t written_count = 0;
  uint64_t drawn = 0, kept = 0, turned = 0;
  Clock::time_point report;
};
State g;  // one renderer, its setup stage once a frame
std::atomic<bool> g_keep[kFarMaps];
uint32_t g_frame = 0;  // the renderer's frames, counted by its first stage here

struct Hidden {
  bool ran = false;  // a test before this frame, made with:
  std::array<float, 3> eye;
  Clock::time_point when;
  uint32_t since = 0;  // the frames without one since
  bool skip = false;   // this frame's
  uint32_t map = 0;    // the game's map from an object's number to its query, once cleared
  uint64_t tests = 0, skipped = 0;
  Clock::time_point report;
};
Hidden h;

void Write(uint8_t* base, uint32_t address, float value) {
  const uint32_t put = std::bit_cast<uint32_t>(value);
  g.written[g.written_count++] = {address, Load(base, address), put};
  Store(base, address, put);
}

// The game's own numbers back, if the game did not write them again since.
void Restore(uint8_t* base) {
  bool still = true;
  for (uint32_t i = 0; i < g.written_count; ++i)
    still &= Load(base, g.written[i].address) == g.written[i].put;
  for (uint32_t i = 0; still && i < g.written_count; ++i)
    Store(base, g.written[i].address, g.written[i].own);
  g.written_count = 0;
}

// Whether a plane of the view points more than kFarthestTurn elsewhere: a turn of the camera, a cut, another zoom.
bool Turned(const std::array<float, 18>& a, const std::array<float, 18>& b) {
  for (uint32_t i = 0; i < 18; i += 3)
    if (!(a[i] * b[i] + a[i + 1] * b[i + 1] + a[i + 2] * b[i + 2] > kFarthestTurn))
      return true;
  return false;
}

void Decide(uint8_t* base, uint32_t renderer) {
  const auto now = Clock::now();
  const uint32_t data = Load(base, renderer + 0xDC), view = Load(base, renderer + 0x1C64);
  g_keep[0] = g_keep[1] = false;
  Restore(base);
  const uint32_t every = uint32_t(REXCVAR_GET(ac1_far_shadows_every));
  if (!data || !view || every <= 1 || !base[renderer + 0x101] || !base[renderer + 0x110]) {
    g.held = false;
    g.maps = {};
    g.data = data;
    return;
  }
  const auto hold_from = std::chrono::seconds(REXCVAR_GET(ac1_far_shadows_hold_from_s));
  const bool hold = hold_from.count() > 0 && now - g_start > hold_from &&
                    now - g_start < hold_from + std::chrono::seconds(REXCVAR_GET(ac1_far_shadows_hold_s));
  std::array<uint32_t, 9 + 8> fixed;
  for (uint32_t i = 0; i < 9; ++i)
    fixed[i] = Load(base, data + 0x40 + 0x10 * (i / 3) + 4 * (i % 3));
  for (uint32_t i = 0; i < 8; ++i)
    fixed[9 + i] = Load(base, data + 0x90 + 4 * i);
  const std::array<float, 3> origin{LoadF(base, data + 0x70), LoadF(base, data + 0x74), LoadF(base, data + 0x78)};
  if (data != g.data || fixed != g.fixed || !g.held || (!hold && std::abs(origin[2] - g.depth) > kFarthestDepth)) {
    g.maps = {};
    g.data = data;
    g.fixed = fixed;
    g.depth = origin[2];
    g.held = true;
  }
  if (g.depth != origin[2]) {  // the matrix's and that of the four the maps are drawn with
    Write(base, data + 0x78, g.depth);
    for (uint32_t i = 0; i < 4; ++i)
      Write(base, data + 0xF0 + 0x40 * i + 0x38, LoadF(base, data + 0xF0 + 0x40 * i + 0x38) + (g.depth - origin[2]));
  }

  std::array<float, 18> planes;
  for (uint32_t i = 0; i < 18; ++i)
    planes[i] = LoadF(base, view + 0xC0 + 0x10 * (i / 3) + 4 * (i % 3));
  for (uint32_t i = 0; i < kFarMaps; ++i) {
    Map& m = g.maps[i];
    const bool turn = g_frame % every == (i == 1 ? 0 : every - 1);
    const std::array<float, 2> shift{m.origin[0] - origin[0], m.origin[1] - origin[1]};
    const bool recent = std::abs(shift[0]) < kFarthestShift && std::abs(shift[1]) < kFarthestShift &&
                        std::chrono::duration<double>(now - m.when).count() < kOldest;
    const bool turned = m.drawn && Turned(m.planes, planes);
    g.turned += !turn && recent && turned;
    if (m.drawn && (hold || (!turn && recent && !turned))) {
      Write(base, data + 0xB0 + 4 * i, m.offset[0] + LoadF(base, data + 0x90 + 4 * i) * shift[0]);
      Write(base, data + 0xC0 + 4 * i, m.offset[1] + LoadF(base, data + 0xA0 + 4 * i) * shift[1]);
      Store(base, renderer + 0x470 + 0x78 * i, 0u);
      g_keep[i] = true;
      ++g.kept;
    } else {
      m.drawn = true;
      m.origin = {origin[0], origin[1]};
      m.offset = {LoadF(base, data + 0xB0 + 4 * i), LoadF(base, data + 0xC0 + 4 * i)};
      m.planes = planes;
      m.when = now;
      ++g.drawn;
    }
  }
  if (now - g.report > std::chrono::seconds(10)) {
    if (g.report != Clock::time_point{})
      REXLOG_INFO("[ac1] far shadow maps: {} drawn ({} of them because the camera turned), {} kept in 10 s; origin {:.2f} "
                  "{:.2f} {:.2f}, depth held at {:.2f}",
                  g.drawn, g.turned, g.kept, origin[0], origin[1], origin[2], g.depth);
    g.report = now;
    g.drawn = g.kept = g.turned = 0;
  }
}

// Whether this frame goes without the test of what is hidden.
bool SkipHiddenTest(uint8_t* base, uint32_t renderer) {
  const uint32_t every = uint32_t(REXCVAR_GET(ac1_hidden_test_every)), view = Load(base, renderer + 0x1C64);
  if (every <= 1 || !view || !base[renderer + 0x110] || !base[renderer + 0x109]) {
    h.ran = false;
    return false;
  }
  if (const uint32_t map = Load(base, renderer + 0x292C); map != h.map) {
    if (map)
      std::memset(base + map, 0, 0x2000 * 2);
    h.map = map;
    h.ran = false;
  }
  const auto now = Clock::now();
  std::array<float, 3> eye;
  float step = 0;
  for (uint32_t i = 0; i < 3; ++i) {
    eye[i] = LoadF(base, view + 0x70 + 4 * i);
    step += (eye[i] - h.eye[i]) * (eye[i] - h.eye[i]);
  }
  const bool turn = g_frame % every == 1;
  const bool skip = h.ran && !turn && h.since + 1 < every && step < kFarthestStep * kFarthestStep &&
                    std::chrono::duration<double>(now - h.when).count() < kOldest;
  if (skip) {
    ++h.since;
    ++h.skipped;
  } else {
    h.ran = true;
    h.since = 0;
    h.eye = eye;
    h.when = now;
    ++h.tests;
  }
  if (now - h.report > std::chrono::seconds(10)) {
    if (h.report != Clock::time_point{})
      REXLOG_INFO("[ac1] the test of what is hidden: made in {} frames, left out in {} in 10 s; the eye at {:.2f} {:.2f} {:.2f}",
                  h.tests, h.skipped, eye[0], eye[1], eye[2]);
    h.report = now;
    h.tests = h.skipped = 0;
  }
  return skip;
}

#pragma pack(push, 4)
struct Record {
  double seconds;
  uint32_t renderer, data;
  uint32_t jobs[4];
  uint32_t flags;
  uint32_t words[272];  // the object's first 0x440 bytes
  uint32_t seen[4];     // the objects each map saw
  uint32_t rewritten;   // words of it the game itself changed during its setup stage
};
#pragma pack(pop)

void Log(uint8_t* base, uint32_t renderer, const uint32_t (&seen)[4], const std::array<uint32_t, 272>& before) {
  static std::FILE* file = nullptr;
  static int left = REXCVAR_GET(ac1_shadow_log_frames);
  const double now = std::chrono::duration<double>(Clock::now() - g_start).count();
  if (left <= 0 || now < REXCVAR_GET(ac1_shadow_log_from_s))
    return;
  if (!file && !(file = std::fopen("ac1_shadows.bin", "wb"))) {
    left = 0;
    return;
  }
  Record r{};
  r.seconds = now;
  r.renderer = renderer;
  r.data = Load(base, renderer + 0xDC);
  r.flags = uint32_t(base[renderer + 0x101]) | uint32_t(base[renderer + 0x109]) << 8 |
            uint32_t(base[renderer + 0x110]) << 16 | uint32_t(g_keep[0]) << 24 | uint32_t(g_keep[1]) << 25;
  for (uint32_t i = 0; i < 4; ++i) {
    r.jobs[i] = Load(base, renderer + 0x3270 + 0xB0 * i);
    r.seen[i] = seen[i];
  }
  if (r.data)
    for (uint32_t i = 0; i < 272; ++i) {
      r.words[i] = Load(base, r.data + 4 * i);
      r.rewritten += r.words[i] != before[i];
    }
  std::fwrite(&r, sizeof(r), 1, file);
  if (--left == 0) {
    std::fclose(file);
    file = nullptr;
    REXLOG_INFO("[ac1] ac1_shadows.bin is written");
  }
}

// One frame's lists as they are in the game's memory: the view (+0x1C64 of the renderer: the planes of its frustum, of
// the shadow maps', the light's direction, the eye), the shadow object, then the 8 view sets of 6 lists at +0x28C (sets 4
// to 7: the shadow maps), each a count and per entry its 12 bytes and the first 0xB0 bytes of its object.
void LogCasters(uint8_t* base, uint32_t renderer) {
  static bool done = false;
  if (done || Clock::now() - g_start < std::chrono::seconds(REXCVAR_GET(ac1_casters_at_s)))
    return;
  done = true;
  std::FILE* file = std::fopen("ac1_casters.bin", "wb");
  if (!file)
    return;
  std::fwrite(base + Load(base, renderer + 0x1C64), 0x300, 1, file);
  std::fwrite(base + Load(base, renderer + 0xDC), 0x440, 1, file);
  for (uint32_t set = 0; set < 8; ++set)
    for (uint32_t list = 0; list < 6; ++list) {
      const uint32_t at = renderer + 0x28C + 0x78 * set + 0x14 * list;
      const uint32_t entries = Load(base, at), count = Load(base, at + 4);
      std::fwrite(base + at + 4, 4, 1, file);
      for (uint32_t i = 0; i < count; ++i) {
        std::fwrite(base + entries + 12 * i, 12, 1, file);
        std::fwrite(base + Load(base, entries + 12 * i), 0xB0, 1, file);
      }
    }
  std::fclose(file);
  REXLOG_INFO("[ac1] ac1_casters.bin is written");
}

REX_FUNC(Ac1HiddenSetup) {
  const uint32_t renderer = ctx.r3.u32;
  ++g_frame;
  if (const uint32_t view = base[renderer + 0x110] ? Load(base, renderer + 0x1C64) : 0)  // not made yet at the first frames
    ac1::ScheduleFrame({LoadF(base, view + 0x70), LoadF(base, view + 0x74), LoadF(base, view + 0x78)});
  static uint32_t game_size = 0;  // +0x2A08 as the game left it, while ac1_job_size has raised it
  if (game_size)
    Store(base, renderer + 0x2A08, game_size);
  h.skip = SkipHiddenTest(base, renderer);
  if (!h.skip) {
    sub_8282DA58(ctx, base);
  } else {
    const uint8_t on = base[renderer + 0x109];
    base[renderer + 0x109] = 0;
    sub_8282DA58(ctx, base);
    base[renderer + 0x109] = on;
    base[renderer + 0x31C8] = base[renderer + 0x31C9] = 0;
    Store(base, renderer + 0x31BC, Load(base, renderer + 0x36B8));
    Store(base, renderer + 0x31C0, 0u);
    Store(base, renderer + 0x31C4, 0u);
  }
  const uint32_t times = uint32_t(REXCVAR_GET(ac1_job_size)), size = Load(base, renderer + 0x2A08);
  game_size = times > size ? size : 0;
  if (game_size)
    Store(base, renderer + 0x2A08, times);
}

REX_FUNC(Ac1ShadowSetup) {
  const uint32_t renderer = ctx.r3.u32;
  uint32_t seen[4];
  for (uint32_t i = 0; i < 4; ++i)
    seen[i] = Load(base, renderer + 0x470 + 0x78 * i);
  if (REXCVAR_GET(ac1_casters_at_s) > 0)
    LogCasters(base, renderer);
  Decide(base, renderer);
  const bool log = REXCVAR_GET(ac1_shadow_log_from_s) > 0;
  std::array<uint32_t, 272> before{};
  if (const uint32_t data = Load(base, renderer + 0xDC); log && data)
    for (uint32_t i = 0; i < 272; ++i)
      before[i] = Load(base, data + 4 * i);
  if (h.skip) {
    const uint8_t on = base[renderer + 0x109];
    base[renderer + 0x109] = 0;
    Store(base, renderer + 0x1C54, Load(base, renderer + 0x1C54) + 1);
    sub_8282DB18(ctx, base);
    base[renderer + 0x109] = on;
  } else {
    sub_8282DB18(ctx, base);
  }
  if (log)
    Log(base, renderer, seen, before);
}

REX_FUNC(Ac1ShadowRun0) {
  if (!g_keep[0])
    sub_8282DC28(ctx, base);
}

REX_FUNC(Ac1ShadowRun1) {
  if (!g_keep[1])
    sub_8282DC30(ctx, base);
}

}  // namespace

namespace ac1 {

void RegisterShadows() {
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory || !memory->SetFunction(kHiddenSetup, Ac1HiddenSetup) || !memory->SetFunction(kSetup, Ac1ShadowSetup) ||
      !memory->SetFunction(kRun0, Ac1ShadowRun0) || !memory->SetFunction(kRun1, Ac1ShadowRun1))
    REXLOG_WARN("[ac1] ac1_far_shadows_every, ac1_hidden_test_every: the game's functions could not be replaced");
}

}  // namespace ac1
