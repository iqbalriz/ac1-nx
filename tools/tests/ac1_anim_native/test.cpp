// ac1-nx (2026-12-26): the hand-written pose from an animation (app/src/cpu/hot/ac1_hand_anim.h) against the game's own generated
// code (extract.py: sub_8238D778 with every track reader and what they call), on the same random clips: every byte of the data and
// the store cards are compared. build_run.py builds and runs it as the PC build does, build_run_arm.py as the Switch build does
// (qemu-aarch64). test.exe <image> <calls> [seed]
#include <cstdint>
// blocks, blocks ended early by an earlier place, tracks searched for, lone keys, along the arc, readers left to the game
inline uint64_t g_ways[8];
#define AC1_ANIM_WAY(k, n) ((void)(::g_ways[(k)] += (n)))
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
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

REX_EXTERN(__imp__sub_8238D778);
REX_EXTERN(sub_821EE350);
REX_EXTERN(sub_821EE218);
REX_EXTERN(sub_821EE918);
REX_EXTERN(sub_821EE770);
REX_EXTERN(sub_821EF098);
REX_EXTERN(sub_821EEF40);
REX_EXTERN(sub_821EDCE8);
REX_EXTERN(sub_821EDB38);
REX_EXTERN(sub_821EFC50);
REX_EXTERN(sub_821EFA88);
REX_EXTERN(sub_821F0E08);
REX_EXTERN(sub_821F0B78);
REX_EXTERN(sub_821F17D8);
REX_EXTERN(sub_821F1580);
REX_EXTERN(sub_821F3A28);
REX_EXTERN(sub_821F39B0);
REX_EXTERN(sub_821F01F8);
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

