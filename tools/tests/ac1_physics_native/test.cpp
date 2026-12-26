// ac1-nx (2026-12-26): the hand-written physics of people against the town's meshes (app/src/cpu/hot/ac1_hand_physics.h) against the
// game's own generated code (extract.py: the four functions with what they call), on the same made-up meshes and bodies. Compared:
// every byte outside the callee's dead stack frame, r1, the number mode, and everything that a function called from there is given
// (its registers, the contact, the triangle, the number mode), in the order of the calls. build_run.py builds and runs it as the PC
// build does, build_run_arm.py as the Switch build does (qemu-aarch64). test.exe <image> <calls> [seed]
#include <cstdint>
inline uint64_t g_ways[4];
#define AC1_PHYSICS_WAY(k) ((void)++::g_ways[(k)])
#include "cpu/banjo_hot_prelude.h"
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"  // fopen
#ifdef _WIN32
#include <windows.h>
static uint8_t* ReserveGuest() { return (uint8_t*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE, PAGE_READWRITE); }
static void CommitGuest(uint8_t* at, size_t size) { VirtualAlloc(at, size, MEM_COMMIT, PAGE_READWRITE); }
#else  // the console's compiler, run by qemu-aarch64 (../ac1_audio_natives/arm_host.cpp, build_run_arm.py)
uint8_t* ReserveGuest();
static void CommitGuest(uint8_t*, size_t) {}
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

#define EACH_FUNCTION(X) \
  X(82A1E5A8) X(82A1E820) X(82A01780) X(82A2ED48) X(82A0E8E8) X(82A02BE0) X(822FAFE0) X(82A07D70) X(821AC998) X(829FED90) X(82A00180) X(82A303C0) \
  X(82A02000) X(829FD4C8) X(829FD918)
