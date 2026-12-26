// ac1-nx (2026-12-26): the hand-written bones writer (app/src/ac1_bones_native.cpp) against the game's own generated code (extract.py:
// sub_827E1F08 with what it calls), on the same random parts, bind matrices and poses: every byte outside the callee's dead stack frame, the
// registers a caller may count on, the float mode, r3 being zero or not, and the store cards. Places in the ring are given by the
// game's sub_827E1A18 on both sides. build_run.py builds and runs it as the PC build does, build_run_arm.py as the Switch build does
// (qemu-aarch64). test.exe <image> <calls> [seed]
#define _CRT_SECURE_NO_WARNINGS
#include "ac1_bones_native.cpp"

#ifdef _WIN32
#include <windows.h>
static uint8_t* ReserveGuest() { return (uint8_t*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE, PAGE_READWRITE); }
static void CommitGuest(uint8_t* at, size_t size) { VirtualAlloc(at, size, MEM_COMMIT, PAGE_READWRITE); }
#else  // the console's compiler, run by qemu-aarch64 (../ac1_audio_natives/arm_host.cpp, build_run_arm.py)
uint8_t* ReserveGuest();
static void CommitGuest(uint8_t*, size_t) {}
#endif

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <random>
#include <vector>

REX_EXTERN(__imp__sub_827E1F08);
// The generated code's own checks (this build has them on): counted here, 0 wanted.
extern "C" {
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0, g_rex_lr_write_checked = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
unsigned long long g_rex_stack_vectors_compared = 0, g_rex_stack_lanes_compared = 0;
int g_failed_checks = 0;
void RexStackRangeBroken(unsigned long long) noexcept { ++g_failed_checks; std::puts("  stack range check"); }
void RexStackVectorMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; std::puts("  stack vector check"); }
void RexStackLaneMismatch(double, double) noexcept { ++g_failed_checks; std::puts("  stack lane check"); }
void RexLrWriteMismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  lr check"); }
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
bool& FLAGS_ac1_bones_native_storage_() {
  static bool on = true;
  return on;
}

namespace {
constexpr uint32_t kSize = 0x10000, kRingBytes = 0x4000, kRingSize = kRingBytes + 0x1000, kStack = 0x70100000, kStackLen = 0x10000;
constexpr uint32_t kRingObject = 0x82CC2E38;
// Two places for the game's data and two for the ring's memory: above 0xE0000000 the PC's addresses are a page further.
constexpr uint32_t kDataAt[] = {0x40100000, 0xE0200000}, kRingAt[] = {0xA0100000, 0xE0100000};
uint32_t kData, kRing;
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
float F(float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.0f; }
uint8_t* P(uint32_t a) { return REX_RAW_ADDR(a); }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(P(a), &v, 4); }
void H(uint32_t a, uint32_t v) { const uint8_t b[2] = {uint8_t(v >> 8), uint8_t(v)}; std::memcpy(P(a), b, 2); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, P(a), 4); return __builtin_bswap32(v); }
void Re(uint32_t a, float v) { W(a, std::bit_cast<uint32_t>(v)); }
bool Nan(uint32_t bits) { return (bits & 0x7FFFFFFFu) > 0x7F800000u; }
// Now and then a number no pose has: zeros of both signs, denormals, infinities, NaN (quiet and signalling), the largest.
constexpr uint32_t kOdd[] = {0,           0x80000000u, 1,           0x807FFFFFu, 0x00800000u, 0x7F800000u,
                             0xFF800000u, 0x7FC00000u, 0xFFC12345u, 0x7F800001u, 0xFFBFFFFFu, 0x7F7FFFFFu};
// Which of two different NaNs a product or a sum keeps is up to the compiler, in the game's code too: in every other call the only NaN is the one the
// processor makes itself, and nothing at all may differ.
#ifdef __aarch64__
constexpr uint32_t kOwnNan = 0x7FC00000u;
#else
constexpr uint32_t kOwnNan = 0xFFC00000u;
#endif
bool g_own_nan = false;
float OddOne() {
  const uint32_t v = kOdd[Below(12)];
  return std::bit_cast<float>(g_own_nan && Nan(v) ? kOwnNan : v);
}
float Odd(float v, uint32_t one_in) { return one_in && One(one_in) ? OddOne() : v; }

