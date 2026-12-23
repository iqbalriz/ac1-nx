// ac1-nx (2026-12-23): the sound thread's hand-written natives (app/src/cpu/hot/ac1_hand_reverb.h, ac1_hand_resample.h, and the
// ramped mix of banjo_hand_natives.h, ac1_hand_xmemcpy.h) against the game's own generated code (extract.py), on the same random guest memory:
// every byte outside the callee's dead stack frame is compared. build_run.py builds and runs it (the PC build), build_run_arm.py the Switch build's code.
//   test.exe <image> <reverb calls> <resample calls> <mix calls> [seed]
// The room generator is tabletennis-nx's (natives/tabletennis/check, GPL-3.0).
#include "cpu/banjo_hot_prelude.h"

#define _CRT_SECURE_NO_WARNINGS
#ifdef _WIN32
#include <windows.h>
static uint8_t* ReserveGuest() { return (uint8_t*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE, PAGE_READWRITE); }
static void CommitGuest(uint8_t* at, size_t size) { VirtualAlloc(at, size, MEM_COMMIT, PAGE_READWRITE); }
#else  // the console's compiler, run by qemu-aarch64 (arm_host.cpp, build_run_arm.py)
uint8_t* ReserveGuest();
static void CommitGuest(uint8_t*, size_t) {}
#endif

#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