#define DECLARE(x) REX_EXTERN(sub_##x); REX_EXTERN(__imp__sub_##x);
EACH_FUNCTION(DECLARE)
// The generated code's own checks (this build has them on): counted here, 0 wanted.
extern "C" {
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0, g_rex_promoted_calls = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
unsigned char g_rex_indirect_census = 0;
int g_failed_checks = 0;
void RexRoMismatch(unsigned a) noexcept { if (g_failed_checks++ < 5) std::printf("  constant at %08X differs from the image\n", a); }
void RexR1Mismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  r1 check"); }
void RexFlushFlowMismatch(int on) noexcept { ++g_failed_checks; std::printf("  flush check (%d)\n", on); }
void RexPromotedMismatch(unsigned) noexcept {}
volatile unsigned long long g_rex_stack_fwd_checked = 0;
unsigned long long g_rex_stack_vectors_compared = 0, g_rex_stack_lanes_compared = 0;
void RexStackFwdMismatch(unsigned) noexcept { ++g_failed_checks; }
void RexStackRangeBroken(unsigned long long) noexcept { ++g_failed_checks; }
void RexStackVectorMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; }
void RexStackLaneMismatch(double, double) noexcept { ++g_failed_checks; }
void RexStackWordMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; }
void RexIndirectCensus(unsigned, unsigned, unsigned) noexcept {}
}
namespace rex::syscount {
void Census(unsigned, uint64_t) {}
void CensusDenormalSite(uint64_t) {}
void CensusFpuRegionEnd(unsigned) {}
void CensusSite(unsigned) {}
}  // namespace rex::syscount
#if defined(REX_INDIRECT_SHARED)  // the console's calls by address keep what they found
extern "C" {
uint64_t rex_targets[2048] = {};
unsigned char g_rex_site_cache_dirty = 0;
}
#endif
namespace rex::runtime {
PPCFunc* ResolveIndirectFunction(uint32_t a) {
  std::printf("no function at %08X\n", a);
  std::exit(3);
}
}  // namespace rex::runtime
namespace banjo::hand {
uint8_t g_state[kNatives] = {};
uint8_t Init(uint32_t) { return 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand

namespace {
constexpr uint32_t kData = 0x40100000, kSize = 0x2000, kArray = 0x40110000, kMeshes = 0x44000000, kStack = 0x70100000, kTop = 0x60000;
constexpr uint32_t kBodyA = kData + 0x100, kBodyB = kData + 0x140, kAround = kData + 0x180, kShapeA = kData + 0x200, kShapeB = kData + 0x300,
                   kPlaceA = kData + 0x400, kPlaceB = kData + 0x500, kInput = kData + 0x600, kKeeper = kData + 0x700, kEarly = kData + 0x740,
                   kClasses = kData + 0x800, kThread = kData + 0x900, kTls = kData + 0xA00, kTimers = kData + 0xB00, kLimits = kData + 0xB40,
                   kFilter = kData + 0xC00, kGroups = kData + 0xE00, kKinds = kData + 0xE80, kTable = kData + 0x1080, kFar = 0x7F7FFFEE;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
float Fl(uint32_t a) { return std::bit_cast<float>(R(a)); }
// Now and then a number no town has: zeros of both signs, denormals, infinities, a NaN, very small and very large ones.
uint32_t g_odd = 0;
const uint32_t kOdd[] = {0,           0x80000000u, 1,           0x807FFFFFu, 0x00800000u, 0x7F800000u, 0xFF800000u, 0x7FC00000u,
                         0x7F7FFFFFu, 0x1E3CE508u, 0x9E3CE508u, 0x5F000000u, 0x00012345u, 0x0D000000u, 0x8D000000u, 0x3F800000u};
// Not 3.4e38 or 9.2e18, as a place, an axis or a size: its sums overflow, and there the game's own test of a capsule and a triangle hands on words
// of its frame that it never wrote (tools/tests/ac1_capsule_native): nothing to compare.
float Odd(float v) {
  const uint32_t odd = g_odd && One(g_odd) ? kOdd[Below(16)] : 0x7F7FFFFFu;
  return odd != 0x7F7FFFFFu && odd != 0x5F000000u ? std::bit_cast<float>(odd) : v;
}

// ---- what the functions call: each call is written down ------------------------------------------------------------------------------
struct Event {
  uint32_t what, mode, r1, r3, r4, r5, r6, words[44];
  bool operator==(const Event&) const = default;
};
std::vector<Event> g_log;
uint32_t g_call = 0;
bool g_dump = false;   // a fourth argument
bool g_quiet = false;  // the timed runs
uint32_t Hash(uint32_t k) {
  uint32_t x = (g_call * 0x9E3779B9u) ^ (uint32_t(g_log.size()) * 0x85EBCA6Bu) ^ (k * 0xC2B2AE35u);
  x ^= x >> 15, x *= 0x2C1B3C6Du, x ^= x >> 12, x *= 0x297A2D39u, x ^= x >> 15;
  return x;
}
Event Note(uint32_t what, const PPCContext& c) {
  const bool four = what == 7;  // who keeps a contact has two arguments
  return {what, uint32_t(c.fpscr.csr) & ~0x3Fu, c.r1.u32, c.r3.u32, c.r4.u32, four ? c.r5.u32 : 0, four || what == 8 ? c.r6.u32 : 0, {}};
}
// A body and what of its shape a function may read (of the triangle's: not the bytes that sub_82A00180 leaves as they were).
void NoteBody(Event& e, uint32_t at, uint32_t body) {
  for (uint32_t k = 0; k < 4; ++k) e.words[at + k] = R(body + 4 * k);
  const uint32_t shape = R(body);
  for (uint32_t k = 0; k < 24; ++k) e.words[at + 4 + k] = k == 6 || k == 7 ? 0 : k == 1 ? R(shape + 4) & 0xFFFF : R(shape + 4 * k);
}
void Keep(uint32_t what, PPCContext& ctx) {
  if (!g_quiet) {
    Event e = Note(what, ctx);
    for (uint32_t k = 0; k < 10; ++k) e.words[k] = R(ctx.r4.u32 + 4 * k);
    NoteBody(e, 12, R(ctx.r4.u32 + 36));
    g_log.push_back(e);
  }
  if (Hash(1) % 3 == 0) W(ctx.r3.u32 + 4, R(ctx.r4.u32 + 28));  // nothing further away from now on
  if (Hash(2) % 64 == 0) W(ctx.r3.u32 + 4, kOdd[Hash(3) % 16]);
  if (Hash(4) % 4 == 0) ctx.fpscr.disableFlushMode();
}
// The nearest points of two other shapes: made up from the place it is given.
void Nearest(PPCContext& ctx) {
  Event e = Note(7, ctx);
  for (uint32_t k = 0; k < 4; ++k) e.words[k] = R(ctx.r3.u32 + 4 * k);
  for (uint32_t k = 0; k < 48; ++k) e.words[4 + k % 16] ^= R(R(ctx.r3.u32 + 8) + 4 * k) * (k / 16 * 2 + 1);
  for (uint32_t k = 0; k < 5; ++k) e.words[20 + k] = R(ctx.r5.u32 + 4 * k);
  for (uint32_t k = 0; k < 3; ++k) e.words[25 + k] = R(ctx.r6.u32 + (k == 2 ? 44 : 4 * k));
  e.words[28] = base[ctx.r6.u32 + 8];
  g_log.push_back(e);
  if (Hash(5) % 8 == 0) return;
  const bool odd = Hash(6) % 6 == 0;
  const auto number = [&](uint32_t k, float v) { return odd && Hash(k) % 3 == 0 ? kOdd[Hash(k + 40) % 16] : std::bit_cast<uint32_t>(v); };
  const auto some = [&](uint32_t k) { return float(int32_t(Hash(k)) >> 8) / 8388608.0f; };
  base[ctx.r6.u32 + 8] = uint8_t(1 + Hash(7) % 200);
  for (uint32_t k = 0; k < 7; ++k) W(ctx.r6.u32 + 16 + 4 * k, number(10 + k, some(20 + k)));
  const uint32_t distance = number(30, Hash(31) % 3 == 0 ? some(32) * 0.02f : some(33) * 0.4f);
  W(ctx.r6.u32 + 4, distance);
  W(ctx.r6.u32 + 44, distance);
  if (Hash(34) % 2) ctx.fpscr.enableFlushMode(); else ctx.fpscr.disableFlushMode();
}
void Around(PPCContext& ctx) {  // another shape's own box
  Event e = Note(8, ctx);
  for (uint32_t k = 0; k < 16; ++k) e.words[k] = R(ctx.r4.u32 + 4 * k);
  std::memcpy(&e.words[16], &ctx.f1.f64, 8);
  g_log.push_back(e);
  for (uint32_t k = 0; k < 8; ++k)
    Re(ctx.r6.u32 + 4 * k, k % 4 == 3 ? 0.0f : Fl(ctx.r4.u32 + 48 + 4 * (k % 4)) + (k < 4 ? -0.5f : 0.5f) - (k < 4 ? 1 : -1) * float(ctx.f1.f64));
  ctx.r3.u64 = ctx.r4.u64 = ctx.r5.u64 = ctx.r6.u64 = ctx.r7.u64 = 0xDEADDEAD;
}
}  // namespace
// The generated code calls those that it met in the game by name, by the inner one now and then.
REX_HOOK_RAW(sub_8226F8E0) { Keep(1, ctx); }
REX_HOOK_RAW(sub_82A2E930) { Keep(2, ctx); }
REX_HOOK_RAW(__imp__sub_82A2E930) { Keep(2, ctx); }
REX_HOOK_RAW(sub_8226BF08) { Keep(3, ctx); }
REX_HOOK_RAW(sub_82A11F30) { Nearest(ctx); }
REX_HOOK_RAW(Fake_Around) { Around(ctx); }
// The array of a tree's numbers grown, and given back: the game's ask its heap.
REX_HOOK_RAW(sub_829F3850) {}
REX_HOOK_RAW(__imp__sub_829F55A0) {
  const uint32_t a = ctx.r3.u32, more = 2 * (R(a + 8) & 0x3FFFFFFF), to = kArray + 0x1000;
  std::memmove(base + to, base + R(a), 4 * R(a + 4));
  W(a, to), W(a + 8, more);
}

namespace {
struct Calls {
  template <class S>
  static void sub_82A0E8E8(PPCContext& __restrict ctx, uint8_t* b, S&) { ::sub_82A0E8E8(ctx, b); }
  template <class S>
  static void sub_8226F8E0(PPCContext& __restrict ctx, uint8_t* b, S&) { ::sub_8226F8E0(ctx, b); }
};

// ---- trees -----------------------------------------------------------------------------------------------------------------------
// A tree of random codes whose numbers lie about the box they are for, so that both ways out of each are taken.
struct Tree {
  int32_t lo[3], hi[3];  // the box
  std::vector<uint8_t> o;
  struct At {
    uint32_t corner[3], shift;
  };
  struct Chunk {
    size_t at;
    At node;
    int depth;
  };
  std::vector<Chunk> chunks;
  void Bytes(std::initializer_list<uint32_t> b) { for (uint32_t v : b) o.push_back(uint8_t(v)); }
  int32_t Lo(const At& n, int k) const { return (lo[k] >> std::min<uint32_t>((16 - n.shift) & 63, 31)) - int32_t(n.corner[k]); }
  int32_t Hi(const At& n, int k) const { return (hi[k] >> std::min<uint32_t>((16 - n.shift) & 63, 31)) - int32_t(n.corner[k]) + 1; }
  static uint32_t Near(int32_t v, int spread) { return uint32_t(std::clamp(v + int(Below(uint32_t(2 * spread + 1))) - spread, 0, 255)); }
  void Leaf() {
    switch (Below(8)) {
      case 0: Bytes({80, rng()}); break;
      case 1: Bytes({81, rng(), rng()}); break;
      case 2: Bytes({82, rng(), rng(), rng()}); break;
      case 3: Bytes({83, rng(), rng(), rng(), rng()}); break;
      default: Bytes({48 + Below(32)});
    }
  }
  void Node(At n, int depth) {
    for (uint32_t steps = Below(6); steps; --steps) {
      const uint32_t k = Below(3), kind = Below(20);
      if (kind < 6) {
        const bool pass = !One(12);
        Bytes({38 + k, pass ? Near(Hi(n, int(k)) - 4, 4) : rng(), pass ? Near(Lo(n, int(k)) + 5, 4) : rng()});
      } else if (kind < 11 && (n.shift < 13 || One(20))) {
        const uint32_t op = 1 + Below(4);
        uint32_t b[3];
        for (int i = 0; i < 3; ++i) {
          const uint32_t shift = n.shift + op;
          const int32_t fine = lo[i] >> std::min<uint32_t>((16 - shift) & 63, 31);
          const int32_t want = ((fine - int32_t(Below(60))) >> op) - int32_t(n.corner[i]);
          b[i] = want >= 0 && want < 256 && !One(30) ? uint32_t(want) : Below(256);
        }
        Bytes({op, b[0], b[1], b[2]});
        for (int i = 0; i < 3; ++i) n.corner[i] = (n.corner[i] + b[i]) << op;
        n.shift += op;
      } else if (kind == 11) {
        Bytes({9, rng()});
      } else if (kind == 12) {
        Bytes({10, rng(), rng()});
      } else if (kind == 13) {
        Bytes({11, rng(), rng(), rng(), rng()});
      } else if (kind == 14) {
        Bytes({13, rng(), rng(), rng(), rng()});
      } else if (kind == 15) {
        const uint32_t more = Below(9), form = Below(3);
        if (form == 0) Bytes({5, more});
        else if (form == 1) Bytes({6, 0, more});
        else Bytes({7, 0, 0, more});
        for (uint32_t i = 0; i < more; ++i) Bytes({rng()});
      } else if (kind == 16) {
        const uint32_t a = One(6) ? rng() : uint32_t(std::max(hi[k] - int32_t(Below(3000)) + 100, 0));
        const uint32_t b = One(6) ? rng() : uint32_t(std::clamp(lo[k] + int32_t(Below(3000)) - 100, 0, 0xFFFFFF));
        Bytes({41 + k, a >> 16, a >> 8, a, b >> 16, b >> 8, b});
      } else if (kind == 17) {
        const uint32_t p = Below(12);
        Bytes({96 + p, rng()});
        if (p > 3) Bytes({rng()});
        if (p > 7) Bytes({rng(), rng()});
      }
    }
    if (!depth || One(12)) {
      if (One(20)) Bytes({0});
      else Leaf();
      return;
    }
    if (One(10)) {
      chunks.push_back({o.size() + 1, n, depth});
      Bytes({12, 0, 0});
      return;
    }
    const uint32_t k = Below(3), form = Below(10);
    const size_t start = o.size(), waiting = chunks.size();
    for (bool wide = form == 9;; wide = true) {
      size_t length;  // where the first branch's length goes
      if (wide) {
        Bytes({35 + k, Near(Lo(n, int(k)) + 1, 2), Near(Hi(n, int(k)) - 1, 2), 0, Below(4), 0, 0});
        length = o.size() - 2;
      } else if (form < 5) {
        Bytes({16 + k, Near(Lo(n, int(k)) + 1, 2), Near(Hi(n, int(k)) - 1, 2), 0});
        length = o.size() - 1;
      } else if (form < 6) {
        Bytes({32 + k, Near((Lo(n, int(k)) + Hi(n, int(k))) / 2, 2), 0});
        length = o.size() - 1;
      } else {
        const uint32_t op = 19 + Below(10);
        const int32_t lx = Lo(n, 0), ly = Lo(n, 1), lz = Lo(n, 2), hx = Hi(n, 0), hy = Hi(n, 1), hz = Hi(n, 2);
        const int32_t sum[10][2] = {{lz + ly, hz + hy},           {ly - hz, hy - lz},           {lz + lx, hz + hx},           {lx - hz, hx - lz},
                                    {ly + lx, hy + hx},           {lx - hy, hx - ly},           {lz + ly + lx, hz + hy + hx}, {ly - hz + lx, hy - lz + hx},
                                    {lz - hy + lx, hz - ly + hx}, {lx - hz - hy, hx - lz - ly}};
        const int32_t less[10] = {0, 255, 0, 255, 0, 255, 0, 255, 255, 510}, times = op < 25 ? 2 : 3;
        Bytes({op, Near((sum[op - 19][0] + less[op - 19]) / times, 2), Near((sum[op - 19][1] + less[op - 19]) / times, 2), 0});
        length = o.size() - 1;
      }
      const size_t from = o.size();
      if (wide) Bytes({0, 0, 0});  // room for the first branch's own offset (0 to 3)
      Node(n, depth - 1);
      const size_t size = o.size() - from;
      if (!wide && size > 255) {  // too far for this form
        o.resize(start), chunks.resize(waiting);
        continue;
      }
      if (wide) o[length] = uint8_t(size >> 8), o[length + 1] = uint8_t(size), o[length - 1] = 3;
      else o[length] = uint8_t(size);
      break;
    }
    Node(n, depth - 1);
  }
  void Make(int depth) {
    o.clear(), chunks.clear();
    if (One(2)) Bytes({13, rng(), rng(), rng(), rng()});
    Node({}, depth);
    for (size_t k = 0; k < chunks.size() && o.size() < 200000; ++k) {
      while (o.size() % 512) o.push_back(uint8_t(rng()));
      const Chunk c = chunks[k];
      o[c.at] = uint8_t(o.size() >> 17), o[c.at + 1] = uint8_t(o.size() >> 9);
      Node(c.node, std::min(c.depth - 1, 4));
    }
  }
};

// A mesh with a tree over its triangles, as the town's are: slabs, halves, finer cells further down, 512 bytes a chunk.
struct Mesh {
  struct Triangle {
    float v[3][3];
    int32_t lo[3], hi[3];
  };
  std::vector<Triangle> t;
  std::vector<uint8_t> o;
  struct At {
    uint32_t corner[3], shift;
    int32_t lo[3], hi[3];  // what is known of the box here
  };
  struct Chunk {
    size_t at;
    At node;
    std::vector<int> set;
  };
  std::vector<Chunk> chunks;
  float corner[3], cells, size[3];
  uint32_t shape, info, list;

  void Bytes(std::initializer_list<uint32_t> b) { for (uint32_t v : b) o.push_back(uint8_t(v)); }
  void Node(At n, std::vector<int> set, size_t start) {
    int32_t lo[3], hi[3];
    const auto bounds = [&](const std::vector<int>& s, int32_t (&l)[3], int32_t (&h)[3]) {
      for (int k = 0; k < 3; ++k) {
        l[k] = 0x7FFFFFFF, h[k] = 0;
        for (int i : s) l[k] = std::min(l[k], t[i].lo[k]), h[k] = std::max(h[k], t[i].hi[k]);
      }
    };
    bounds(set, lo, hi);
    const auto unit = [&](int32_t v, int k) { return uint32_t(std::clamp((v >> (16 - n.shift)) - int32_t(n.corner[k]), 0, 255)); };
    int32_t widest = 0;
    for (int k = 0; k < 3; ++k) widest = std::max(widest, (hi[k] - lo[k]) >> (16 - n.shift));
    if (widest < 40 && n.shift < 12) {
      uint32_t op = 1;
      while (op < 4 && (widest + 2) << (op + 1) < 230) ++op;
      uint32_t b[3];
      for (int k = 0; k < 3; ++k) b[k] = unit(lo[k], k), n.corner[k] = (n.corner[k] + b[k]) << op;
      n.shift += op;
      Bytes({op, b[0], b[1], b[2]});
    }
    for (int k = 0; k < 3; ++k)
      if (((lo[k] - n.lo[k]) >> (16 - n.shift)) + ((n.hi[k] - hi[k]) >> (16 - n.shift)) > 6) {
        Bytes({uint32_t(38 + k), unit(lo[k], k), std::min(unit(hi[k], k) + 1, 255u)});
        n.lo[k] = lo[k], n.hi[k] = hi[k];
      }
    if (set.size() == 1) {
      const uint32_t number = uint32_t(set[0]);
      if (number < 32) Bytes({48 + number});
      else if (number < 256) Bytes({80, number});
      else Bytes({81, number >> 8, number});
      return;
    }
    int axis = 0;
    for (int k = 1; k < 3; ++k)
      if (hi[k] - lo[k] > hi[axis] - lo[axis]) axis = k;
    const bool across = set.size() > 4 && One(4) && axis != 1;  // a plane across x and z
    const auto key = [&](int i) { return across ? int64_t(t[i].lo[0]) + t[i].hi[0] + t[i].lo[2] + t[i].hi[2] : int64_t(t[i].lo[axis]) + t[i].hi[axis]; };
    std::sort(set.begin(), set.end(), [&](int a, int b) { return key(a) < key(b); });
    const std::vector<int> first(set.begin(), set.begin() + long(set.size() / 2)), second(set.begin() + long(set.size() / 2), set.end());
    uint32_t b1 = 0, b2 = 255;
    if (across) {
      for (int i : first) b1 = std::max(b1, (unit(t[i].hi[0], 0) + unit(t[i].hi[2], 2)) / 2 + 1);
      for (int i : second) b2 = std::min(b2, (unit(t[i].lo[0], 0) + unit(t[i].lo[2], 2)) / 2);
      Bytes({21, std::min(b1, 255u), b2, 0});
    } else {
      for (int i : first) b1 = std::max(b1, unit(t[i].hi[axis], axis) + 1);
      for (int i : second) b2 = std::min(b2, unit(t[i].lo[axis], axis));
      Bytes({uint32_t(16 + axis), std::min(b1, 255u), b2, 0});
    }
    const size_t length = o.size() - 1;
    const auto apart = [&](const std::vector<int>& s) {  // in a chunk of its own
      chunks.push_back({o.size() + 1, n, s});
      Bytes({12, 0, 0});
    };
    const auto branch = [&](const std::vector<int>& s) {
      if (o.size() - start + s.size() * 12 > 440 && s.size() > 1) apart(s);
      else Node(n, s, start);
    };
    const size_t from = o.size(), waiting = chunks.size();
    branch(first);
    if (o.size() - from > 255) {  // further than the first branch's length can say
      o.resize(from), chunks.resize(waiting);
      apart(first);
    }
    o[length] = uint8_t(o.size() - from);
    branch(second);
  }
  // Everything into the guest's memory from `at`; where it ends.
  uint32_t Place(uint32_t at) {
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (auto& x : t)
      for (auto& v : x.v)
        for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v[k]), hi[k] = std::max(hi[k], v[k]);
    float most = 0;
    for (int k = 0; k < 3; ++k) corner[k] = lo[k] - 0.1f, size[k] = hi[k] - lo[k], most = std::max(most, size[k] + 0.2f);
    cells = 16700000.0f / most;
    for (auto& x : t)
      for (int k = 0; k < 3; ++k) {
        x.lo[k] = int32_t((std::min({x.v[0][k], x.v[1][k], x.v[2][k]}) - corner[k]) * cells) - 1;
        x.hi[k] = int32_t((std::max({x.v[0][k], x.v[1][k], x.v[2][k]}) - corner[k]) * cells) + 1;
      }
    std::vector<int> all;
    for (int i = 0; i < int(t.size()); ++i) all.push_back(i);
    At root{};
    for (int k = 0; k < 3; ++k) root.hi[k] = 0xFFFFFF;
    Bytes({13, 0, 0, 0, 0});
    Node(root, all, 0);
    for (size_t k = 0; k < chunks.size(); ++k) {
      while (o.size() % 512) o.push_back(0);
      Chunk c = chunks[k];
      o[c.at] = uint8_t(o.size() >> 17), o[c.at + 1] = uint8_t(o.size() >> 9);
      Node(c.node, c.set, o.size());
    }
    shape = at, info = at + 0x40, list = at + 0x80;
    const uint32_t code = at + 0x200, corners = (code + uint32_t(o.size()) + 0x3F) & ~0x3Fu, numbers = corners + uint32_t(t.size()) * 48,
                   kinds = numbers + uint32_t(t.size()) * 6 + 4, words = (kinds + uint32_t(t.size()) * 2 + 7) & ~3u, end = (words + 0x47F) & ~0x7Fu;
    std::memcpy(base + code, o.data(), o.size());
    W(shape, 0x8204B140u), W(shape + 12, 9), W(shape + 20, list), W(shape + 24, info);
    for (int k = 0; k < 3; ++k) Re(info + 16 + 4 * uint32_t(k), corner[k]);
    Re(info + 28, cells), W(info + 32, code), W(info + 36, uint32_t(o.size()));
    W(list, 0x8204B0B8u), W(list + 16, 0x8204B098u), W(list + 24, 12), W(list + 84, 1), W(list + 80, list + 112);
    const float scale = One(4) ? 0.5f : 1.0f;  // the corners are kept in another measure
    for (uint32_t k = 0; k < 4; ++k) Re(list + 32 + 4 * k, 1.0f / scale), Re(list + 144 + 4 * k, One(4) ? F(-0.1f, 0.1f) : 0.0f);
    W(list + 96, words + 0x80), W(list + 100, One(3) ? 1 : 0), base[list + 108] = uint8_t(rng());
    Re(list + 176, One(3) ? 0.0f : F(0, 0.05f));
    // The one part.
    const uint32_t p = list + 112, wide = One(3) ? 2 : 1, apart = One(3) ? 8 : 4;
    base[p + 1] = uint8_t(wide), base[p + 3] = uint8_t(apart), W(p + 4, One(12) ? 0 : kinds), W(p + 8, wide << 16 | 5), W(p + 12, words);
    W(p + 20, corners), W(p + 24, 16), W(p + 48, numbers), W(p + 52, 6), base[p + 56] = 1, base[p + 57] = uint8_t(One(3)), W(p + 60, Below(4));
    for (uint32_t i = 0; i < t.size(); ++i) {
      for (uint32_t c = 0; c < 3; ++c) {
        const uint32_t n = i * 3 + c;
        for (uint32_t k = 0; k < 4; ++k) Re(corners + 16 * n + 4 * k, k == 3 ? F(-1, 1) : t[i].v[c][k] * scale);
        base[numbers + 6 * i + 2 * c] = uint8_t(n >> 8), base[numbers + 6 * i + 2 * c + 1] = uint8_t(n);
      }
      const uint32_t kind = Below(8);
      if (wide == 1) base[kinds + i] = uint8_t(kind);
      else base[kinds + 2 * i] = 0, base[kinds + 2 * i + 1] = uint8_t(kind);
    }
    for (uint32_t k = 0; k < 16; ++k) W(words + 4 * k, One(4) ? 0 : One(2) ? 1 : rng());
    for (uint32_t k = 0; k < 0x300; k += 4) W(words + 0x80 + k, rng());
    return end;
  }
};
std::vector<Mesh> g_meshes;

void MakeMeshes() {
  uint32_t at = kMeshes;
  for (uint32_t m = 0; m < 24; ++m) {
    Mesh mesh;
    const auto add = [&](std::initializer_list<std::array<float, 3>> v) {
      Mesh::Triangle x{};
      int i = 0;
      for (auto& p : v) std::copy(p.begin(), p.end(), x.v[i++]);
      mesh.t.push_back(x);
    };
    if (m < 6) {  // ground
      const int n = 8 + int(m) * 6;
      const float cell = F(1.0f, 4.0f), a = F(0, 1), b = F(0.1f, 0.4f);
      const auto y = [&](int i, int k) { return a * __builtin_sinf(float(i) * b) + a * __builtin_cosf(float(k) * b * 1.3f); };
      for (int i = 0; i < n; ++i)
        for (int k = 0; k < n; ++k) {
          const float x0 = float(i) * cell, z0 = float(k) * cell, x1 = x0 + cell, z1 = z0 + cell;
          add({{x0, y(i, k), z0}, {x1, y(i + 1, k + 1), z1}, {x1, y(i + 1, k), z0}});
          add({{x0, y(i, k), z0}, {x0, y(i, k + 1), z1}, {x1, y(i + 1, k + 1), z1}});
        }
    } else {  // things: some boxes each, and loose triangles
      const float wide = F(1, 12);
      for (uint32_t i = 0; i < 1 + m; ++i) {
        const float x = F(0, wide), y = F(0, 3), z = F(0, wide), w = F(0.1f, 2), h = F(0.1f, 2), d = F(0.1f, 2);
        const std::array<float, 3> c[8] = {{x, y, z},         {x + w, y, z},         {x + w, y, z + d},         {x, y, z + d},
                                           {x, y + h, z},     {x + w, y + h, z},     {x + w, y + h, z + d},     {x, y + h, z + d}};
        const int q[6][4] = {{0, 1, 2, 3}, {4, 7, 6, 5}, {0, 4, 5, 1}, {1, 5, 6, 2}, {2, 6, 7, 3}, {3, 7, 4, 0}};
        for (auto& f : q) add({c[f[0]], c[f[1]], c[f[2]]}), add({c[f[0]], c[f[2]], c[f[3]]});
        add({{F(0, wide), F(0, 3), F(0, wide)}, {F(0, wide), F(0, 3), F(0, wide)}, {F(0, wide), F(0, 3), F(0, wide)}});
      }
    }
    at = mesh.Place(at);
    g_meshes.push_back(std::move(mesh));
  }
  std::printf("%zu meshes, %u KB\n", g_meshes.size(), (at - kMeshes) >> 10);
}

// ---- bodies ----------------------------------------------------------------------------------------------------------------------
// A radius, a margin or a path's length: under 2^63, for the same reason.
float OddSize(float v) {
  for (;;) {
    const float x = Odd(v);
    if ((std::bit_cast<uint32_t>(x) & 0x7FFFFFFFu) < 0x5F000000u) return x;
  }
}
struct M {
  float c[3][3], t[3];
};
M Turn(bool plain) {
  M m;
  float q[4];
  for (float& v : q) v = F(-1, 1);
  if (One(2)) q[0] = q[2] = 0;  // about the upright axis
  if (plain) q[0] = q[1] = q[2] = 0, q[3] = 1;
  float len = 0;
  for (float v : q) len += v * v;
  len = 1.0f / __builtin_sqrtf(len + 1e-9f);
  for (float& v : q) v *= len;
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
                         {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
                         {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}};
  std::memcpy(m.c, r, sizeof r);
  for (float& v : m.t) v = plain && One(2) ? 0.0f : F(-300, 300);
  return m;
}
void Out(uint32_t at, const M& m) {
  for (uint32_t k = 0; k < 48; ++k) W(at + 4 * k, rng());
  for (uint32_t i = 0; i < 3; ++i) {
    for (uint32_t k = 0; k < 3; ++k) Re(at + 16 * i + 4 * k, Odd(m.c[i][k]));
    Re(at + 16 * i + 12, 0.0f);
  }
  for (uint32_t k = 0; k < 3; ++k) Re(at + 48 + 4 * k, Odd(m.t[k]));
  Re(at + 60, 1.0f);
}
void Go(const M& m, const float (&v)[3], float (&r)[3]) {
  for (int k = 0; k < 3; ++k) r[k] = m.c[0][k] * v[0] + m.c[1][k] * v[1] + m.c[2][k] * v[2] + m.t[k];
}

// The thread, the table of functions by kind of shape, the filter, the input and who keeps the contacts.
void MakeRest(PPCContext& c, uint32_t cast, uint32_t nearest) {
  W(kThread, kTls);
  W(kTls + 12, kTimers);
  const uint32_t mark = 0x50000000u + (rng() & 0xFFFFFCu);
  W(kTimers + 4, mark);
  W(kTimers + 12, mark - (One(2) ? 0u : 64u));  // off: the marks' place is at its end
  const uint32_t which = 1 + Below(12);
  base[kTable + ((R(kShapeA + 12) + 13) << 5) + 5] = uint8_t(which);
  W(kTable + which * 20 + 2472, nearest);
  W(kTable + which * 20 + 2476, cast);
  W(kFilter, 0x82087F30u);
  W(kFilter + 436, kKinds), W(kFilter + 492, kGroups);
  for (uint32_t k = 0; k < 16; ++k) W(kGroups + 4 * k, rng() | rng());
  for (uint32_t k = 0; k < 128; ++k) W(kKinds + 4 * k, rng() | rng() | rng());
  W(kBodyA + 4, One(200) ? Below(3) : ~0u);
  W(kBodyA + 12, One(3) ? kAround : 0);
  W(kAround + 12, 0);
  const uint32_t one = One(4) ? 0 : One(2) ? 0x180015u : rng(), of = R(R(kShapeB + 20) + 124);
  W(kBodyA + 28, one), W(kAround + 28, one ^ (One(2) ? 0 : 0x400));
  // Some of the mesh's numbers are of the same body or part.
  if (of && one && One(3)) W(of + 4 * Below(8), (one & 0xFFFF0000u) | (rng() & 0xFFFF));
  if (of && one && One(3)) W(of + 4 * Below(8), (one & 0xFC00u) | (rng() & 0xFFFF03FFu));
  W(kInput, kTable);
  Re(kInput + 4, OddSize(One(3) ? 0.15f : 0.05f));
  W(kInput + 8, kFilter);
  W(kInput + 12, 0x3D4CCCCD), W(kInput + 16, 0x3E19999A);
  Re(kInput + 48, Odd(One(8) ? 0.0f : 0.01f));
  W(kInput + 56, kLimits);
  Re(kLimits, Odd(0.01f));
  W(kLimits + 4, One(30) ? Below(3) - 1 : One(6) ? 3 : 20);
  for (uint32_t k : {kKeeper, kEarly}) {
    W(k, k == kKeeper ? kClasses + (One(4) ? 16 : 0) : kClasses + 32);
    Re(k + 4, k == kKeeper && One(3) ? F(0, 1) : std::bit_cast<float>(kFar));
    if (g_odd && One(8)) W(k + 4, kOdd[Below(16)]);
  }
  W(kClasses + 4, 0x8226F8E0u), W(kClasses + 20, 0x82A2E930u), W(kClasses + 36, 0x8226BF08u);
  c.r3.u64 = kBodyA;
  c.r4.u64 = kBodyB;
  c.r5.u64 = kInput;
  c.r6.u64 = kKeeper;
  c.r7.u64 = One(3) ? kEarly : 0;
  c.r13.u64 = kThread;
}
uint32_t g_near_share = 4;
// A capsule and its path about a mesh, in the mesh's own space, then both out into the world.
void MakeBodies(uint32_t call) {
  g_odd = call % 8 == 7 ? 24 : 0;
  const Mesh& mesh = g_meshes[Below(uint32_t(g_meshes.size()))];
  float at[3], path[3], ends[2][3];
  const Mesh::Triangle& t = mesh.t[Below(uint32_t(mesh.t.size()))];
  const bool beside = One(g_near_share);
  for (int k = 0; k < 3; ++k) at[k] = beside ? (t.v[0][k] + t.v[1][k] + t.v[2][k]) / 3 + F(-0.6f, 0.6f) : mesh.corner[k] + F(0, mesh.size[k]) + (k == 1 ? F(0, 3) : 0);
  const float half = One(8) ? 0.0f : F(0.2f, 0.7f), radius = One(20) ? 0.0f : F(0.15f, 0.5f), length = One(3) ? 0.0f : F(0.01f, One(5) ? 3.0f : 0.4f);
  for (float& v : path) v = F(-1, 1);
  const float norm = length / __builtin_sqrtf(path[0] * path[0] + path[1] * path[1] + path[2] * path[2] + 1e-9f);
  for (float& v : path) v *= norm;
  for (int k = 0; k < 3; ++k) ends[0][k] = at[k] - (k == 1 ? half : 0), ends[1][k] = at[k] + (k == 1 ? half : 0);
  const M mb = Turn(One(2)), ma = Turn(One(4));
  // The bodies: b's place takes the mesh's space to the world, a's the capsule's.
  for (uint32_t k = 0; k < 16; ++k) W(kShapeA + 4 * k, rng());
  W(kShapeA, 0x8204B204u), W(kShapeA + 12, 7);
  Re(kShapeA + 16, OddSize(radius));
  float middle[3], world[2][3], way[3];
  Go(mb, at, middle);
  M placed = ma;
  for (int i = 0; i < 2; ++i) Go(mb, ends[i], world[i]);
  for (int k = 0; k < 3; ++k) placed.t[k] = middle[k], way[k] = mb.c[0][k] * path[0] + mb.c[1][k] * path[1] + mb.c[2][k] * path[2];
  for (uint32_t i = 0; i < 2; ++i) {
    for (int k = 0; k < 3; ++k) {
      float v = 0;
      for (int j = 0; j < 3; ++j) v += ma.c[k][j] * (world[i][j] - middle[j]);
      Re(kShapeA + 32 + 16 * i + 4 * uint32_t(k), Odd(v));
    }
    Re(kShapeA + 44 + 16 * i, F(-1, 1));
  }
  Out(kPlaceA, placed);
  Out(kPlaceB, mb);
  std::memcpy(base + kShapeB, base + mesh.shape, 64);
  W(kBodyA, kShapeA), W(kBodyA + 8, kPlaceA);
  W(kBodyB, kShapeB), W(kBodyB + 4, ~0u), W(kBodyB + 8, kPlaceB), W(kBodyB + 12, 0), W(kBodyB + 28, rng());
  for (uint32_t k = 0; k < 3; ++k) Re(kInput + 32 + 4 * k, Odd(way[k]));
  Re(kInput + 44, One(8) ? F(-1, 1) : 0.0f);
  Re(kInput + 52, OddSize(length));
}

// ---- the comparison ----------------------------------------------------------------------------------------------------------------
struct Tally {
  const char* what;
  uint32_t calls = 0, declined = 0, odd_declined = 0, bad = 0, events = 0, kept = 0;
};
using Game = void (*)(PPCContext&, uint8_t*);
template <class Native>
void Compare(Tally& t, uint32_t call, const PPCContext& start, Game game, Native native) {
  static std::vector<uint8_t> before(kSize), after(kSize), array(0x4000), grown(0x4000), above(0x1000);
  static std::vector<Event> log;
  static PPCContext a, b;
  a = start, b = start;
  g_call = call;
  constexpr uint32_t r1 = kStack + kTop;
  std::memcpy(before.data(), base + kData, kSize);
  std::memcpy(array.data(), base + kArray, 0x4000);
  std::memcpy(above.data(), base + r1, 0x1000);
  const auto junk = [&](uint32_t with) { for (uint32_t k = 4; k <= 0x1400; k += 4) W(r1 - k, with ? k * with : 0xBEBEBEBE); };
  junk(One(2) ? 0x9E3779B1u : 0);
  g_log.clear();
  a.fpscr.setcsr(a.fpscr.csr);
  game(a, base);
  log.swap(g_log);
  g_log.clear();
  std::memcpy(after.data(), base + kData, kSize);
  std::memcpy(base + kData, before.data(), kSize);
  std::memcpy(grown.data(), base + kArray, 0x4000);
  std::memcpy(base + kArray, array.data(), 0x4000);
  // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's.
  junk(0);
  b.fpscr.setcsr(b.fpscr.csr);
  const bool ran = native(b, base);
  const auto bad = [&](const char* why, uint32_t at = 0, uint32_t want = 0, uint32_t got = 0) {
    if (g_dump && t.bad == 0)  // the numbers of the first one
      for (uint32_t from : {kShapeA, kShapeB, kPlaceA, kPlaceB, kInput, kKeeper})
        for (uint32_t k = 0; k < 96; k += 16)
          std::printf("    %08X: %08X %08X %08X %08X\n", from + k, __builtin_bswap32(*(const uint32_t*)(before.data() + from + k - kData)),
                      __builtin_bswap32(*(const uint32_t*)(before.data() + from + k + 4 - kData)),
                      __builtin_bswap32(*(const uint32_t*)(before.data() + from + k + 8 - kData)),
                      __builtin_bswap32(*(const uint32_t*)(before.data() + from + k + 12 - kData)));
    if (t.bad++ < 12) std::printf("  %s %u%s: %s (%X: game %08X, native %08X), %zu calls out\n", t.what, call, ran ? "" : " (declined)", why, at, want, got, log.size());
  };
  ++t.calls;
  const uint32_t mode = b.fpscr.getcsr();
  // (Not compared: the PC's sticky flags; the half-precision flush bit, which the A57 reads back as 0.)
  if ((mode ^ b.fpscr.csr) & ~0x8003Fu) bad("the mode word is not what the context says", 0, b.fpscr.csr, mode);
  const uint8_t *want = ran ? after.data() : before.data(), *numbers = ran ? grown.data() : array.data();
  for (uint32_t k = 0; k < kSize; k += 4)
    if (std::memcmp(base + kData + k, want + k, 4)) {
      bad("data", kData + k, __builtin_bswap32(*(const uint32_t*)(want + k)), R(kData + k));
      break;
    }
  if (std::memcmp(base + r1, above.data(), 0x1000)) bad("the caller's stack");
  if (a.r1.u64 != b.r1.u64) bad("r1", 0, a.r1.u32, b.r1.u32);
  if (!ran) {
    ++t.declined, t.odd_declined += g_odd != 0;
    if (std::memcmp(base + kArray, numbers, 16)) bad("the array");
    for (const Event& e : g_log)
      if (e.what != 8) bad("a call before it declined", e.what);
  } else {
    if (std::memcmp(base + kArray, numbers, 0x4000)) bad("the array");
    if ((a.fpscr.csr ^ b.fpscr.csr) & ~0x3Fu) bad("the number mode", 0, a.fpscr.csr, b.fpscr.csr);
    t.events += uint32_t(log.size());
    t.kept += !log.empty();
    if (log.size() != g_log.size()) bad("how many calls", 0, uint32_t(log.size()), uint32_t(g_log.size()));
    else
      for (size_t k = 0; k < log.size(); ++k)
        if (!(log[k] == g_log[k])) {
          const uint32_t *x = &log[k].what, *y = &g_log[k].what;
          uint32_t w = 0;
          while (x[w] == y[w]) ++w;
          bad("what a call is given", w | uint32_t(k) << 16 | log[k].what << 24, x[w], y[w]);
          break;
        }
  }
  b.fpscr.disableFlushMode();
  std::memcpy(base + kArray, array.data(), 0x4000);
}
int Report(const Tally& t, uint32_t most_declined) {
  std::printf("%s: %u calls, %u with calls out (%u), %u declined (%u of them with odd numbers), %u different\n", t.what, t.calls, t.kept, t.events,
              t.declined, t.odd_declined, t.bad);
  return t.bad != 0 || t.declined > most_declined;
}

PPCContext Fresh() {
  static const PPCContext fresh{};  // its ring pointers
  PPCContext c = fresh;
  c.fpscr.csr = c.fpscr.getcsr();
  c.r1.u64 = kStack + kTop;
  if (One(2)) c.fpscr.csr = c.fpscr.csr;
  return c;
}

::banjo::hot::Fast g_fast;

// sub_82A01780 on trees of random codes.
int Trees(uint32_t calls) {
  Tally t{"trees"};
  Tree tree;
  uint32_t numbers = 0, most = 0;
  for (uint32_t i = 0; i < calls; ++i) {
    g_odd = i % 8 == 7 ? 24 : 0;
    const uint32_t shape = kData + 0x300, info = kData + 0x340, box = kData + 0x380, code = kMeshes + 0x800000;
    if (i % 16 == 0) {
      for (int k = 0; k < 3; ++k) tree.lo[k] = int32_t(Below(0xF00000)), tree.hi[k] = tree.lo[k] + int32_t(Below(One(3) ? 0x100000 : 0x8000));
      tree.Make(int(3 + Below(5)));
      if (tree.o.size() > 0x400000) continue;
      std::memcpy(base + code, tree.o.data(), tree.o.size());
    }
    PPCContext c = Fresh();
    if (One(2)) c.fpscr.enableFlushMode();
    const float cells = One(4) ? 1.0f : F(1000, 400000);
    float corner[3];
    for (uint32_t k = 0; k < 3; ++k) {
      corner[k] = One(4) ? 0.0f : F(-50, 50);
      const float jitter = One(3) ? 0.0f : F(-300, 300) / cells;
      Re(info + 16 + 4 * k, Odd(corner[k]));
      Re(box + 4 * k, Odd(corner[k] + float(tree.lo[k]) / cells + jitter));
      Re(box + 16 + 4 * k, Odd(corner[k] + float(tree.hi[k]) / cells + jitter));
    }
    W(box + 12, rng()), W(box + 28, rng());
    Re(info + 28, Odd(One(300) ? -cells : cells));
    W(info + 32, code), W(shape + 24, info);
    const uint32_t had = One(8) ? Below(5) : 0, room = One(30) ? had + Below(4) : 128;
    W(kArray, kArray + 0x20), W(kArray + 4, had), W(kArray + 8, 0x80000000u | room);
    for (uint32_t k = 0; k < had; ++k) W(kArray + 0x20 + 4 * k, rng());
    c.r3.u64 = shape, c.r4.u64 = box, c.r5.u64 = kArray;
    Compare(t, i, c, __imp__sub_82A01780, [&](PPCContext& x, uint8_t* m) {
      const bool ran = banjo::hand::n_82A01780::Native(x, m, g_fast);
      if (ran) numbers += R(kArray + 4) - had, most = std::max(most, R(kArray + 4) - had);
      return ran;
    });
  }
  std::printf("  %u numbers, at most %u at once\n", numbers, most);
  return Report(t, calls / 5);
}

// sub_82A2ED48 on its own: a capsule against a triangle, and two shapes of other kinds (their nearest points made up).
int Casts(uint32_t calls) {
  Tally t{"casts"};
  for (uint32_t i = 0; i < calls; ++i) {
    MakeBodies(i);
    const bool other = One(2);
    PPCContext c = Fresh();
    MakeRest(c, 0x82A2ED48u, other ? 0x82A11F30u : 0x82A0E8E8u);
    // The triangle in place of the mesh.
    const Mesh& mesh = g_meshes[Below(uint32_t(g_meshes.size()))];
    const Mesh::Triangle& x = mesh.t[Below(uint32_t(mesh.t.size()))];
    W(kShapeB, 0x8204B014u), W(kShapeB + 12, 5), Re(kShapeB + 16, OddSize(One(2) ? 0.0f : 0.02f));
    float middle[3], out[3];
    for (int k = 0; k < 3; ++k) middle[k] = (x.v[0][k] + x.v[1][k] + x.v[2][k]) / 3;
    M mb;
    for (uint32_t n = 0; n < 3; ++n)
      for (uint32_t k = 0; k < 3; ++k) mb.c[n][k] = Fl(kPlaceB + 16 * n + 4 * k);
    for (uint32_t k = 0; k < 3; ++k) mb.t[k] = Fl(kPlaceB + 48 + 4 * k);
    Go(mb, middle, out);
    for (uint32_t k = 0; k < 3; ++k) Re(kPlaceA + 48 + 4 * k, Odd(out[k] + F(-0.7f, 0.7f)));
    for (uint32_t n = 0; n < 3; ++n)
      for (uint32_t k = 0; k < 4; ++k) Re(kShapeB + 32 + 16 * n + 4 * k, k == 3 ? 0.0f : Odd(x.v[n][k]));
    W(kBodyB + 4, Below(3000));
    if (One(2)) c.fpscr.enableFlushMode();
    Compare(t, i, c, __imp__sub_82A2ED48, [](PPCContext& y, uint8_t* m) { return banjo::hand::n_82A2ED48::Native<Calls>(y, m, g_fast); });
  }
  return Report(t, calls / 20);
}

// sub_82A1E5A8 and sub_82A1E820 whole.
int Meshes(uint32_t calls, bool path) {
  Tally t{path ? "capsules along a path" : "nearest points"};
  for (uint32_t i = 0; i < calls; ++i) {
    MakeBodies(i);
    PPCContext c = Fresh();
    const bool other = One(3);
    if (!path && One(2)) {  // another shape: a ball, one that is moved, one that nobody knows
      const uint32_t which = Below(3), inside = kShapeA + 128;
      W(kShapeA, kClasses + 48), W(kShapeA + 12, 2);
      W(kClasses + 72, which == 0 ? 0x829FD4C8u : which == 1 ? 0x829FD918u : 0x829FD900u);
      if (which == 1) {
        W(kShapeA + 24, inside), W(inside, kClasses + 64), W(kClasses + 88, 0x829FD4C8u), Re(inside + 16, Odd(F(0, 0.6f)));
        const M m = Turn(One(3));
        for (uint32_t n = 0; n < 3; ++n)
          for (uint32_t k = 0; k < 4; ++k) Re(kShapeA + 32 + 16 * n + 4 * k, k == 3 ? 0.0f : Odd(m.c[n][k]));
        for (uint32_t k = 0; k < 4; ++k) Re(kShapeA + 80 + 4 * k, k == 3 ? 1.0f : Odd(F(-1, 1)));
      }
    }
    MakeRest(c, 0x82A2ED48u, path || !other ? 0x82A0E8E8u : 0x82A11F30u);
    if (One(2)) c.fpscr.enableFlushMode();
    if (path)
      Compare(t, i, c, __imp__sub_82A1E5A8, [](PPCContext& x, uint8_t* m) { return banjo::hand::n_82A1E5A8::Native<Calls>(x, m, g_fast); });
    else
      Compare(t, i, c, __imp__sub_82A1E820, [](PPCContext& x, uint8_t* m) { return banjo::hand::n_82A1E820::Native(x, m, g_fast); });
  }
  return Report(t, calls / 20);
}

// A tree with a code that means nothing, and one with more waiting than there is room for: declined, nothing written.
int Broken() {
  int bad = 0;
  for (uint32_t kind = 0; kind < 6; ++kind) {
    std::vector<uint8_t> o;
    if (kind < 5) {
      o = {uint8_t(kind == 0 ? 8 : kind == 1 ? 14 : kind == 2 ? 30 : kind == 3 ? 95 : 200)};
    } else {
      for (int k = 0; k < 80; ++k) o.insert(o.end(), {16, 255, 0, 0});
      o.push_back(48);
    }
    std::memcpy(base + kMeshes + 0x800000, o.data(), o.size());
    PPCContext c = Fresh();
    const uint32_t shape = kData + 0x300, info = kData + 0x340, box = kData + 0x380;
    for (uint32_t k = 0; k < 4; ++k) Re(info + 16 + 4 * k, k == 3 ? 1.0f : 0.0f), Re(box + 4 * k, 0x100000), Re(box + 16 + 4 * k, 0x200000);
    W(info + 32, kMeshes + 0x800000), W(shape + 24, info), W(kArray, kArray + 0x20), W(kArray + 4, 0), W(kArray + 8, 0x80000080u);
    c.r3.u64 = shape, c.r4.u64 = box, c.r5.u64 = kArray;
    if (banjo::hand::n_82A01780::Native(c, base, g_fast) || R(kArray + 4)) ++bad;
  }
  std::printf("broken trees: %d taken\n", bad);
  return bad;
}
}  // namespace
// What the game does with a tree's code that it does not know: not on these meshes.
#define NEVER(x)                                                                                        \
  DECLARE_REX_FUNC(sub_##x);                                                                            \
  DEFINE_REX_FUNC(sub_##x) {                                                                            \
    std::printf("sub_" #x " called in call %u, r25 %08X r27 %08X r28 %08X r31 %08X\n", g_call, ctx.r25.u32, ctx.r27.u32, ctx.r28.u32, ctx.r31.u32); \
    std::exit(3);                                                                                       \
  }
NEVER(829F5878) NEVER(829F62C8) NEVER(829F6998) NEVER(82A7CE60) NEVER(82A09198)

#ifdef _WIN32
static LONG WINAPI Fault(EXCEPTION_POINTERS* e) {  // where, instead of nothing
  const auto* const r = e->ExceptionRecord;
  if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
  std::printf("fault in call %u at image + %llX, guest %llX\n", g_call,
              (unsigned long long)((uint8_t*)r->ExceptionAddress - (uint8_t*)GetModuleHandleW(nullptr)),
              (unsigned long long)(r->ExceptionInformation[1] - (uintptr_t)base));
  ExitProcess(3);
}
#endif

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
#ifdef _WIN32
  AddVectoredExceptionHandler(1, Fault);
#endif
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + kData, 0x20000);
  CommitGuest(base + kMeshes, 0x1000000);
  CommitGuest(base + kStack, kTop + 0x2000);
  CommitGuest(base + 0x82000000, 0x6000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  base[0x82CABFE9u] = 1;
  const auto put = [](uint32_t at, PPCFunc* to) { REX_LOOKUP_FUNC(base, at) = to; };
#define PUT(x) put(0x##x, sub_##x);
  EACH_FUNCTION(PUT)
  put(0x8226F8E0u, sub_8226F8E0), put(0x82A2E930u, sub_82A2E930), put(0x8226BF08u, sub_8226BF08);
  put(0x82A11F30u, sub_82A11F30), put(0x829FD900u, Fake_Around);
  for (uint32_t i = 0; i < 4; ++i) W(0x82CAB940u + 4 * i, i == 3 ? 0xFFFFFFFFu : 0);  // sub_82A0E8E8's mask, made at the game's start
  const uint32_t calls = uint32_t(atoi(argv[2]));
  g_dump = argc > 4;
  rng.seed(argc > 3 ? uint32_t(atoi(argv[3])) : 1u);
  MakeMeshes();
  int r = Broken();
  r |= Trees(calls);
  r |= Casts(calls);
  r |= Meshes(calls, true);
  r |= Meshes(calls, false);
  std::printf("scalar steps with odd numbers: %llu first, %llu further\n", (unsigned long long)g_ways[1], (unsigned long long)g_ways[2]);
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