// Which ways were taken, so that a test of nothing shows.
enum Way { kThere, kNoPose, kNoBind, kShorts, kShortsCut, kFloats, kComposed, kScaled, kWrapped, kDeclined, kWays };
const char* const kNames[] = {"there already", "no pose", "bones without a bind matrix", "16-bit", "16-bit cut", "floats", "composed", "scaled",
                              "ring full", "declined"};
uint64_t g_ways[kWays];
uint8_t g_fill;           // what the ring's memory is filled with before a call
bool g_early = false;     // bones written before the place was made known
uint32_t g_placed = 0;

uint32_t kPart, kContext, kOwner, kMesh, kObject, kPose, kSkeleton, kOffsets, kRows, kPlaces, kSections, kDevice, kCommands, kBones, kBinds;

float Scale(bool calm) {
  if (calm) return 1.0f;
  switch (Below(12)) {
    case 0: return std::bit_cast<float>(std::bit_cast<uint32_t>(One(2) ? 1.0005f : 0.9995f) + Below(9) - 4);
    case 1: return std::bit_cast<float>(0x3F800000u + Below(5) - 2);
    case 2: return F(0.8f, 1.25f);
    case 3: return F(-3, 3);
    case 4: return OddOne();
    default: return 1.0f;
  }
}

// One section, its object and pose; the arguments. calm: what a scene has.
uint32_t Make(PPCContext& c, bool calm, uint32_t form, uint32_t bones) {
  kData = kDataAt[calm ? 0 : Below(2)], kRing = kRingAt[calm ? 0 : Below(2)];
  kPart = kData, kContext = kData + 0x20, kOwner = kData + 0x40, kMesh = kData + 0x60, kObject = kData + 0x100, kPose = kData + 0x400;
  kSkeleton = kData + 0x600, kOffsets = kData + 0x800, kRows = kData + 0xC00, kPlaces = kData + 0x1000, kSections = kData + 0x2000;
  kDevice = kData + 0x3000, kCommands = kData + 0x6800, kBones = kData + 0x7000, kBinds = kData + 0xC000;
  const uint32_t odd = calm || !One(3) ? 0 : 40;
  if (!calm && One(12)) kPose += 4 + 4 * Below(3);
  if (!calm && One(6)) kBones += One(3) ? 8 : One(2) ? 4 : 1 + Below(15);

  const uint32_t which = Below(6), section = kSections + 268 * which;
  *P(kPart + 12) = uint8_t(which);
  W(kContext + 4, kOwner), W(kOwner + 4, kDevice), W(kMesh, kSections);
  W(kObject + 156, !calm && One(24) ? 0 : kPose), Re(kObject + 172, Scale(calm));
  W(section, bones), W(section + 4, rng()), W(section + 8, rng());
  const uint32_t none = calm ? 0 : One(30) ? 1 : One(4) ? 5 : 0;  // bones without a bind matrix
  for (uint32_t i = 0; i < 32; ++i) {
    W(section + 12 + 4 * i, none && One(none) ? 0 : kBinds + 64 * Below(96) + (!calm && One(12) ? 4 + 4 * Below(15) : 0));
    W(section + 140 + 4 * i, Below(64));
  }
  for (uint32_t i = 0; i < 3; ++i) Re((kPose & ~15u) + 4 * i, Odd(F(-60, 60), odd));
  Re((kPose & ~15u) + 12, F(-1, 1));
  W(kPose + 88, form), W(kPose + 92, kSkeleton), W(kPose + 96, kBones);
  W(kSkeleton + 52, kOffsets), W(kSkeleton + 84, kRows), W(kSkeleton + 4, kPlaces);
  for (uint32_t i = 0; i < 64; ++i) H(kOffsets + 2 * i, !calm && One(40) ? 0xFFFF : Below(64));
  for (uint32_t i = 0; i <= 64; ++i) H(kRows + 2 * i, Below(64));
  for (uint32_t i = 0; i < 64 * 6 + 16; ++i) H(kPlaces + 2 * i, !calm && One(9) ? Below(0x3F00) : 32 * Below(64));
  if (form == 2)
    for (uint32_t i = 0; i < 65 * 8 + 8; ++i) H(kBones + 2 * i, One(16) ? (One(3) ? 0 : One(2) ? 0x8000 : 0x7FFF) : rng());
  else
    for (uint32_t i = 0; i < (calm || form == 0 ? 0x880u : 0x4100u) / 4; i += 4) {
      const float turn = F(0.4f, 0.6f);  // about a turn, or a place
      for (uint32_t k = 0; k < 4; ++k) Re((kBones & ~15u) + 4 * (i + k), Odd(i & 4 ? (One(2) ? turn : -turn) : F(-2, 2), odd));
    }
  for (uint32_t i = 0; i < 98; ++i)
    for (uint32_t r = 0; r < 4; ++r)
      for (uint32_t k = 0; k < 4; ++k)
        Re(kBinds + 64 * i + 16 * r + 4 * k, Odd(k == 3 ? (r == 3 ? 1.0f : 0.0f) : r == 3 ? F(-2, 2) : F(-1, 1), odd));

  // The ring: its memory, its size, the next free place, the frame, a fence, the first constant.
  uint32_t next = 4 * Below(kRingBytes / 64);
  if (!calm && One(8)) next = kRingBytes / 16 - Below(16) * 4;
  W(kRingObject, kRing), W(kRingObject + 4, kRingBytes / 16), W(kRingObject + 8, next), W(kRingObject + 12, rng());
  W(kRingObject + 16, One(2) ? 0 : rng()), W(kRingObject + 20, 120);
  if (!calm && One(3)) {
    W(section + 8, R(kRingObject + 12));  // this frame's are there
    W(section + 4, (4 * Below(kRingBytes / 64)) << 8 | (4 * bones & 255));
  }
  W(0x82000594, kData + 0x80), W(kData + 0x80, kDevice);
  W(kDevice + 48, kCommands), W(kDevice + 56, !calm && One(9) ? kCommands - 4 : kCommands + 0x30);
  c.r1.u64 = kStack + 0x8000;
  c.r3.u64 = kPart, c.r4.u64 = kContext, c.r5.u64 = kObject, c.r6.u64 = kMesh;
  if (calm || One(2)) c.fpscr.enableFlushMode();
  return section;
}

