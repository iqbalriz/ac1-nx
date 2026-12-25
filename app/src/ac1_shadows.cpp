// ac1-nx (2026-12-25): the two far shadow maps, each drawn every second frame (ac1_far_shadows_half, a picture change, off).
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

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

REXCVAR_DEFINE_BOOL(ac1_far_shadows_half, false, "Assassin's Creed",
                    "NOT exact: the two shadow maps for what is more than 24 m away are drawn in turns, each every second "
                    "frame (a kept one is read where it belongs, so nothing that stands still changes; the shadow of "
                    "something that moves out there is one frame old; both are drawn while the camera turns fast). Fewer "
                    "draws: less CPU and GPU work. At once");
REXCVAR_DEFINE_INT32(ac1_far_shadows_hold_from_s, 0, "Assassin's Creed",
                     "Diagnostic of ac1_far_shadows_half: from this many seconds after the start the far maps are not drawn "
                     "again at all, whatever the camera does (a mistake in where they are read would show). 0: off");
REXCVAR_DEFINE_INT32(ac1_far_shadows_hold_s, 20, "Assassin's Creed", "ac1_far_shadows_hold_from_s: for how many seconds");
REXCVAR_DEFINE_INT32(ac1_shadow_log_from_s, 0, "Assassin's Creed",
                     "Diagnostic: from this many seconds after the start, the shadow maps' numbers of each frame go to "
                     "ac1_shadows.bin in the program's folder. 0: off");
REXCVAR_DEFINE_INT32(ac1_shadow_log_frames, 600, "Assassin's Creed", "ac1_shadow_log_from_s: how many frames");
REXCVAR_DEFINE_INT32(ac1_casters_at_s, 0, "Assassin's Creed",
                     "Diagnostic: this many seconds after the start, one frame's visible objects and shadow casters go to "
                     "ac1_casters.bin in the program's folder. 0: off");

REX_EXTERN(sub_8282DB18);
REX_EXTERN(sub_8282DC28);
REX_EXTERN(sub_8282DC30);

namespace {

constexpr uint32_t kSetup = 0x8282DB18, kRun0 = 0x8282DC28, kRun1 = 0x8282DC30;
constexpr uint32_t kFarMaps = 2;         // maps 0 and 1
constexpr float kFarthestShift = 0.5f;   // metres: map 1 reaches 0.68 m further than it counts, map 0 2 m
constexpr float kFarthestDepth = 4.0f;   // metres between the held depth origin and the camera's
constexpr float kFarthestTurn = 0.99939f;  // the cosine of 2 degrees
constexpr double kOldest = 0.25;         // seconds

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
  uint32_t frame = 0;
  uint64_t drawn = 0, kept = 0, turned = 0;
  Clock::time_point report;
};
State g;  // one renderer, its setup stage once a frame
std::atomic<bool> g_keep[kFarMaps];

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
  if (!data || !view || !REXCVAR_GET(ac1_far_shadows_half) || !base[renderer + 0x101] || !base[renderer + 0x110]) {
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
  ++g.frame;
  for (uint32_t i = 0; i < kFarMaps; ++i) {
    Map& m = g.maps[i];
    const bool turn = (g.frame & 1) == (i & 1);
    const std::array<float, 2> shift{m.origin[0] - origin[0], m.origin[1] - origin[1]};
    const bool recent = std::abs(shift[0]) < kFarthestShift && std::abs(shift[1]) < kFarthestShift &&
                        std::chrono::duration<double>(now - m.when).count() < kOldest;
    const bool turned = m.drawn && Turned(m.planes, planes);
    g.turned += !turn && turned;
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
  sub_8282DB18(ctx, base);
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
  if (!memory || !memory->SetFunction(kSetup, Ac1ShadowSetup) || !memory->SetFunction(kRun0, Ac1ShadowRun0) ||
      !memory->SetFunction(kRun1, Ac1ShadowRun1))
    REXLOG_WARN("[ac1] ac1_far_shadows_half: the game's functions could not be replaced, the shadows stay the game's");
}

}  // namespace ac1
