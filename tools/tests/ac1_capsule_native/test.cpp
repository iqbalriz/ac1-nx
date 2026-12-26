// ac1-nx (2026-12-26): the hand-written test of a capsule against a triangle (app/src/cpu/hot/ac1_hand_capsule.h) against the
// game's own generated code (extract.py: sub_82A0E8E8 with what it calls), on the same random bodies: every byte outside the
// callee's dead stack frame is compared. build_run.py builds and runs it as the PC build does, build_run_arm.py as the Switch
// build does (qemu-aarch64). test.exe <image> <calls> [seed]
#include <cstdint>
inline uint64_t g_ways[8];  // which ways the native took: over the plane, beyond a side, under it, through it, a side, an end's side, an end, once more
#define AC1_CAPSULE_WAY(k) ((void)++::g_ways[(k)])
#include "cpu/banjo_hot_prelude.h"
#define _CRT_SECURE_NO_WARNINGS
#ifdef _WIN32
#include <windows.h>
static uint8_t* ReserveGuest() { return (uint8_t*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE, PAGE_READWRITE); }
static void CommitGuest(uint8_t* at, size_t size) { VirtualAlloc(at, size, MEM_COMMIT, PAGE_READWRITE); }
#else  // the console's compiler, run by qemu-aarch64 (../ac1_audio_natives/arm_host.cpp, build_run_arm.py)
uint8_t* ReserveGuest();
static void CommitGuest(uint8_t*, size_t) {}
#endif

#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

