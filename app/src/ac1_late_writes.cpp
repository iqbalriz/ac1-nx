// ac1-nx (2026-12-26): which vertex and bone data the game still changes after the renderer has read it (PC only, off).
//
// The renderer reads the vertex streams and the data vertex shaders fetch by address (bones, instances) at the kick after
// their draws; the Xbox's GPU read them when it came to the draw, some milliseconds later. What a game's thread writes in
// between is right on the console and too late here. Now and then an object of AC1 is drawn at another one's place for one
// frame (a plant at the player's waist, dark splinters, false shadows; 1 to 4 % of the frames, on the PC): this looks for it.
// - ac1_diag_late_writes: every range read is kept and compared with guest memory at the end of its frame (before the
//   present): "[late write]" lines with the address, the shader, the first changed floats before and now.
// - ac1_diag_kick_wait_ms: the render thread waits this long before a kick's reads (with rr6_frames_ahead = 0, or the
//   next frame's data come into it).
// - ac1_diag_place: every draw's object origin on the screen (c0-c3 is the object's world-view-projection matrix, 0x82137350). A
//   mesh that is drawn at the player (the middle of the lower half, 2 to 7 m away) in a few frames only is logged
//   ("[place]") with its recording and with the draws of the frame that have the same matrix. For a standing scene.
#include "ac1_late_writes.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "renut_engine/gpu/guest/guest_memory.h"

REXCVAR_DEFINE_INT32(ac1_diag_kick_wait_ms, 0, "AC1/Diagnostics",
                     "Diagnostic (PC): the render thread waits this many milliseconds before it reads a kick's vertex "
                     "and bone data, as the console's GPU reads them later than the kick")
    .range(0, 100)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_diag_late_writes, false, "AC1/Diagnostics",
                    "Diagnostic (PC): each range of vertex and bone data the renderer reads is compared with guest "
                    "memory at the end of its frame; what the game changed since is logged (\"[late write]\")")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_diag_place, false, "AC1/Diagnostics",
                    "Diagnostic (PC): logs draws that stand at the player's place in a few frames only, with the draws that "
                    "have the same matrix (\"[place]\"; a standing scene)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ac1::late_writes {