// What a caller of the function may count on.
void Forget(PPCContext& c) {
  for (PPCRegister* r : {&c.r0, &c.r3, &c.r4, &c.r5, &c.r6, &c.r7, &c.r8, &c.r9, &c.r10, &c.r11, &c.r12, &c.ctr}) r->u64 = 0;
  c.xer = {};
  c.cr0 = c.cr1 = c.cr2 = c.cr3 = c.cr4 = c.cr5 = c.cr6 = c.cr7 = {};
  for (uint32_t i = 0; i < 14; ++i) (&c.f0)[i].u64 = 0;
  std::memset((void*)&c.v0, 0, 64 * 16);
  c.fpscr.csr &= ~0x3Fu;  // (the low six bits of the PC's control word say what has ever happened: not compared)
  c.last_indirect_target = 0;
}
constexpr size_t kNamed = offsetof(PPCContext, v127) + 16;

struct Memory {
  std::vector<uint8_t> data = std::vector<uint8_t>(kSize), ring = std::vector<uint8_t>(kRingSize), object = std::vector<uint8_t>(64);
  uint8_t cards[2][16];
  void Take() {
    std::memcpy(data.data(), P(kData), kSize), std::memcpy(ring.data(), P(kRing), kRingSize), std::memcpy(object.data(), P(kRingObject), 64);
    std::memcpy(cards[0], base + (kData >> 12), 16), std::memcpy(cards[1], base + (kRing >> 12), 16);
  }
  void Put() const {
    std::memcpy(P(kData), data.data(), kSize), std::memcpy(P(kRing), ring.data(), kRingSize), std::memcpy(P(kRingObject), object.data(), 64);
  }
};
void SetCards() { std::memset(base + (kData >> 12), 1, 16), std::memset(base + (kRing >> 12), 1, 16); }