REX_EXTERN(__imp__sub_82A0E8E8);
// The generated code's own checks (this build has them on): counted here, 0 wanted.
extern "C" {
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0, g_rex_promoted_calls = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
unsigned char g_rex_indirect_census = 0;
int g_failed_checks = 0;
void RexRoMismatch(unsigned a) noexcept { if (g_failed_checks++ < 5) std::printf("  constant at %08X differs from the image\n", a); }
void RexR1Mismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  r1 check"); }
void RexFlushFlowMismatch(int on) noexcept { ++g_failed_checks; std::printf("  flush check (%d)\n", on); }
void RexPromotedMismatch(unsigned) noexcept {}  // no function table here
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
namespace banjo::hand {
uint8_t g_state[kNatives] = {};
uint8_t Init(uint32_t) { return 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand

namespace {
constexpr uint32_t kData = 0x40100000, kSize = 0x1000, kStack = 0x70100000, kStackLen = 0x10000;
constexpr uint32_t kBodyA = kData + 0x100, kBodyB = kData + 0x140, kShapeA = kData + 0x200, kShapeB = kData + 0x300, kPlaceA = kData + 0x400,
                   kPlaceB = kData + 0x500, kInput = kData + 0x600, kKeeper = kData + 0x700, kTable = kData + 0x800, kThread = kData + 0x900,
                   kTls = kData + 0xA00, kTimers = kData + 0xB00;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
// Now and then a number no town has: zeros of both signs, denormals, infinities, a NaN, very small and very large ones.
uint32_t g_odd = 0;
float Odd(float v) {
  static const uint32_t odd[] = {0,           0x80000000u, 1,           0x807FFFFFu, 0x00800000u, 0x7F800000u, 0xFF800000u, 0x7FC00000u,
                                 0x7F7FFFFFu, 0x1E3CE508u, 0x9E3CE508u, 0x5F000000u, 0x00012345u, 0x0D000000u, 0x8D000000u, 0x3F800000u};
  return g_odd && One(g_odd) ? std::bit_cast<float>(odd[Below(16)]) : v;
}

struct M {
  float c[3][3], t[3];
};
M Place(bool plain) {
  M m;
  if (plain) {
    for (int i = 0; i < 3; ++i)
      for (int k = 0; k < 3; ++k) m.c[i][k] = i == k;
  } else {
    float q[4];
    for (float& v : q) v = F(-1, 1);
    if (One(2)) q[0] = q[1] = 0;  // about the upright axis
    float len = 0;
    for (float v : q) len += v * v;
    len = 1.0f / __builtin_sqrtf(len + 1e-9f);
    for (float& v : q) v *= len;
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
                           {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
                           {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}};
    std::memcpy(m.c, r, sizeof r);
  }
  for (float& v : m.t) v = plain && One(2) ? 0.0f : F(-300, 300);
  return m;
}
void Out(uint32_t at, const M& m) {
  const bool junk = One(20);
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) Re(at + 16 * i + 4 * k, Odd(m.c[i][k]));
    Re(at + 16 * i + 12, junk ? F(-2, 2) : 0.0f);
  }
  for (int k = 0; k < 3; ++k) Re(at + 48 + 4 * k, Odd(m.t[k]));
  Re(at + 60, junk ? F(-2, 2) : 1.0f);
}
void Go(const M& m, const float (&v)[3], float (&r)[3]) {
  for (int k = 0; k < 3; ++k) r[k] = m.c[0][k] * v[0] + m.c[1][k] * v[1] + m.c[2][k] * v[2] + m.t[k];
}
void Back(const M& m, const float (&v)[3], float (&r)[3]) {
  for (int i = 0; i < 3; ++i) r[i] = m.c[i][0] * (v[0] - m.t[0]) + m.c[i][1] * (v[1] - m.t[1]) + m.c[i][2] * (v[2] - m.t[2]);
}

void Make(PPCContext& c, uint32_t call) {
  g_odd = call % 8 == 7 ? 24 : 0;
  // The triangle, in its own place.
  const float size = One(6) ? F(0.01f, 0.3f) : One(4) ? F(5, 60) : F(0.3f, 5);
  float mid[3], corner[3][3];
  for (float& v : mid) v = F(-40, 40);
  for (auto& p : corner)
    for (int k = 0; k < 3; ++k) p[k] = mid[k] + (k == 1 && One(3) ? 0.0f : F(-size, size));
  if (One(40)) std::memcpy(corner[2], corner[0], 12);  // no triangle
  if (One(40))
    for (int k = 0; k < 3; ++k) corner[2][k] = (corner[0][k] + corner[1][k]) * 0.5f;
  const M mb = Place(!One(4));
  Out(kPlaceB, mb);
  const bool junk = One(10);
  for (uint32_t i = 0; i < 16; ++i) W(kShapeB + 4 * i, rng());
  for (uint32_t i = 0; i < 16; ++i) W(kShapeA + 4 * i, rng());
  const float rb = One(3) ? 0.0f : F(0, 0.1f), ra = One(20) ? 0.0f : F(0.1f, 0.6f);
  Re(kShapeB + 16, Odd(rb));
  Re(kShapeA + 16, Odd(ra));
  float world[3][3];
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) Re(kShapeB + 32 + 16 * i + 4 * k, Odd(corner[i][k]));
    Re(kShapeB + 44 + 16 * i, junk ? F(-3, 3) : 0.0f);
    Go(mb, corner[i], world[i]);
  }
  // The capsule: a point about the triangle, a way through it, its two ends on that.
  float u = F(-0.4f, 1.4f), v = F(-0.4f, 1.4f), at[3], dir[3];
  if (One(4)) u = F(0.1f, 0.4f), v = F(0.1f, 0.4f);
  if (One(12)) u = 0;  // over a side
  if (One(12)) v = One(2) ? 0 : 1 - u;
  const float away = One(3) ? 0.0f : (ra + rb) * F(-2.5f, 2.5f);
  float e1[3], e2[3];
  for (int k = 0; k < 3; ++k) e1[k] = world[1][k] - world[0][k], e2[k] = world[2][k] - world[0][k];
  float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
  const float len = __builtin_sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12f;
  for (int k = 0; k < 3; ++k) at[k] = world[0][k] + e1[k] * u + e2[k] * v + n[k] / len * away;
  const uint32_t kind = Below(6);
  for (int k = 0; k < 3; ++k)
    dir[k] = kind == 0 ? n[k] / len : kind == 1 ? (e1[k] * F(0.9f, 1.1f)) / (size + 1e-6f) : kind == 2 ? float(k == 1) : F(-1, 1);
  if (One(50)) dir[0] = dir[1] = dir[2] = 0;  // a ball
  const float half = One(5) ? F(0.01f, 0.1f) : F(0.2f, 1.2f), shift = F(-1, 1);
  const M ma = Place(One(5));
  Out(kPlaceA, ma);
  for (int i = 0; i < 2; ++i) {
    float w[3], l[3];
    for (int k = 0; k < 3; ++k) w[k] = at[k] + dir[k] * half * (shift + (i ? 1.0f : -1.0f));
    Back(ma, w, l);
    for (int k = 0; k < 3; ++k) Re(kShapeA + 32 + 16 * i + 4 * k, Odd(l[k]));
    Re(kShapeA + 44 + 16 * i, junk ? F(-3, 3) : 0.0f);
  }
  for (uint32_t body : {kBodyA, kBodyB}) {
    W(body, body == kBodyA ? kShapeA : kShapeB);
    W(body + 4, rng());
    W(body + 8, body == kBodyA ? kPlaceA : kPlaceB);
    W(body + 12, rng());
  }
  W(kInput, rng());
  Re(kInput + 4, Odd(One(8) ? 0.0f : One(8) ? -F(0, 0.05f) : F(0, 0.3f)));
  for (uint32_t i = 0; i < 12; ++i) W(kKeeper + 4 * i, rng());
  W(kKeeper, kTable);
  W(kKeeper + 8, One(2) ? rng() & 0x00FFFFFFu : rng() | 0x01000000u);
  Re(kKeeper + 44, Odd(F(-0.6f, 0.3f)));
  W(kTable + 4, 0x82A303C0u);
  W(kThread, kTls);
  W(kTls + 12, kTimers);
  const uint32_t mark = 0x50000000u + (rng() & 0xFFFFFCu);
  W(kTimers + 4, mark);
  W(kTimers + 12, mark - (One(2) ? 0u : 64u));  // off: the marks' place is at its end
  // Which numbers of the crossing point are not asked (made at the game's start).
  for (uint32_t i = 0; i < 4; ++i) W(0x82CAB940u + 4 * i, One(200) ? rng() : i == 3 ? 0xFFFFFFFFu : 0);
  c.r3.u64 = kBodyA;
  c.r4.u64 = kBodyB;
  c.r5.u64 = kInput;
  c.r6.u64 = kKeeper;
  c.r13.u64 = kThread;
  if (One(2)) c.fpscr.enableFlushMode();  // either way: its callers leave it as they had it
}