uint32_t g_buffer = 0, g_op = 0, g_ops = 0;
namespace {

using Clock = std::chrono::steady_clock;

struct Range {
  const uint8_t *guest;
  size_t at, bytes;  // in g_data
  uint64_t vs;
  uint32_t stride, kick;
  char kind;
  Clock::time_point when;
};
std::vector<Range> g_ranges;  // the render thread's, as all of this
std::vector<uint8_t> g_data;
uint32_t g_kick = 0;
uint64_t g_frame = 0;
uint64_t g_read[2], g_read_bytes, g_changed[2], g_frames_changed, g_logged = 0;
Clock::time_point g_next = Clock::now() + std::chrono::seconds(10);

float Guest(const uint8_t *p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  v = _byteswap_ulong(v);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
std::string Rows(const uint8_t *p, size_t bytes) {
  std::string s;
  for (size_t i = 0; i + 4 <= bytes && i < 64; i += 4)
    s += fmt::format("{}{:.4g}", i ? (i % 16 ? " " : " | ") : "", Guest(p + i));
  return s;
}

// ac1_diag_place
std::vector<DrawFacts> g_draws;
struct Seen {
  uint32_t frames = 0, last = 0;
};
std::unordered_map<uint64_t, Seen> g_at_player;  // by mesh
uint32_t g_place_frame = 0, g_place_logged = 0;

uint64_t MeshOf(const DrawFacts &d) {
  uint64_t h = d.index_buffer;
  for (uint64_t v : {uint64_t(d.start), uint64_t(d.count), uint64_t(uint32_t(d.base)), uint64_t(d.stream), uint64_t(d.vs), uint64_t(d.ps)})
    h = (h ^ v) * 0x9E3779B97F4A7C15ull, h ^= h >> 29;
  return h;
}
// A place in the world through c0-c3 (each row's dot product with it): on the screen, and the distance.
bool OnScreen(const DrawFacts &d, float px, float py, float pz, float at[3]) {
  float clip[4];
  for (int r = 0; r < 4; ++r)
    clip[r] = Guest(d.c + r * 16) * px + Guest(d.c + r * 16 + 4) * py + Guest(d.c + r * 16 + 8) * pz + Guest(d.c + r * 16 + 12);
  if (!(clip[3] > 0.5f) || !std::isfinite(clip[0]) || !std::isfinite(clip[1]))
    return false;
  at[0] = clip[0] / clip[3], at[1] = clip[1] / clip[3], at[2] = clip[3];
  return true;
}
bool Near(const float at[3]) {
  return std::fabs(at[0]) < 0.12f && at[1] > -0.75f && at[1] < 0.15f && at[2] > 1.5f && at[2] < 8.0f;
}
// The object's origin, or for a skinned mesh (its world matrix is none, c0-c3 are the camera's) one of its first bones.
bool AtPlayer(const DrawFacts &d, float at[3]) {
  if (OnScreen(d, 0, 0, 0, at) && Near(at))
    return true;
  for (int b = 0; b < 3; ++b) {
    const uint8_t *m = d.bones + b * 64;
    const float x = Guest(m + 12), y = Guest(m + 28), z = Guest(m + 44);
    if ((x || y || z) && OnScreen(d, x, y, z, at) && Near(at))
      return true;
  }
  return false;
}
std::string Describe(const DrawFacts &d) {
  return fmt::format("buffer {:08X} op {} of {}, vs {:08X} ps {:08X} index {:08X} stream {:08X} start {} count {} base {}, target "
                     "{:08X} depth {:08X}, set {:016X}",
                     d.buffer, d.op, d.ops, d.vs, d.ps, d.index_buffer, d.stream, d.start, d.count, d.base, d.target, d.depth, d.set);
}
void PlaceFrameEnd() {
  ++g_place_frame;
  for (size_t i = 0; i < g_draws.size(); ++i) {
    const DrawFacts &d = g_draws[i];
    float at[3];
    if (!AtPlayer(d, at))
      continue;
    Seen &seen = g_at_player[MeshOf(d)];
    if (seen.last != g_place_frame) {
      seen.last = g_place_frame;
      ++seen.frames;
    }
    if (g_place_frame < 300 || seen.frames * 12 > g_place_frame || g_place_logged >= 300)
      continue;
    ++g_place_logged;
    std::string same;
    uint32_t n = 0;
    for (size_t j = 0; j < g_draws.size(); ++j)
      if (j != i && std::memcmp(g_draws[j].c, d.c, 64) == 0 && std::memcmp(g_draws[j].bones, d.bones, 64) == 0 && ++n <= 6)
        same += fmt::format(" #{} ({})", j, Describe(g_draws[j]));
    std::string usual;
    uint32_t m = 0;
    for (size_t j = 0; j < g_draws.size(); ++j)
      if (j != i && MeshOf(g_draws[j]) == MeshOf(d) && ++m <= 6)
        usual += fmt::format(" #{} ({}) bones {}", j, Describe(g_draws[j]), Rows(g_draws[j].bones, 64));
    REXGPU_INFO("[place] frame {} draw #{} of {} at {:.3f} {:.3f} w {:.2f} (this mesh there in {} of the frames): {}; c0-c3 {} ; c4-c7 {} ; "
                "c8-c11 {} ; bones {} ; the same matrix in {} draws:{} ; the draw before: {} ; the same mesh in {} more draws:{}",
                g_place_frame, i, g_draws.size(), at[0], at[1], at[2], seen.frames, Describe(d), Rows(d.c, 64), Rows(d.c + 64, 64),
                Rows(d.c + 128, 64), Rows(d.bones, 64), n, same, i ? Describe(g_draws[i - 1]) : std::string("none"), m, usual);
  }
  if (g_place_frame % 300 == 0)
    REXGPU_INFO("[place] {} frames, {} draws in the last, {} meshes seen at the player, {} odd ones logged", g_place_frame, g_draws.size(),
                g_at_player.size(), g_place_logged);
  g_draws.clear();
}

}  // namespace

bool PlaceOn() { return REXCVAR_GET(ac1_diag_place); }
void Place(const DrawFacts &facts) {
  if (g_draws.size() < 20000)
    g_draws.push_back(facts);
}

void KickWait() {
  ++g_kick;
  if (const int32_t ms = REXCVAR_GET(ac1_diag_kick_wait_ms); ms > 0)
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

bool On() { return REXCVAR_GET(ac1_diag_late_writes); }

void Read(char kind, const uint8_t *guest, size_t bytes, uint64_t vs, uint32_t stride) {
  if (!bytes || bytes > (8u << 20) || g_data.size() > (64u << 20))
    return;
  g_ranges.push_back({guest, g_data.size(), bytes, vs, stride, g_kick, kind, Clock::now()});
  g_data.insert(g_data.end(), guest, guest + bytes);
  ++g_read[kind == 'f'];
  g_read_bytes += bytes;
}

void FrameEnd() {
  if (PlaceOn())
    PlaceFrameEnd();
  if (!On())
    return;
  ++g_frame;
  const Clock::time_point now = Clock::now();
  const uint8_t *base = ::renut::gpu::GuestPhysicalPtr<const uint8_t>(0);
  uint32_t changed = 0;
  for (const Range &r : g_ranges) {
    const uint8_t *was = g_data.data() + r.at;
    if (std::memcmp(was, r.guest, r.bytes) == 0)
      continue;
    ++g_changed[r.kind == 'f'];
    ++changed;
    size_t first = 0, rows = 0, last = 0;
    bool any = false;
    for (size_t i = 0; i < r.bytes; i += 16)
      if (std::memcmp(was + i, r.guest + i, std::min<size_t>(16, r.bytes - i)) != 0) {
        if (!any)
          first = i;
        any = true;
        last = i;
        ++rows;
      }
    if (g_logged < 4000) {
      ++g_logged;
      const size_t from = first & ~size_t(63), n = std::min<size_t>(64, r.bytes - from);
      REXGPU_INFO("[late write] frame {} kick {} {} {:08X} +{} of {} (stride {}), vs {:016X}: {} rows, the first at {}, the last at "
                  "{}, {:.2f} ms after the read; read {} ; now {}",
                  g_frame, r.kick, r.kind == 'f' ? "data" : "stream", uint32_t(r.guest - base), from, r.bytes, r.stride, r.vs,
                  rows, first, last, std::chrono::duration<double, std::milli>(now - r.when).count(), Rows(was + from, n),
                  Rows(r.guest + from, n));
    }
  }
  g_frames_changed += changed != 0;
  g_ranges.clear();
  g_data.clear();
  g_kick = 0;
  if (now >= g_next) {
    g_next = now + std::chrono::seconds(10);
    if (g_read[0] + g_read[1])
      REXGPU_INFO("[late write] so far: {} frames, {} with a change after the read; {} streams read, {} of them changed; {} data "
                  "ranges read, {} of them changed; {:.1f} MB",
                  g_frame, g_frames_changed, g_read[0], g_changed[0], g_read[1], g_changed[1], double(g_read_bytes) / 1048576.0);
  }
}

}  // namespace ac1::late_writes