namespace {
constexpr uint32_t kData = 0x40100000, kSize = 0x18000, kStack = 0x70100000, kStackLen = 0x10000;
constexpr uint32_t kSelf = kData + 0x100, kTarget = kData + 0x200, kLevel = kData + 0x300, kTimeAt = kData + 0x400, kClip = kData + 0x500, kSkeleton = kData + 0x600,
                   kLists = kData + 0x700, kRows = kData + 0x800, kEntries = kData + 0xA00, kTracks = kData + 0xE00, kHints = kData + 0x1200, kBones = kData + 0x1600,
                   kParts = kData + 0x1800, kReaders = kData + 0x2400, kPose = kData + 0x3000, kKeys = kData + 0x5000;
constexpr uint32_t kMost = 192;  // tracks
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
void H(uint32_t a, uint32_t v) { base[a] = uint8_t(v >> 8), base[a + 1] = uint8_t(v); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }

#define EACH(X) X(821EE350) X(821EE218) X(821EE918) X(821EE770) X(821EF098) X(821EEF40) X(821EDCE8) X(821EDB38) X(821EFC50) X(821EFA88) \
  X(821F0E08) X(821F0B78) X(821F17D8) X(821F1580) X(821F3A28) X(821F39B0) X(821F01F8)
struct Reader {
  uint32_t address;
  PPCFunc* function;
};
#define X(a) {0x##a##u, sub_##a},
const Reader kReader[] = {EACH(X)};
#undef X
constexpr uint32_t kReaderCount = 17;
// As the native's kForms: half-word times, alignment, bytes a key. The last: 12 bytes, byte times.
constexpr uint32_t kShape[kReaderCount][3] = {{1, 1, 3}, {0, 1, 3}, {1, 4, 4}, {0, 4, 4}, {1, 2, 6}, {0, 2, 6}, {1, 2, 2}, {0, 2, 2}, {1, 4, 12}, {0, 4, 12},
                                              {1, 4, 4}, {0, 4, 4}, {1, 2, 6}, {0, 2, 6}, {1, 1, 1}, {0, 1, 1}, {0, 4, 12}};
// How often each comes, as in the recordings; `any`: all alike.
constexpr uint32_t kOften[kReaderCount] = {140, 5, 7, 7, 40, 21, 38, 33, 5, 4, 147, 4, 1, 3, 1, 2, 2};
uint8_t g_type_of[kReaderCount];

void Readers() {
  uint8_t types[60];
  for (uint32_t i = 0; i < 60; ++i) types[i] = uint8_t(i);
  std::shuffle(types, types + 60, rng);
  for (uint32_t i = 0; i < kReaderCount; ++i) {
    g_type_of[i] = One(6) ? uint8_t(200 + i) : types[i];  // over 63: looked up each time
    const uint32_t at = kReaders + 32 * i;
    W(0x82CB1AA0u + 4 * g_type_of[i], at);
    W(at + 4, rng());
    W(at + 8, kReader[i].address);
  }
}
bool g_odd;           // numbers no clip has
float OddNumber(bool key = false) {
  static const uint32_t odd[] = {0,           0x80000000u, 1,           0x807FFFFFu, 0x00800000u, 0x7F800000u, 0xFF800000u, 0x7F7FFFFFu,
                                 0x1E3CE508u, 0x9E3CE508u, 0x5F000000u, 0x00012345u, 0x3F800000u, 0x7FC00000u};
  return std::bit_cast<float>(odd[Below(key ? 13 : 14)]);  // a key's: no NaN (see the native's head)
}
uint32_t g_tracks, g_longest;
// A track from `at` on: returns its end.
uint32_t Track(uint32_t at, uint32_t r, uint32_t longest, bool sorted) {
  const uint32_t *const shape = kShape[r], n = One(60) ? 0 : One(12) ? 1 : One(3) ? 1 + Below(4) : 2 + Below(40);
  base[at] = g_type_of[r];
  base[at + 1] = uint8_t(n);
  if (n == 0) return at + 2 + Below(4);
  std::vector<uint32_t> t(n - 1);
  const uint32_t most = std::min<uint32_t>(longest, shape[0] ? 0xFFFF : 0xFF);
  for (uint32_t& v : t) v = One(80) ? 0 : One(80) ? (shape[0] ? 0xFFFF : 0xFF) : Below(most + 1);
  if (sorted) std::sort(t.begin(), t.end());
  for (uint32_t i = 0; i + 1 < n; ++i)
    if (shape[0]) H(at + 2 + 2 * i, t[i]); else base[at + 2 + i] = uint8_t(t[i]);
  const uint32_t head = shape[0] ? 2 * n : n + 1, first = at + (head + shape[1] - 1) / shape[1] * shape[1], step = shape[2];
  for (uint32_t i = at + head; i < first; ++i) base[i] = uint8_t(rng());
  const bool near_each = One(3), alike = One(10);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t key = first + step * i;
    if (step == 12) {  // floats: three of a rotation's four, with the two bits
      float q[4];
      float len = 0;
      for (float& v : q) v = F(-1, 1), len += v * v;
      len = 1 / __builtin_sqrtf(len + 1e-9f);
      for (int k = 0; k < 3; ++k) {
        const float v = g_odd && One(20) ? OddNumber(true) : near_each && i ? std::bit_cast<float>(R(key - 12 + 4 * k)) + F(-0.02f, 0.02f) : One(30) ? F(-3, 3) : q[k] * len * 0.99f;
        W(key + 4 * k, (std::bit_cast<uint32_t>(v) & ~1u) | (std::isinf(v) ? 0 : rng() & 1));
      }
    } else {
      for (uint32_t k = 0; k < step; ++k) base[key + k] = uint8_t(rng());
      // The next key close to the last one, or the same.
      if (i && (alike || (near_each && !One(5)))) {
        std::memcpy(base + key, base + key - step, step);
        if (!alike) base[key + Below(step)] ^= uint8_t(1u << Below(7));
      }
    }
  }
  return first + step * n;
}
void Clip() {
  for (uint32_t i = 0; i < kSize; i += 4) W(kData + i, rng());
  Readers();
  g_odd = One(6);
  g_tracks = One(3) ? 1 + Below(6) : One(3) ? 1 + Below(kMost) : 1 + Below(40);
  const bool any = One(3), one_kind = One(12);
  g_longest = One(3) ? 1 + Below(12) : One(3) ? 0xFFFF : 30 + Below(400);
  const uint32_t kind = Below(kReaderCount);
  uint32_t at = kKeys, sum = 0;
  for (uint32_t v : kOften) sum += v;
  const bool sorted = !One(8);
  for (uint32_t i = 0; i < g_tracks; ++i) {
    uint32_t r = kind;
    if (!one_kind) {
      if (any) {
        r = Below(kReaderCount);
      } else {
        uint32_t k = Below(sum);
        for (r = 0; k >= kOften[r]; ++r) k -= kOften[r];
      }
    }
    if (at + 600 > kData + kSize) {  // no room: that many
      g_tracks = i;
      break;
    }
    W(kTracks + 4 * i, at);
    at = Track(at, r, g_longest, sorted);
    if (One(3)) at = (at + 3) & ~3u;
  }
  // The order: as it is, a few changed, or none; one number twice.
  const uint32_t order = Below(6);
  std::vector<uint32_t> bones(g_tracks);
  for (uint32_t i = 0; i < g_tracks; ++i) bones[i] = i;
  std::vector<uint32_t> list(g_tracks);
  for (uint32_t i = 0; i < g_tracks; ++i) list[i] = i;
  if (order == 0) std::shuffle(list.begin(), list.end(), rng);
  if (order == 1)
    for (uint32_t i = 0; i < 1 + g_tracks / 16; ++i) std::swap(bones[Below(g_tracks)], bones[Below(g_tracks)]);
  if (order == 2)
    for (uint32_t& v : list)
      if (One(8)) v = Below(g_tracks);
  const bool same_place = One(8), crooked = One(8);
  for (uint32_t i = 0; i < g_tracks; ++i) {
    W(kEntries + 4 * i, list[i] << 16 | i);
    H(kBones + 2 * i, bones[i]);
    H(kParts + 12 * i + 4, 16 * (same_place && One(6) ? Below(g_tracks) : i) + (crooked && One(3) ? Below(16) : 0));
  }
  for (uint32_t i = 0; i < 24; ++i) {
    const uint32_t first = Below(g_tracks);
    H(kRows + 14 * i, first);
    for (uint32_t k = 0; k < 6; ++k) H(kRows + 14 * i + 2 + 2 * k, One(30) ? 0 : 1 + Below(g_tracks - first));
  }
  W(kSelf + 4, kLevel);
  W(kSelf + 20, kTimeAt);
  W(kSelf + 28, kClip);
  W(kClip + 36, kTracks);
  W(kSelf + 40, kHints);
  W(kSelf + 56, kSkeleton);
  W(kSelf + 60, kLists);
  W(kSkeleton + 4, kParts);
  W(kSkeleton + 84, kBones);
  W(kLists, kEntries);
  W(kLists + 4, g_tracks << 18 | (rng() & 0x3FFFF));
  W(kLists + 40, kRows);
  W(kLists + 44, 24u << 18 | (rng() & 0x3FFFF));
  W(kTarget + 88, 0);
  W(kTarget + 96, kPose + (One(2) ? 0 : 0x3F0));
}
void Make(PPCContext& c, uint32_t call) {
  static float frame = 0;
  if (call % 8 == 0) {
    Clip();
    frame = F(0, float(g_longest));
    for (uint32_t i = 0; i < kMost; ++i) W(kHints + 4 * i, 0xFFFFFFFFu);
  }
  frame = One(6) ? F(0, float(g_longest) * 1.1f) : frame + F(0, 3);  // played on, or somewhere else
  if (frame > float(g_longest) * 1.2f) frame = 0;
  const float rate = One(10) ? F(1, 100) : 60.0f;
  Re(0x82C32444u, rate);
  Re(0x82CBAD70u, 1.0f / 60);
  Re(0x82CBAD74u, One(10) ? F(0.001f, 1) : 1.0f / 60);
  Re(kTimeAt + 4, One(300) ? OddNumber() : One(100) ? -F(0, 2) : frame / rate);
  if (One(40)) Re(One(3) ? 0x82C32444u : One(2) ? 0x82CBAD70u : 0x82CBAD74u, OddNumber());
  for (uint32_t i = 0; i < g_tracks; ++i)
    if (One(12)) W(kHints + 4 * i, One(4) ? 0xFFFFFFFFu : One(12) ? 200 + Below(300) : Below(44));
  // Which of the lists: the whole one, or one of the rows.
  W(kSelf + 16, One(3) ? 0xFFFFFFFFu : One(12) ? rng() : 1u << Below(26));
  W(kLevel + 96, rng() & ~(6u << 17));
  c.r3.u64 = kSelf;
  c.r4.u64 = kTarget;
  c.r5.u64 = 0xFFFFFFFFu;
  if (One(2)) c.fpscr.enableFlushMode();
}
int Compare(uint32_t calls) {
  std::vector<uint8_t> before(kSize), after(kSize);
  uint32_t declined = 0, bad = 0, unmarked = 0;
  uint64_t written = 0;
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
    __imp__sub_8238D778(a, base);
    tg += std::chrono::duration<double>(C::now() - t0).count();
    std::memcpy(after.data(), base + kData, kSize);
    std::memcpy(base + kData, before.data(), kSize);
    for (uint32_t k = 0x7000; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);  // the dead stack
    std::memset(base + (kData >> 12), 1, kSize >> 12);                      // the cards: not marked
    b.fpscr.setcsr(b.fpscr.csr);
    t0 = C::now();
    const bool ran = banjo::hand::n_8238D778::Walk(b, base);
    tn += std::chrono::duration<double>(C::now() - t0).count();
    if (((b.fpscr.getcsr() ^ b.fpscr.csr) & ~0x8003Fu) && bad++ < 12) std::printf("  call %u: the mode word is not what the context says\n", i);
    uint32_t first = ~0u, words = 0;
    const uint8_t* const want = ran ? after.data() : before.data();  // declined: nothing written
    for (uint32_t p = 0; p < kSize; p += 4096) {
      if (ran && std::memcmp(before.data() + p, want + p, 4096) && base[(kData + p) >> 12] != 0) ++unmarked;
      if (!std::memcmp(base + kData + p, want + p, 4096)) continue;
      for (uint32_t k = p; k < p + 4096; k += 4)
        if (std::memcmp(base + kData + k, want + k, 4)) {
          if (first == ~0u) first = k;
          ++words;
        }
    }
    for (uint32_t k = kPose - kData; k < kKeys - kData; k += 16) written += std::memcmp(before.data() + k, want + k, 16) != 0;
    b.fpscr.disableFlushMode();
    a.fpscr.setcsr(b.fpscr.csr);
    if (!ran) ++declined;
    if ((words || a.r1.u32 != b.r1.u32) && bad++ < 12) {
      uint32_t g = 0;
      if (words) std::memcpy(&g, want + first, 4);
      std::printf("  call %u%s%s: %u words differ, first at +%X: game %08X native %08X\n", i, ran ? "" : " (declined)", g_odd ? " (odd numbers)" : "", words,
                  first, __builtin_bswap32(g), words ? R(kData + first) : 0);
      if (first + kData >= kPose && first + kData < kKeys) {
        const uint32_t place = first + kData - R(kTarget + 96);
        for (uint32_t k = 0; k < g_tracks; ++k) {
          const uint32_t entry = R(kEntries + 4 * k), bone = R(kBones + 2 * ((entry & 0xFFFF) & ~1u)) >> ((entry & 1) ? 0 : 16) & 0xFFFF;
          const uint32_t part = R(kParts + 12 * bone + 4) >> 16;
          if ((part ^ place) & ~15u) continue;
          const uint32_t data = R(kTracks + 4 * (entry >> 16));
          uint32_t r = 0;
          while (r < kReaderCount && g_type_of[r] != base[data]) ++r;
          std::printf("    entry %u: reader %08X, %u keys, hint before %d, now %d; frame %f\n", k, r < kReaderCount ? kReader[r].address : 0, base[data + 1],
                      int(__builtin_bswap32(*(const uint32_t*)(before.data() + (kHints - kData) + 4 * (entry >> 16)))), int(R(kHints + 4 * (entry >> 16))),
                      double(std::bit_cast<float>(R(kTimeAt + 4)) * std::bit_cast<float>(R(0x82C32444u))));
          for (uint32_t j = 0; j < 4; ++j) {
            uint32_t x, y;
            const uint32_t w = (first & ~15u) + 4 * j;
            std::memcpy(&x, want + w, 4), std::memcpy(&y, base + kData + w, 4);
            std::printf("      %08X %08X\n", __builtin_bswap32(x), __builtin_bswap32(y));
          }
        }
      }
    }
    if (words) std::memcpy(base + kData, after.data(), kSize);  // the next call from the game's
  }
  std::printf("anim: %u calls, %llu places written, %u declined, %u different, %u pages not marked; game %.3f us, native %.3f us a call; ways:", calls,
              (unsigned long long)written, declined, bad, unmarked, tg / calls * 1e6, tn / calls * 1e6);
  for (uint64_t w : g_ways) std::printf(" %llu", (unsigned long long)w);
  std::puts("");
  return bad != 0 || unmarked != 0 || declined * 10 > calls;
}
}  // namespace

#ifdef _WIN32
static LONG WINAPI Fault(EXCEPTION_POINTERS* e) {  // where, instead of nothing
  const auto* const r = e->ExceptionRecord;
  if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
  std::printf("fault at image + %llX, %s guest %llX\n", (unsigned long long)((uint8_t*)r->ExceptionAddress - (uint8_t*)GetModuleHandleW(nullptr)),
              r->ExceptionInformation[0] ? "writing" : "reading", (unsigned long long)(r->ExceptionInformation[1] - (uintptr_t)base));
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
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x6000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  for (const Reader& r : kReader) REX_LOOKUP_FUNC(base, r.address) = r.function;
  REX_LOOKUP_FUNC(base, 0x8238CFE8u) = nullptr;
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  const int r = Compare(atoi(argv[2]));
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