bool argc_dump = false;
int Compare(uint32_t calls) {
  std::vector<uint8_t> before(kSize), after(kSize);
  uint32_t declined = 0, odd_declined = 0, bad = 0, contacts = 0;
  double tg = 0, tn = 0;
  using C = std::chrono::steady_clock;
  for (uint32_t i = 0; i < calls; ++i) {
    static PPCContext a, b;
    std::memset((void*)&a, 0, sizeof a);
#ifndef _WIN32
    static const PPCContext fresh{};  // its ring pointers
    a = fresh;
#endif
    a.fpscr.csr = a.fpscr.getcsr();
    a.r1.u64 = kStack + 0x8000;
    Make(a, i);
    b = a;
    std::memcpy(before.data(), base + kData, kSize);
    auto t0 = C::now();
    __imp__sub_82A0E8E8(a, base);
    tg += std::chrono::duration<double>(C::now() - t0).count();
    std::memcpy(after.data(), base + kData, kSize);
    std::memcpy(base + kData, before.data(), kSize);
    contacts += std::memcmp(before.data(), after.data(), kSize) != 0;
    // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's (the reverb did).
    for (uint32_t k = 0x7000; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
    b.fpscr.setcsr(b.fpscr.csr);
    uint64_t ways[8];
    std::memcpy(ways, g_ways, sizeof ways);
    t0 = C::now();
    const bool ran = banjo::hand::n_82A0E8E8::Run(b, base);
    tn += std::chrono::duration<double>(C::now() - t0).count();
    // (Not compared: the PC's sticky flags; the half-precision flush bit, which the A57 reads back as 0.)
    if (((b.fpscr.getcsr() ^ b.fpscr.csr) & ~0x8003Fu) && bad++ < 12) std::printf("  call %u: the mode word is not what the context says\n", i);
    uint32_t first = ~0u, words = 0;
    const uint8_t* const want = ran ? after.data() : before.data();  // declined: nothing written
    for (uint32_t k = 0; k < kSize; k += 4)
      if (std::memcmp(base + kData + k, want + k, 4)) {
        if (first == ~0u) first = k;
        ++words;
      }
    b.fpscr.disableFlushMode();
    a.fpscr.setcsr(b.fpscr.csr);
    if (!ran) ++declined, odd_declined += g_odd != 0;
    if ((words || a.r1.u32 != b.r1.u32) && bad++ < 12) {
      uint32_t g = 0;
      if (words) std::memcpy(&g, want + first, 4);
      std::printf("  call %u%s: %u words differ, first at +%X: game %08X native %08X\n", i, ran ? "" : " (declined)", words, first,
                  __builtin_bswap32(g), words ? R(kData + first) : 0);
      const auto was = [&](uint32_t at) { uint32_t w; std::memcpy(&w, before.data() + (at - kData), 4); return __builtin_bswap32(w); };
      std::printf("    ways");
      for (int k = 0; k < 8; ++k) std::printf(" %d", int(g_ways[k] - ways[k]));
      std::printf("; radii %08X %08X, margin %08X, kept %02X at %08X; now at %08X (game), %08X (native)\n", was(kShapeA + 16),
                  was(kShapeB + 16), was(kInput + 4), was(kKeeper + 8) >> 24, was(kKeeper + 44),
                  __builtin_bswap32(*(const uint32_t*)(want + kKeeper + 44 - kData)), R(kKeeper + 44));
      if (words && argc_dump) {
        for (uint32_t at : {kShapeB + 32, kShapeB + 48, kShapeB + 64, kPlaceB, kPlaceB + 16, kPlaceB + 32, kPlaceB + 48, kShapeA + 32, kShapeA + 48,
                            kPlaceA, kPlaceA + 16, kPlaceA + 32, kPlaceA + 48})
          std::printf("DUMP %08X %08X %08X %08X\n", was(at), was(at + 4), was(at + 8), was(at + 12));
      }
    }
  }
  std::printf("capsule: %u calls, %u kept a contact, %u declined (%u of them with odd numbers), %u different; game %.3f us, native %.3f us a "
              "call; ways:", calls, contacts, declined, odd_declined, bad, tg / calls * 1e6, tn / calls * 1e6);
  for (uint64_t w : g_ways) std::printf(" %llu", (unsigned long long)w);
  std::puts("");
  return bad != 0 || declined * 4 > calls;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x6000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  argc_dump = argc > 4;  // the bodies of the calls that differ
  const int r = Compare(atoi(argv[2]));
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