int Compare(uint32_t calls) {
  Memory before, game, native;
  uint32_t bad = 0;
  uint64_t bones_written = 0, words_nan = 0;
  for (uint32_t i = 0; i < calls; ++i) {
    static PPCContext a, b, was;
    std::memset((void*)&a, 0, sizeof a);
#ifndef _WIN32
    static const PPCContext fresh{};  // its ring pointers
    a = fresh;
#endif
    for (uint32_t k = 0; k < 18; ++k) (&a.r14)[k].u64 = rng(), (&a.f14)[k].u64 = rng();
    for (uint32_t k = 64 * 16; k < 128 * 16; k += 4) std::memcpy((uint8_t*)&a.v0 + k, &i, 4);
    a.lr = rng();
    a.fpscr.csr = a.fpscr.getcsr() & ~uint32_t(rex::ppc::FPSCRRegister::FlushMask);
    a.fpscr.setcsr(a.fpscr.csr);
    uint32_t bones = One(4) ? 1 + Below(32) : 1 + Below(9), form = One(3) ? 2 : One(3) ? 0 : One(3) ? 1 : One(2) ? 3 : 0x80000000u | Below(5);
    if (One(100)) bones = One(2) ? 0 : 33 + Below(60);
    g_own_nan = i & 1;
    const uint32_t section = Make(a, false, form, bones);
    if (One(200)) a.r1.u64 += 8;
    if (One(200)) W(kRingObject, kRing + 8);
    const uint32_t frame = R(kRingObject + 12), at = R(section + 8), pose = R(kObject + 156);
    const bool decline = bones - 1 >= 32 || (a.r1.u32 & 15) || (R(kRingObject) & 15);
    was = b = a;
    g_fill = uint8_t(1 + i % 199);
    std::memset(P(kRing), g_fill, kRingSize);
    before.Take();
    if (!decline) {
      SetCards();
      __imp__sub_827E1F08(a, base);
      game.Take();
      before.Put();
    }
    // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's.
    for (uint32_t k = 0x6000; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
    SetCards();
    b.fpscr.setcsr(b.fpscr.csr);
    g_early = false, g_placed = 0;
    const bool ran = ac1::bones::Native(b, base, 5);
    native.Take();
    if (ran == decline && bad++ < 12) std::printf("  call %u: %s\n", i, ran ? "not declined" : "declined");
    if (!ran) {  // nothing may have been written
      ++g_ways[kDeclined];
      if ((native.data != before.data || native.ring != before.ring || native.object != before.object || std::memcmp(&b, &was, kNamed)) && bad++ < 12)
        std::printf("  call %u: declined after a store\n", i);
      continue;
    }
    if (decline) continue;
    const uint32_t place = b.r3.u32;
    uint32_t words = 0, first = ~0u, nan = 0;
    for (uint32_t k = 0; k < kRingSize; k += 4) {
      uint32_t g, n;
      std::memcpy(&g, game.ring.data() + k, 4), std::memcpy(&n, native.ring.data() + k, 4);
      if (g == n) continue;
      if (!g_own_nan && Nan(__builtin_bswap32(g)) && Nan(__builtin_bswap32(n))) {
        ++nan;
        continue;
      }
      if (first == ~0u) first = k;
      ++words;
    }
    words_nan += nan;
    const bool zero = (a.r3.u32 == 0) != (place == 0);
    Forget(a), Forget(b);
    const bool registers = std::memcmp(&a, &b, kNamed) != 0;
    const bool cards = std::memcmp(game.cards, native.cards, sizeof game.cards) != 0;
    const bool placed = g_early || g_placed != (place ? 1u : 0u);
    if ((words || zero || registers || cards || placed || native.data != game.data || native.object != game.object) && bad++ < 12) {
      std::printf("  call %u: form %X, %u bones, scale %08X, r3 %08X: %u words of the ring differ, first at +%X (%08X / %08X)%s%s%s%s%s%s\n", i, form,
                  bones, R(kObject + 172), place, words, first, first == ~0u ? 0 : __builtin_bswap32(*(uint32_t*)(game.ring.data() + first)),
                  first == ~0u ? 0 : __builtin_bswap32(*(uint32_t*)(native.ring.data() + first)), zero ? ", r3" : "", registers ? ", registers" : "",
                  cards ? ", cards" : "", placed ? ", the order" : "", native.data != game.data ? ", the data" : "",
                  native.object != game.object ? ", the ring's object" : "");
    }
    // Which ways it went.
    if (!place) {
      ++g_ways[at == frame ? kThere : kWays - 1];
      continue;
    }
    bones_written += bones;
    g_ways[kWrapped] += place == kRing;
    if (!pose) { ++g_ways[kNoPose]; continue; }
    bool bind = false, none = false;
    for (uint32_t k = 0; k < bones; ++k) (R(section + 12 + 4 * k) ? bind : none) = true;
    g_ways[kNoBind] += none;
    if (!bind) continue;
    const bool scaled = std::fabs(double(std::bit_cast<float>(R(kObject + 172))) - 1.0) > 0.0005f;
    g_ways[kScaled] += scaled;
    ++g_ways[form == 2 ? (kBones & 7 ? kShortsCut : kShorts) : (scaled ? form == 1 : form != 0) ? kComposed : kFloats];
  }
  std::printf("bones: %u calls, %u different, %llu bones written, %llu words another NaN;", calls, bad, (unsigned long long)bones_written,
              (unsigned long long)words_nan);
  for (uint32_t w = 0; w < kWays; ++w) std::printf(" %s %llu%s", kNames[w], (unsigned long long)g_ways[w], w + 1 < kWays ? "," : "\n");
  for (uint32_t w = 0; w < kWays; ++w) bad += calls > 20000 && !g_ways[w];
  return bad != 0;
}

// The time of a call as a scene has them, everything in the caches.
void Time(uint32_t form, const char* name, uint32_t bones, float scale, bool there) {
  using C = std::chrono::steady_clock;
  double t[2] = {};
  constexpr uint32_t kRounds = 40, kEach = 2000;
  for (uint32_t round = 0; round < kRounds; ++round) {
    static PPCContext c;
    c = PPCContext{};
    c.fpscr.csr = c.fpscr.getcsr();
    const uint32_t section = Make(c, true, form, bones);
    Re(kObject + 172, scale);
    const PPCContext call = c;
    for (uint32_t side : {round & 1, ~round & 1}) {
      const auto t0 = C::now();
      for (uint32_t i = 0; i < kEach; ++i) {
        c.r3 = call.r3, c.r4 = call.r4, c.r5 = call.r5, c.r6 = call.r6;
        W(section + 8, there ? R(kRingObject + 12) : 0), W(kDevice + 48, kCommands);
        if (!side) __imp__sub_827E1F08(c, base);
        else ac1::bones::Native(c, base, 5);
      }
      t[side] += std::chrono::duration<double>(C::now() - t0).count();
    }
  }
  std::printf("  %-34s game %6.1f ns, by hand %6.1f ns a call\n", name, t[0] / (kRounds * kEach) * 1e9, t[1] / (kRounds * kEach) * 1e9);
}
}  // namespace

