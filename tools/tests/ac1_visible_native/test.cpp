// ac1-nx (2026-12-25): the hand-written visibility test (app/src/cpu/hot/ac1_hand_visible.h) against the game's own generated
// code (extract.py: sub_827D81C8 with what it calls), on the same random objects and views: r3 and every byte outside the
// callee's dead stack frame are compared. build_run.py builds and runs it as the PC build does, build_run_arm.py as the
// Switch build does (qemu-aarch64). test.exe <image> <calls> [seed]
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

REX_EXTERN(__imp__sub_827D81C8);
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
constexpr uint32_t kView = kData + 0x1000, kObject = kData + 0x3000, kTable = kData + 0x4000;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
// Now and then a number no scene has: zeros of both signs, denormals, infinities, a NaN.
float Odd(float v, uint32_t one_in) {
  static const uint32_t odd[] = {0, 0x80000000u, 1, 0x807FFFFFu, 0x00800000u, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x7F7FFFFFu};
  return one_in && One(one_in) ? std::bit_cast<float>(odd[Below(9)]) : v;
}
uint64_t g_ways[8];  // how often each way out was taken, so that a test of nothing shows

void Make(PPCContext& c, uint32_t call) {
  const uint32_t odd = call % 4 == 3 ? 12 : 0;
  if (call % 16 == 0) {  // a view: boxes of planes that look inwards about the middle, some of them tight
    for (uint32_t set : {0u, 96u, 192u, 288u, 384u}) {
      const float size = set == 0 ? F(20, 120) : F(3, 150);
      for (uint32_t k = 0; k < 6; ++k) {
        float n[3];
        for (uint32_t i = 0; i < 3; ++i) n[i] = (i == k / 2 ? (k & 1 ? 1.0f : -1.0f) : F(-0.4f, 0.4f));
        const float len = One(4) ? F(0.5f, 2.0f) : 1.0f / __builtin_sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (uint32_t i = 0; i < 3; ++i) Re(kView + set + 16 * k + 4 * i, Odd(One(9) ? 0.0f : n[i] * len, odd));
        Re(kView + set + 16 * k + 12, Odd(-size * F(0.6f, 1.4f), odd));
      }
    }
    for (uint32_t i = 0; i < 4; ++i) Re(kView + 480 + 4 * i, Odd(i == 3 ? 0.0f : F(-1, 1), odd));
    for (uint32_t i = 0; i < 4; ++i) Re(kView + 496 + 4 * i, Odd(i == 3 ? (One(2) ? 1.0f : 0.0f) : F(-60, 60), odd));
    for (uint32_t k = 0; k < 3; ++k) W(kView + 696 + 12 * k, kTable + 0x800 * k);
    for (uint32_t at : {728u, 732u, 736u, 740u}) Re(kView + at, Odd(F(0, 160), odd));
    const uint32_t some = One(3) ? 0 : One(2) ? 0x01010101u : 0xFFFFFFFFu;
    for (uint32_t i = 0; i < 0x2000; i += 4) W(kTable + i, rng() & some & rng());
  }
  // The constants of the box tests (made at the game's start): which numbers of a corner are fixed, and what they are.
  for (uint32_t i = 0; i < 4; ++i) {
    W(0x82CC28E0u + 4 * i, i == 3 ? 0xFFFFFFFFu : One(200) ? rng() : 0);
    Re(0x82CC28F0u + 4 * i, i == 3 ? 1.0f : 0.0f);
  }
  const float big = One(5) ? 80.0f : 6.0f;
  float at[3];
  for (float& v : at) v = F(-130, 130);
  for (uint32_t i = 0; i < 4; ++i) {
    const float half = i == 3 ? 0.0f : F(0, big), mid = i == 3 ? (One(2) ? 1.0f : 0.0f) : at[i];
    Re(kObject + 4 * i, Odd(mid - half, odd));
    Re(kObject + 16 + 4 * i, Odd(mid + half, odd));
  }
  if (One(12)) std::memcpy(base + kObject, base + kView + 496, 16), std::memcpy(base + kObject + 16, base + kView + 496, 16);  // the eye in it
  for (uint32_t o = 32; o < 176; o += 4) W(kObject + o, rng());
  uint32_t flags = rng() & ~0x20u;
  if (One(16)) flags |= 0x20u;
  if (One(2)) flags &= ~0xC00u;
  if (!One(4)) flags |= 8u;
  if ((flags >> 26 & 3u) == 3u) flags &= ~(1u << 26);  // three tables: the fourth's place is a distance limit
  W(kObject + 160, flags);
  c.r3.u64 = kObject;
  c.r4.u64 = One(3) ? rng() & 0x7Fu : (One(2) ? 0x42u : 0x02u) | (rng() & 0x50u);
  c.r5.u64 = One(2) ? 0 : 1u << Below(8);
  c.r6.u64 = kView;
  c.r7.u64 = rng();
  c.r8.u64 = rng();
  c.r9.u64 = rng();
  c.r10.u64 = rng();
  if (One(2)) c.fpscr.enableFlushMode();  // either way: its callers leave it as they had it
}

int Compare(uint32_t calls) {
  std::vector<uint8_t> before(kSize), after(kSize);
  uint32_t declined = 0, bad = 0;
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
    a.r13.u64 = kStack;
    Make(a, i);
    b = a;
    std::memcpy(before.data(), base + kData, kSize);
    auto t0 = C::now();
    __imp__sub_827D81C8(a, base);
    tg += std::chrono::duration<double>(C::now() - t0).count();
    std::memcpy(after.data(), base + kData, kSize);
    std::memcpy(base + kData, before.data(), kSize);
    // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's (the reverb did).
    for (uint32_t k = 0x7000; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
    b.fpscr.setcsr(b.fpscr.csr);
    t0 = C::now();
    const bool ran = banjo::hand::n_827D81C8::Run(b, base);
    tn += std::chrono::duration<double>(C::now() - t0).count();
    ++g_ways[a.r3.u32 == 36 ? 0 : a.r3.u32 & 0x20 ? 1 : a.r3.u32 & 0x10 ? (R(kObject + 148) >> 24 & 0xE ? 3 : 2) : 4];
    if (!ran) {
      ++declined;
      continue;
    }
    uint32_t first = ~0u, n = 0;  // (the low six bits of the PC's control word say what has ever happened: not compared)
    for (uint32_t k = 0; k < kSize; k += 4)
      if (std::memcmp(base + kData + k, after.data() + k, 4)) {
        if (first == ~0u) first = k;
        ++n;
      }
    if ((n || a.r3.u64 != b.r3.u64 || a.r1.u32 != b.r1.u32 || (a.fpscr.csr ^ b.fpscr.csr) & ~0x3Fu) && bad++ < 12) {
      uint32_t g = 0;
      if (n) std::memcpy(&g, after.data() + first, 4);
      std::printf("  call %u: r3 %llX / %llX, csr %X / %X, %u words differ, first at +%X: game %08X native %08X\n", i,
                  (unsigned long long)a.r3.u64, (unsigned long long)b.r3.u64, unsigned(a.fpscr.csr), unsigned(b.fpscr.csr), n, first,
                  __builtin_bswap32(g), n ? R(kData + first) : 0);
    }
  }
  std::printf("visible: %u calls, %u declined, %u different; game %.3f us, native %.3f us a call; ways out:", calls, declined, bad,
              tg / calls * 1e6, tn / calls * 1e6);
  for (uint64_t w : g_ways) std::printf(" %llu", (unsigned long long)w);
  std::puts("");
  return bad != 0 || declined * 2 > calls;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  const int r = Compare(atoi(argv[2]));
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