REX_EXTERN(__imp__sub_828B51E8);
REX_EXTERN(__imp__sub_828B8DA8);
REX_EXTERN(__imp__sub_828CF3E0);
REX_EXTERN(__imp__sub_82130C60);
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
uint8_t g_state[kNatives] = {2, 2, 2, 2, 2, 2, 2, 2, 2};
uint8_t Init(uint32_t) { return 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand

namespace {
constexpr uint32_t kData = 0x40100000, kSize = 0x80000, kStack = 0x70100000, kStackLen = 0x10000;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
constexpr uint32_t kRoom = 309712;

void MakeRoom(PPCContext& c, uint32_t call) {
  const uint32_t room = kData, in = kData + 0x4C000, out = kData + 0x4D000, ptrs = kData + 0x4FE00;
  auto word = [&](uint32_t o, uint32_t v) { W(room + o, v); };
  auto real = [&](uint32_t o, float v) { Re(room + o, v); };
  if (call % 40 == 0) {
    std::memset(base + room, 0, kRoom);
    real(92, F(0, 1)); real(96, F(0, 1));
    word(100, One(4) ? 1 + Below(2) : 0);
    for (uint32_t o : {104u, 65672u, 307600u, 308656u}) {
      const uint32_t mask = o > 300000 ? 255 : 16383;
      real(o + 4, One(2) ? 0.0f : F(0, 1));
      word(o + 8, Below(mask + 1));
      word(o + 12, One(2) ? R(room + o + 8) : Below(mask + 1));
      word(o + 16, One(2) ? R(room + o + 8) : Below(mask + 1));
      word(o + 24, mask == 255 ? 0 : 256 * Below(64));
    }
    for (uint32_t o : {131240u, 131272u}) real(o + 24, F(0, 1)), real(o + 28, F(0, 1));
    for (uint32_t o : {131304u, 131308u, 149424u, 149428u}) real(o, F(-1, 1));
    for (uint32_t o : {131312u, 149432u, 133940u, 152060u}) {
      const uint32_t n = o == 131312u || o == 149432u ? 512 : 2048;
      for (uint32_t k : {0u, 12u, 24u}) word(o + k, Below(n)), real(o + k + 4, F(-1, 1));
      word(o + 36, 256 * Below(n / 256));
    }
    auto allpass = [&](uint32_t o, uint32_t n, bool any) {
      word(o, One(6) ? Below(8) : Below(n));
      real(o + 4, F(-0.7f, 0.7f));
      real(o + 8, F(-0.7f, 0.7f));
      word(o + 16, any ? Below(n) : n <= 256 ? 0 : 256 * Below(n / 256));
    };
    for (uint32_t o : {133404u, 151524u}) allpass(o, 128, false);
    for (uint32_t o : {142176u, 160296u}) allpass(o, 256, false);
    for (uint32_t o : {143224u, 161344u, 299312u, 301384u, 303456u, 305528u}) allpass(o, 512, false);
    for (uint32_t o : {167544u, 169616u, 188212u, 190284u}) allpass(o, 512, true);
    for (uint32_t o : {208880u, 225316u, 254096u, 270532u}) allpass(o, 2048, true);
    for (uint32_t o : {233532u, 278748u}) allpass(o, 1024, true);
    for (uint32_t o : {217096u, 262312u}) {
      word(o, Below(2048));
      for (uint32_t k : {4u, 8u, 12u}) real(o + k, F(-0.7f, 0.7f));
      word(o + 20, Below(2048));
    }
    for (uint32_t o : {145296u, 163416u, 171772u, 192440u, 237652u, 282868u}) {
      const uint32_t n = o == 145296u || o == 163416u ? 1024 : 4096;
      for (uint32_t k : {0u, 12u}) word(o + k, One(5) ? Below(300) : Below(n)), real(o + k + 4, F(-0.6f, 0.6f));
      word(o + 24, n == 1024 ? 256 * Below(4) : Below(n));
    }
    for (uint32_t o : {171688u, 188188u, 192356u, 208856u}) word(o, Below(4)), real(o + 4, F(-0.6f, 0.6f));
    for (uint32_t o : {171712u, 192380u}) {
      word(o, Below(4));
      for (uint32_t k : {4u, 8u, 12u}) real(o + k, F(-0.6f, 0.6f));
    }
    for (uint32_t o : {171744u, 192412u, 254068u, 299284u}) {
      word(o, Below(4));
      for (uint32_t k : {8u, 12u}) real(o + k, F(-0.6f, 0.6f));
    }
  }
  const float scale = One(8) ? 1e-30f : 1.0f;
  for (uint32_t i = 0; i < 2 * 264; ++i) Re(in + 4 * i, One(200) ? -0.0f : F(-1, 1) * scale);
  if (One(6)) std::memset(base + in, 0, 2 * 1056);
  W(ptrs, in);
  W(ptrs + 4, in + 1056);
  for (uint32_t k = 0; k < 5; ++k) W(ptrs + 16 + 4 * k, out + 1024 * k);
  c.r3.u64 = room; c.r4.u64 = ptrs; c.r5.u64 = ptrs + 16; c.r6.u64 = 256;
}

void MakeResample(PPCContext& c, uint32_t) {
  const uint32_t st = kData + 0x100, src0 = kData + 0x1000, out0 = kData + 0x40000;
  for (uint32_t i = 0; i < 0x30000; i += 4) W(src0 + i, One(50) ? 0x80007FFFu : rng());
  const uint32_t count = One(4) ? 1 + Below(512) : 256, ch = 1 + Below(2), done = Below(100);
  const float step = One(4) ? 1.0f : One(3) ? 44100.0f / 48000.0f : F(0.05f, 4.0f);
  W(st, src0); W(st + 4, 1 + Below(20000)); W(st + 8, done); W(st + 12, (rng() & 0xFF00FFFFu) | ch << 16);
  W(st + 20, out0); W(st + 24, One(2) ? 256 : Below(600)); W(st + 28, 0);
  const float g = One(8) ? 0.0f : F(-1, 1) * (One(6) ? 1e-38f : 1.0f);
  Re(st + 36, g); Re(st + 40, One(2) ? g : F(-1, 1) * (One(6) ? 1e-38f : 1.0f));
  Re(st + 44, step); Re(st + 48, One(3) ? 0.0f : F(0, 1));
  c.r3.u64 = src0 + 2 * done * ch;
  c.r5.u64 = out0 + 16 * Below(8) + (One(8) ? 4 * Below(4) : 0);
  c.r6.u64 = count;
  c.r7.u64 = st;
}

void MakeMix(PPCContext& c, uint32_t) {
  const uint32_t src = kData + 0x1000, dst = One(6) ? src + 16 * Below(128) : kData + 0x3000, g = kData + 0x100;
  for (uint32_t i = 0; i < 0x4000; i += 4) Re(kData + 0x1000 + i, F(-1, 1) * (One(30) ? 1e-38f : 1.0f));
  for (uint32_t i = 0; i < 8; ++i) Re(g + 4 * i, F(-1, 1) * (i < 4 ? 1.0f : 0.01f));
  c.r3.u64 = dst; c.r4.u64 = src; c.r5.u64 = g; c.r6.u64 = g + 16;
  c.fpscr.enableFlushMode();  // as its caller (sub_828B89D0) has it
}

void MakeCopy(PPCContext& c, uint32_t) {
  for (uint32_t i = 0; i < 0x10000; i += 4) W(kData + i, rng());
  const uint32_t n = One(3) ? 1 + Below(40) : One(2) ? 1 + Below(400) : 1 + Below(9000), align = One(2) ? 0 : 15;
  c.r3.u64 = kData + 0x8000 + (Below(256) & ~15u) + (Below(16) & align);
  c.r4.u64 = kData + 0x1000 + (Below(256) & ~15u) + (Below(16) & align);
  c.r5.u64 = n;
}

using Fn = void (*)(PPCContext&, uint8_t*);
using Nat = bool (*)(PPCContext&, uint8_t*);
int Compare(const char* what, uint32_t calls, void (*make)(PPCContext&, uint32_t), Fn game, Nat native) {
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
    make(a, i);
    W(kStack + 0x8000 + 20, 0xDEADBEEF);
    b = a;
    std::memcpy(before.data(), base + kData, kSize);
    auto t0 = C::now();
    game(a, base);
    tg += std::chrono::duration<double>(C::now() - t0).count();
    const uint32_t home = R(kStack + 0x8000 + 20);
    std::memcpy(after.data(), base + kData, kSize);
    std::memcpy(base + kData, before.data(), kSize);
    W(kStack + 0x8000 + 20, 0xDEADBEEF);
    // The dead stack below the caller, where the game's run has just left its frame: garbage, or a native reading a value it
    // never wrote finds the game's (the reverb did: a full-scale buzz on the console, 2026-12-24).
    for (uint32_t k = 0x100; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
    b.fpscr.setcsr(b.fpscr.csr);
    t0 = C::now();
    const bool ran = native(b, base);
    tn += std::chrono::duration<double>(C::now() - t0).count();
    if (!ran) {
      ++declined;
    } else {
      uint32_t first = ~0u, n = 0;
      for (uint32_t k = 0; k < kSize; k += 4)
        if (std::memcmp(base + kData + k, after.data() + k, 4)) {
          if (first == ~0u) first = k;
          ++n;
        }
      if (n || home != R(kStack + 0x8000 + 20) || a.r1.u32 != b.r1.u32 || (a.r3.u32 != b.r3.u32 && make == MakeCopy)) {
        if (bad++ < 12) {
          uint32_t g = 0;
          if (n) std::memcpy(&g, after.data() + first, 4);
          std::printf("  %s call %u: %u words differ, first at +%u: game %08X native %08X\n", what, i, n, first,
                      __builtin_bswap32(g), n ? R(kData + first) : 0);
        }
      }
    }
    std::memcpy(base + kData, after.data(), kSize);
  }
  std::printf("%s: %u calls, %u declined, %u different; game %.2f us, native %.2f us a call\n", what, calls, declined, bad,
              tg / calls * 1e6, tn / calls * 1e6);
  return bad != 0 || declined * 2 > calls;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) return 2;
  base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 5 ? atoi(argv[5]) : 1);
  int r = Compare("reverb", atoi(argv[2]), MakeRoom, __imp__sub_828B51E8,
                  [](PPCContext& c, uint8_t* b) { return banjo::hand::n_828B51E8::Run(c, b); });
  r |= Compare("resample", atoi(argv[3]), MakeResample, __imp__sub_828CF3E0,
               [](PPCContext& c, uint8_t* b) { return banjo::hand::n_828CF3E0::Run(c, b); });
  r |= Compare("mix", atoi(argv[4]), MakeMix, __imp__sub_828B8DA8, [](PPCContext& c, uint8_t* b) {
    banjo::hot::Fast s;
    return banjo::hand::n_rex_XAudioMixFrameBufferChannel::Native(c, b, s);
  });
  r |= Compare("xmemcpy", atoi(argv[4]), MakeCopy, __imp__sub_82130C60, [](PPCContext& c, uint8_t* b) {
    banjo::hot::Fast s;
    return banjo::hand::n_82130C60::Native(c, b, s);
  });
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