// The game's lock around the ring (one thread here), and its waits for room.
extern "C" {
REX_FUNC(__imp__sub_82130748) {}
REX_FUNC(__imp__sub_821307E0) {}
REX_FUNC(sub_82132D38) {}
REX_FUNC(sub_82132E10) {
  ctx.r3.u64 = kCommands + 0x10;
  W(kDevice + 48, ctx.r3.u32);
}
}

// The native says that it has the place: the record must have it and this frame's number, and no bone may be there yet.
void ac1::bones::Place(int mark, uint32_t record, uint32_t object) {
  ++g_placed;
  const uint32_t at = R(kRingObject) + (R(record) >> 4 & 0x0FFFFFF0u), bytes = (R(record) & 255) * 16;
  g_early |= mark != 5 || object != kObject || R(record + 4) != R(kRingObject + 12);
  for (uint32_t i = 0; i < bytes && g_fill; ++i) g_early |= *P(at + i) != g_fill;
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ::base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  for (uint32_t at : {kDataAt[0], kDataAt[1], kRingAt[0], kRingAt[1], kStack}) CommitGuest(base + at, 0x20000);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  const int r = Compare(atoi(argv[2]));
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  g_fill = 0;
  Time(2, "16-bit, 6 bones", 6, 1.0f, false);
  Time(2, "16-bit, 6 bones, scaled", 6, 1.05f, false);
  Time(2, "16-bit, 32 bones", 32, 1.0f, false);
  Time(0, "floats, 6 bones", 6, 1.0f, false);
  Time(1, "composed, 6 bones", 6, 1.0f, false);
  Time(2, "there already", 6, 1.0f, true);
  return r;
}
