// ac1-nx (2026-12-25): the hand-written constant uploads (app/src/cpu/hot/ac1_hand_constants.h) against the game's own generated
// code (extract.py: sub_821368B0 and sub_82136770 with the device's writers), on the same random blocks: r3, r4 and every byte
// outside the callee's dead stack frame are compared. build_run.py builds and runs it as the PC build does, build_run_arm.py as
// the Switch build does (qemu-aarch64). test.exe <image> <calls> [seed]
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

REX_EXTERN(__imp__sub_821368B0);
REX_EXTERN(__imp__sub_82136770);
// The generated code's own checks (this build has them on): counted here, 0 wanted.
extern "C" {
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
int g_failed_checks = 0;
void RexRoMismatch(unsigned a) noexcept { if (g_failed_checks++ < 5) std::printf("  constant at %08X differs from the image\n", a); }
void RexR1Mismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  r1 check"); }
void RexFlushFlowMismatch(int on) noexcept { ++g_failed_checks; std::printf("  flush check (%d)\n", on); }
}
namespace rex::syscount {
void Census(unsigned, uint64_t) {}
void CensusDenormalSite(uint64_t) {}
void CensusFpuRegionEnd(unsigned) {}
void CensusSite(unsigned) {}
}  // namespace rex::syscount
namespace banjo::hand {
uint8_t g_state[kNatives] = {2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
uint8_t Init(uint32_t) { return 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand

namespace {
constexpr uint32_t kData = 0x40100000, kSize = 0x10000, kStack = 0x70100000, kStackLen = 0x10000;
constexpr uint32_t kBlock = kData + 0x1000, kDevice = kData + 0x4000, kValues = kData + 0x8000;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
uint64_t g_ways[4];  // nothing to do, nothing differs, some of it, all of it

void Make(PPCContext& c, uint32_t call, bool pixel) {
  const uint32_t end = pixel ? 224 : 256, copy = kBlock + (pixel ? 4112 : 16);
  if (call % 64 == 0)
    for (uint32_t a = kData; a < kData + kSize; a += 4) W(a, rng());
  W(kDevice, rng() & rng() & rng()), W(kDevice + 4, rng() & rng() & rng());
  W(kDevice + 8, rng() & rng() & rng()), W(kDevice + 12, rng() & rng() & rng());
  uint32_t block = kBlock, device = kDevice, values = kValues + 16 * Below(8);
  uint32_t count = One(3) ? 1 + Below(4) : One(2) ? 4 : One(4) ? 1 + Below(end) : 1 + Below(40);
  uint32_t start = One(6) ? 0 : Below(end);
  if (start + count > end && !One(12)) start = Below(end - count + 1);
  const uint32_t kind = Below(5);  // which entries differ: none, a few, half, nearly all, all
  for (uint32_t k = 0; k < count && start + k < end; ++k) {
    const bool differs = kind == 4 || (kind && Below(16) < (kind == 1 ? 2u : kind == 2 ? 8u : 14u));
    for (uint32_t i = 0; i < 4; ++i) W(values + 16 * k + 4 * i, R(copy + 16 * (start + k) + 4 * i));
    if (differs) W(values + 16 * k + 4 * Below(4), rng() >> Below(32));
  }
  if (One(40)) count = One(2) ? 0 : rng();             // nothing; or a count that wraps around with the start
  if (One(60)) start = One(2) ? end + Below(9) : 0u - Below(300);
  if (One(80)) values += One(2) ? 4 : 8;               // what the native leaves to the game: not aligned,
  if (One(90)) device += 0x2008;                       // or one block in another one
  if (One(90)) device = block + 16 + 16 * Below(500);  // (not on it: the game would write over its own pointer)
  if (One(90)) values = block + 16 * Below(500);
  if (One(90)) values = device + 16 * Below(600);
  W(block + 4, device);
  c.r3.u64 = block;
  c.r4.u64 = start;
  c.r5.u64 = values;
  c.r6.u64 = count;
}

int Compare(uint32_t calls, bool pixel) {
  std::vector<uint8_t> before(kSize), after(kSize);
  uint32_t declined = 0, bad = 0;
  double tg = 0, tn = 0;
  using C = std::chrono::steady_clock;
  std::memset(g_ways, 0, sizeof g_ways);
  for (uint32_t i = 0; i < calls; ++i) {
    static PPCContext a, b;
    std::memset((void*)&a, 0, sizeof a);
#ifndef _WIN32
    static const PPCContext fresh{};  // its ring pointers
    a = fresh;
#endif
    a.fpscr.csr = a.fpscr.getcsr();
    a.r1.u64 = kStack + 0x8000;
    a.r13.u64 = kStack;
    Make(a, i, pixel);
    const uint32_t count = a.r6.u32, block = a.r3.u32;
    if (count > 256 && count < 0xFFFFFF00u && uint32_t(a.r4.u32 + count) <= 256) a.r6.u64 = 0;  // no test runs through 4 GB
    b = a;
    std::memcpy(before.data(), base + kData, kSize);
    auto t0 = C::now();
    (pixel ? __imp__sub_82136770 : __imp__sub_821368B0)(a, base);
    tg += std::chrono::duration<double>(C::now() - t0).count();
    std::memcpy(after.data(), base + kData, kSize);
    std::memcpy(base + kData, before.data(), kSize);
    // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's.
    for (uint32_t k = 0x7C00; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
    // The store cards: a page the game marks must be marked by the native as well.
    static uint8_t cards[kSize >> 12];
    std::memcpy(cards, base + (kData >> 12), sizeof cards);
    std::memset(base + (kData >> 12), 1, sizeof cards);
    t0 = C::now();
    const bool ran = pixel ? banjo::hand::constants::Upload<4112, 6016, 8, 224, false>(b, base)
                           : banjo::hand::constants::Upload<16, 1920, 0, 256, true>(b, base);
    tn += std::chrono::duration<double>(C::now() - t0).count();
    uint32_t n = 0, first = ~0u;
    for (uint32_t k = 0; k < kSize; k += 4)
      if (std::memcmp(base + kData + k, after.data() + k, 4)) {
        if (first == ~0u) first = k;
        ++n;
      }
    if (!ran) {  // declined: nothing may have been written
      ++declined;
      if (std::memcmp(base + kData, before.data(), kSize) && bad++ < 12) std::printf("  call %u: declined after a store\n", i);
      std::memcpy(base + kData, after.data(), kSize);
      std::memset(base + (kData >> 12), 1, sizeof cards);
      continue;
    }
    uint32_t cards_missing = 0;
    for (uint32_t p = 0; p < sizeof cards; ++p)
      cards_missing += std::memcmp(before.data() + (p << 12), after.data() + (p << 12), 4096) != 0 && base[(kData >> 12) + p] != 0;
    std::memset(base + (kData >> 12), 1, sizeof cards);
    const bool moved = a.r3.u32 != block;
    ++g_ways[!moved ? (count ? 1 : 0) : n == 0 && std::memcmp(before.data(), after.data(), kSize) ? 2 : 3];
    if ((n || cards_missing || a.r3.u64 != b.r3.u64 || a.r4.u64 != b.r4.u64 || a.r1.u32 != b.r1.u32 ||
         (a.fpscr.csr ^ b.fpscr.csr) & ~0x3Fu) && bad++ < 12)
      std::printf("  call %u: r3 %llX / %llX, r4 %llX / %llX, %u words differ, first at +%X, %u cards missing\n", i,
                  (unsigned long long)a.r3.u64, (unsigned long long)b.r3.u64, (unsigned long long)a.r4.u64,
                  (unsigned long long)b.r4.u64, n, first, cards_missing);
  }
  std::printf("%s: %u calls, %u declined, %u different; game %.4f us, native %.4f us a call; ways out:", pixel ? "pixel" : "vertex",
              calls, declined, bad, tg / calls * 1e6, tn / calls * 1e6);
  for (uint64_t w : g_ways) std::printf(" %llu", (unsigned long long)w);
  std::puts("");
  return bad != 0 || declined * 5 > calls;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  std::memset(base + (kData >> 12), 1, kSize >> 12);
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  const int r = Compare(atoi(argv[2]), false) | Compare(atoi(argv[2]), true);
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
