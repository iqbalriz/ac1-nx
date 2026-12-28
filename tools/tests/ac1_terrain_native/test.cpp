// ac1-nx (2026-12-28): the faster code of the ground's building (app/src/cpu/hot/ac1_hand_terrain.h) against the game's own generated
// code (extract.py), on made-up heights and on every question the kept answers cover. build_run_arm.py builds and runs it as the
// Switch build does (qemu-aarch64). test_arm <image> [cases [seed]]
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

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

#include "cpu/hot/ac1_hand_terrain.h"

REX_EXTERN(__imp__sub_827EDD28);
REX_EXTERN(__imp__sub_82829FE8);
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
volatile unsigned long long g_rex_lr_write_checked = 0;
void RexLrWriteMismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; }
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

REX_HOOK_RAW(__imp__MmQueryAddressProtect) { ctx.r3.u64 = 4; }  // ordinary memory

namespace {
constexpr uint32_t kObject = 0x40100000, kHeights = 0x40200000, kOut = 0x40400000, kStack = 0x70100000, kOutLen = 0x200000;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
void F(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
PPCContext Context() {
  PPCContext c{};
  c.fpscr.csr = c.fpscr.getcsr();
  c.r1.u64 = kStack + 0x8000;
  return c;
}

int Heights(uint32_t cases) {
  using C = std::chrono::steady_clock;
  std::vector<uint8_t> game(kOutLen), before(kOutLen);
  uint32_t bad = 0, declined = 0, unmarked = 0, points = 0;
  double tg = 0, tn = 0;
  for (uint32_t n = 0; n < cases; ++n) {
    const uint32_t kind = n % 6, size = 516 * 262 + 64, odd = 2 * Below(8);
    int32_t h = int32_t(Below(65536));
    for (uint32_t k = 0; k < size; k += 2) {
      if (kind == 0) h = int32_t(rng() & 0xFFFF);  // anything
      else if (kind == 1) h = std::clamp(h + int32_t(Below(9)) - 4, 0, 65535);  // gentle
      else if (kind == 2) h = std::clamp(h + int32_t(Below(2001)) - 1000, 0, 65535);
      else if (kind == 3) h = Below(2) ? 0 : 65535;  // cliffs
      else if (kind == 4) h = 30000;  // flat
      else h = (k / 2 % 258) * (k / 516) & 0xFFFF;
      base[kHeights + k] = uint8_t(h >> 8), base[kHeights + k + 1] = uint8_t(h);
    }
    static const float scales[] = {2048.0f, 1.0f, 300.5f, 65536.0f, 0.0f, 1e-3f, 7.77f, 1e20f}, dists[] = {1.0f, 0.5f, 2.0f, 0.0f, 128.0f, 1e-20f, 64.0f, 3.3f};
    F(kObject + 12, n % 3 ? float(1 + Below(4000)) * 0.37f : scales[Below(8)]);
    F(kObject + 16, n % 3 ? float(1 + Below(900)) * 0.11f : dists[Below(8)]);
    PPCContext c = Context();
    const uint32_t wide = n % 4 ? 1 + Below(256) : 256, rows = n % 4 ? 1 + Below(256) : 256;
    c.r3.u64 = kObject, c.r4.u64 = Below(9), c.r5.u64 = kOut + odd, c.r6.u64 = std::max(wide, 256u) + Below(2) * 256, c.r7.u64 = kHeights + 516 + 2 + odd, c.r9.u64 = wide, c.r10.u64 = rows;
    for (uint32_t k = 0; k < kOutLen; k += 4) W(kOut + k, rng());
    std::memcpy(before.data(), base + kOut, kOutLen);
    PPCContext g = c, m = c;
    auto t = C::now();
    __imp__sub_827EDD28(g, base);
    tg += std::chrono::duration<double>(C::now() - t).count();
    std::memcpy(game.data(), base + kOut, kOutLen);
    std::memcpy(base + kOut, before.data(), kOutLen);
    std::memset(base + (kOut >> 12), 1, kOutLen >> 12);
    t = C::now();
    const bool ran = banjo::hand::terrain::Directions(m, base);
    tn += std::chrono::duration<double>(C::now() - t).count();
    points += wide * rows;
    if (!ran) { ++declined; continue; }
    if (std::memcmp(game.data(), base + kOut, kOutLen) && bad++ < 8) {
      uint32_t count = 0, first = 0;
      for (uint32_t k = kOutLen; k-- > 0;) if (game[k] != base[kOut + k]) first = k, ++count;
      std::printf("  case %u (kind %u, %u x %u): %u bytes differ, first at %u: game %02X native %02X\n", n, kind, wide, rows, count, first, game[first], base[kOut + first]);
    }
    for (uint32_t p = 0; p < kOutLen; p += 4096)
      if (std::memcmp(base + kOut + p, before.data() + p, 4096) && base[(kOut + p) >> 12] != 0) ++unmarked;
  }
  // What it must leave to the game: directions written over the heights read, a row count or width of 0, a far level.
  uint32_t taken = 0;
  for (int k = 0; k < 4; ++k) {
    PPCContext c = Context();
    c.r3.u64 = kObject, c.r4.u64 = k == 3 ? 40 : 0, c.r5.u64 = k == 0 ? kHeights + 1000 : kOut, c.r6.u64 = 256, c.r7.u64 = kHeights + 516, c.r9.u64 = k == 1 ? 0 : 16, c.r10.u64 = k == 2 ? 0 : 16;
    taken += banjo::hand::terrain::Directions(c, base);
  }
  std::printf("directions: %u cases, %u different, %u declined, %u pages not marked, %u of 4 taken that are the game's; game %.1f ns, native %.1f ns a point\n", cases, bad, declined,
              unmarked, taken, tg / points * 1e9, tn / points * 1e9);
  return bad || declined || unmarked || taken;
}

int Worths() {
  uint32_t bad = 0, asked = 0, calls = 0;
  for (int round = 0; round < 3; ++round)  // worked out, then kept
    for (int32_t place = -3; place < 70; ++place)
      for (uint32_t need = 0; need < 70; ++need) {
        W(kObject, uint32_t(place)), W(kObject + 4, rng()), W(kObject + 8, need);
        PPCContext g = Context(), n = g;
        g.r3.u64 = n.r3.u64 = kObject;
        __imp__sub_82829FE8(g, base);
        banjo::hand::terrain::Worth(n, base, [&](PPCContext& c, uint8_t* b) { ++calls; __imp__sub_82829FE8(c, b); });
        ++asked;
        if (g.f1.u64 != n.f1.u64 && bad++ < 8) std::printf("  place %d, need %u: game %a kept %a\n", place, need, g.f1.f64, n.f1.f64);
      }
  std::printf("worths: %u asked, %u worked out by the game's code, %u different\n", asked, calls, bad);
  return bad != 0;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + 0x40000000, 0x1000000);
  CommitGuest(base + kStack, 0x100000);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  const int a = Heights(argc > 2 ? atoi(argv[2]) : 400), b = Worths();
  std::printf("%d of the generated code's own checks failed\n", g_failed_checks);
  return a || b || g_failed_checks;
}
