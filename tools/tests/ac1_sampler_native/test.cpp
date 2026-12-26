// ac1-nx (2026-12-26): the natives of a drawing's sampler states (app/src/cpu/hot/ac1_hand_sampler.h) and of a drawing job's state
// reset (ac1_hand_reset.h) with their renderer's side (d3d/ac1_sampler_native.cpp), against the game's own generated code on the
// renderer's own setters (extract.py, renderer.cpp), on the same random blocks. Compared: every byte of the state block, the device,
// the textures and what lies around them, the registers a caller may read, the number mode, the store cards, the chunks marked and
// the setter log. build_run.py builds and runs it as the PC build does, build_run_arm.py as the Switch build does (qemu-aarch64).
// test.exe <image> <calls> [seed]
#include "cpu/banjo_hot_prelude.h"

#include "renut_engine/gpu/d3d/d3d_native.h"
#include "renut_engine/gpu/ssasr_host50.h"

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
#include <iterator>
#include <random>
#include <vector>

REX_EXTERN(__imp__sub_82137188);
REX_EXTERN(__imp__sub_827E05D8);
REX_EXTERN(__imp__sub_821334D0);
// The generated code's own checks (this build has them on): counted here, 0 wanted.
extern "C" {
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
unsigned long long g_rex_stack_vectors_compared = 0, g_rex_stack_lanes_compared = 0;
int g_failed_checks = 0;
void RexStackRangeBroken(unsigned long long) noexcept { ++g_failed_checks; std::puts("  stack range check"); }
void RexStackVectorMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; std::puts("  stack vector check"); }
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
uint8_t g_state[kNatives];
uint8_t Init(uint32_t) { return 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand
namespace banjo::renut_gpu::detail {
extern int8_t g_active;
}
extern bool g_null_clears_fetch;

namespace {
namespace native = renut::gpu::native;
namespace off = native::off;
namespace hand = banjo::hand;

constexpr uint32_t kData = 0x40100000, kSize = 0x10000, kStack = 0x70100000, kStackLen = 0x10000;
constexpr uint32_t kBlock = kData + 0x1000, kDevice = kData + 0x4000, kDeviceSize = 0x5800, kTextures = kData + 0xA000,
                   kMaterial = kData + 0xB000, kValues = kData + 0xB100;
constexpr uint32_t kTable = 0x82BFBD0C;
enum { kChanged, kUsed, kResetAll, kKinds };  // sub_82137188, sub_827E05D8, sub_821334D0
const char* const kNames[] = {"sub_82137188", "sub_827E05D8", "sub_821334D0"};
uint8_t* base;
uint8_t shadow[kDeviceSize];
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
bool One(uint32_t n) { return Below(n) == 0; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }
uint64_t R64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return __builtin_bswap64(v); }

uint32_t Garbage() {
  static const uint32_t odd[] = {0x7FC00000, 0x7F800001, 0xFFC12345, 0x7F800000, 0xFF800000, 0x00000001, 0x807FFFFF, 0x80000000,
                                 0x3F800000, 0xBF000000, 0x42000000, 0x44A00000, 0x4F000000, 0xCF000001, 0x5F000000, 0x3D000000};
  switch (Below(6)) {
    case 0: return 0;
    case 1: return rng();
    case 2: return rng() & rng() & rng();
    case 3: return Below(20);
    case 4: return odd[Below(std::size(odd))];
    default: return rng() | rng();
  }
}

struct Plain {};
uint32_t g_slot;

// How the renderer runs: mostly as in the game now (a recording device with a slot of its own, every switch on), else any mix.
void SetMode() {
  native::SetterHot& h = native::g_setter_hot;
  const bool usual = !One(3);
  g_slot = usual || One(2) ? 1 + Below(native::kTouchSlots - 1) : native::kTouchSlots + Below(native::kTouchSinks);
  native::g_touch_map[native::TouchMapIndex(kDevice)] = uint64_t(kDevice) << 32 | g_slot;
  native::g_touch_compare = usual || !One(4);
  native::g_tags_apart = usual || One(2);
  native::g_chain_tags_apart_slot = !usual && One(2) ? g_slot : ~0u;
  native::g_chain_prefetch_slot = !usual && One(2) ? g_slot : ~0u;
  native::g_chain_shadow = shadow;
  native::g_log_slot = !usual && One(2) ? g_slot : ~0u;
  native::SyncSetterHot();
  h.on = usual || One(2);
  h.fixed_states = usual || One(2);
  h.fixed_samplers = usual || One(2);
  h.round3 = usual ? 0x7F : uint8_t(rng());
  h.round4 = usual ? 0x10 : uint8_t(rng());
  h.dev_on = !usual && One(3);
  h.dev_va = usual || One(2) ? 0 : kDevice;
  h.dev_slot = g_slot;
  h.dev_bytes = base + kDevice;
  if (h.dev_on) h.dev_va = kDevice;
  for (bool& on : ssasr::host50::g_switches.on) on = usual || !One(5);
}

uint32_t Filter() { return One(12) ? Garbage() : One(4) ? 4 + Below(3) : Below(3); }

// A call's blocks: often the ones the call before left with a few words changed (what the game does), else new ones.
void Make(PPCContext& c, uint32_t call, int kind) {
  if (call % 16 == 0) {
    for (uint32_t a = kData; a < kData + kSize; a += 4) W(a, Garbage());
  } else {
    for (uint32_t n = One(3) ? 0 : Below(One(4) ? 200 : 12); n; --n) {
      static const uint32_t ranges[][2] = {{0, 0x28}, {0x480, 0x270}, {0x780, 0x2000}, {0x2780, 0x300}, {0x2E40, 0xC4}, {0x3090, 0x104}, {0, 0x4000}};
      const auto& r = ranges[Below(std::size(ranges))];
      W(kDevice + r[0] + (Below(r[1]) & ~3u), Garbage());
    }
    for (uint32_t n = Below(12); n; --n) W(kBlock + (Below(8448) & ~3u), Garbage());
    for (uint32_t n = Below(4); n; --n) W(kTextures + (Below(0x1000) & ~3u), Garbage());
  }
  if (!One(3))
    for (uint32_t k = 0; k < 40; k += 4) W(kDevice + k, 0);  // nothing pending: only the marks name what changed
  static const uint32_t setters[] = {0x82137268, 0x821372A0, 0x821372D8, 0x8214BBA0, 0x82134BE8, 0x82134CA8, 0x82137310};
  for (uint32_t k = 0; k < std::size(setters); ++k) W(kDevice + 0x1D4 + 4 * k, setters[k]);
  for (uint32_t s = 0; s < 26; ++s) W(kDevice + off::Textures + 4 * s, One(3) ? 0 : kTextures + 64 * Below(48));
  for (uint32_t t = 0; t < 5; ++t) W(kDevice + off::RenderTargets + 4 * t, One(3) ? 0 : kTextures + 64 * Below(48));
  for (uint32_t t = 0; t < 5; ++t)  // formats that the high-precision blend changes, and others
    if (One(3)) W(kDevice + off::Color0Info + 4 * t, (R(kDevice + off::Color0Info + 4 * t) & ~0xF0000u) | (One(2) ? 10 + 2 * Below(2) : Below(16)) << 16);
  if (One(3)) W(kDevice + off::FenceTag, 0);
  W(kBlock + 4, kDevice);
  W(kBlock + 8336, One(4) ? Garbage() : rng() & rng() & rng() & 0xFFFF);
  if (One(2)) W(kBlock + 8344, One(2) ? 0 : ~0u), W(kBlock + 8348, One(2) ? 0 : ~0u);
  W(kBlock + 8372, One(2) ? 0 : Garbage());
  W(kBlock + 8376, Filter());
  W(kBlock + 8380, Filter());
  W(kBlock + 8392, One(8) ? Garbage() : 1u << Below(5));
  W(kMaterial + 8, (One(6) ? 0 : One(4) ? rng() : rng() & rng() & rng()) << 16 | (One(3) ? 0x8000u : 0) | Below(0x8000));
  if (One(2))  // the pixel constant: as the block has it
    std::memcpy(base + kValues + 48, base + kBlock + 4112 + 256, 16);
  else if (One(2))
    W(kValues + 48 + 4 * Below(4), rng());
  c.r3.u64 = kind == kUsed ? kMaterial : kBlock;
  c.r4.u64 = kBlock;
  c.r5.u64 = kValues + Below(16);  // (its low bits do not count)
}

bool Native(int kind, PPCContext& c) {
  Plain s;
  return kind == kChanged ? hand::n_82137188::Native(c, base, s) : kind == kUsed ? hand::n_827E05D8::Native(c, base, s)
                                                                                 : hand::n_821334D0::Native(c, base, s);
}
void Game(int kind, PPCContext& c) {
  (kind == kChanged ? __imp__sub_82137188 : kind == kUsed ? __imp__sub_827E05D8 : __imp__sub_821334D0)(c, base);
}

// What the renderer knows of a run besides the bytes: the device's marked chunks and the setter log.
struct Marks {
  uint64_t chunks, raw;
  native::SetterLog log;
};
void Clear() {
  native::g_touch[g_slot].chunks = 0;
  native::g_log_raw = 0;
  native::g_setter_log.count = 0;
  native::g_setter_log.overflow = false;
}
void Take(Marks& m) {
  m.chunks = native::g_touch[g_slot].chunks;
  m.raw = native::g_log_raw;
  m.log = native::g_setter_log;
}
// The chunks that changed and that nothing names (their marks, the tags in the device), and those that the log would rebuild wrongly.
int Unnamed(const uint8_t* before, const uint8_t* after, const Marks& m, int* rebuilt_wrong) {
  const uint64_t tagged = native::TagChunks(R64(after + 16), R64(after + 24), R64(after + 32));
  static uint8_t rebuilt[0x4000];
  std::memcpy(rebuilt, before, sizeof rebuilt);
  for (uint32_t i = 0; i < m.log.count; ++i) std::memcpy(rebuilt + m.log.entry[i].offset, &m.log.entry[i].bytes, m.log.entry[i].size);
  int unnamed = 0;
  for (uint32_t line = 0; line < native::kTouchLines; ++line) {
    const uint64_t bit = native::TouchBit(line * 64);
    if (!bit) continue;
    unnamed += std::memcmp(before + line * 64, after + line * 64, 64) && !((m.chunks | tagged) & bit);
    if (native::g_log_slot == g_slot && !m.log.overflow && (m.chunks & ~tagged & ~m.raw & bit))
      *rebuilt_wrong += std::memcmp(rebuilt + line * 64, after + line * 64, 64) != 0;
  }
  return unnamed;
}

struct Totals {
  uint32_t calls = 0, declined = 0, bad = 0, same = 0, logged = 0;
  uint64_t marks_game = 0, marks_native = 0, marks_more = 0;
} g_totals[kKinds];

void Compare(uint32_t call, int kind) {
  static std::vector<uint8_t> before(kSize), after(kSize);
  static uint8_t cards[kSize >> 12];
  static Marks game, native_marks;
  static const PPCContext fresh{};
  Totals& t = g_totals[kind];
  ++t.calls;
  SetMode();
  static PPCContext a, b;
  std::memcpy((void*)&a, (const void*)&fresh, sizeof a);
  a.fpscr.csr = a.fpscr.getcsr();
  a.r1.u64 = kStack + 0x8000;
  a.r13.u64 = kStack;
  Make(a, call, kind);
  std::memcpy((void*)&b, (const void*)&a, sizeof b);
  const bool flush = One(2);  // the number mode it is called in
  const auto mode = [&](PPCContext& c) {
    c.fpscr.disableFlushModeUnconditional();
    if (flush) c.fpscr.enableFlushMode();
  };
  std::memcpy(before.data(), base + kData, kSize);
  std::memset(base + (kData >> 12), 1, sizeof cards);
  Clear();
  mode(a);
  Game(kind, a);
  const uint32_t game_mode = a.fpscr.getcsr();
  Take(game);
  std::memcpy(cards, base + (kData >> 12), sizeof cards);
  std::memcpy(after.data(), base + kData, kSize);

  std::memcpy(base + kData, before.data(), kSize);
  // The dead stack below the caller: garbage, or a native reading what it never wrote finds the game's.
  for (uint32_t k = 0x7C00; k < 0x8000; k += 4) W(kStack + k, 0xBEBEBEBE);
  std::memset(base + (kData >> 12), 1, sizeof cards);
  Clear();
  mode(b);
  const bool ran = Native(kind, b);
  const uint32_t native_mode = b.fpscr.getcsr();
  if (!ran) {
    ++t.declined;
    if (t.bad++ < 12) std::printf("  %s, call %u: declined\n", kNames[kind], call);
    return;
  }
  Take(native_marks);
  uint32_t n = 0, first = ~0u;
  for (uint32_t k = 0; k < kSize; k += 4)
    if (std::memcmp(base + kData + k, after.data() + k, 4) && ++n == 1) first = k;
  uint32_t cards_missing = 0;
  for (uint32_t p = 0; p < sizeof cards; ++p) cards_missing += !cards[p] && base[(kData >> 12) + p];
  const uint8_t *const was = before.data() + (kDevice - kData), *const is = after.data() + (kDevice - kData);
  int game_wrong = 0, wrong = 0;
  const int game_unnamed = Unnamed(was, is, game, &game_wrong), unnamed = Unnamed(was, is, native_marks, &wrong);
  bool registers = a.r1.u64 == b.r1.u64 && a.r4.u64 == b.r4.u64;
  if (kind == kResetAll) registers &= a.r8.u64 == b.r8.u64;
  else registers &= a.r3.u64 == b.r3.u64;
  if (kind == kChanged && R(kBlock + 8336)) registers &= a.r5.u64 == b.r5.u64 && a.r10.u64 == b.r10.u64;
  for (int r = 14; r < 32; ++r) registers &= (&a.r14)[r - 14].u64 == (&b.r14)[r - 14].u64;
  const bool same_mode = !(((a.fpscr.csr ^ b.fpscr.csr) | (game_mode ^ native_mode)) & ~0x3Fu);  // (the context's word and the processor's)
  if ((n || cards_missing || unnamed || wrong || game_unnamed || game_wrong || !registers || !same_mode) && t.bad++ < 12)
    std::printf("  %s, call %u: %u words differ, first at +%X; %u cards missing; %d chunks changed unnamed (the game's run %d), "
                "%d rebuilt wrongly (%d); r3 %llX / %llX, r4 %llX / %llX, r8 %llX / %llX, mode %X / %X\n",
                kNames[kind], call, n, first, cards_missing, unnamed, game_unnamed, wrong, game_wrong, (unsigned long long)a.r3.u64,
                (unsigned long long)b.r3.u64, (unsigned long long)a.r4.u64, (unsigned long long)b.r4.u64, (unsigned long long)a.r8.u64,
                (unsigned long long)b.r8.u64, a.fpscr.csr, b.fpscr.csr);
  t.same += !std::memcmp(before.data(), after.data(), kSize);
  t.logged += native::g_log_slot == g_slot && native_marks.log.count;
  t.marks_game += std::popcount(game.chunks);
  t.marks_native += std::popcount(native_marks.chunks);
  t.marks_more += std::popcount(native_marks.chunks & ~game.chunks & ~native::TagChunks(R64(is + 16), R64(is + 24), R64(is + 32)));
}

// What the natives leave to the game: nothing may be written before they say so.
int Declines(uint32_t calls) {
  static std::vector<uint8_t> before(kSize);
  uint32_t taken = 0, written = 0, by[8] = {};
  for (uint32_t i = 0; i < calls; ++i) {
    const int kind = Below(kKinds);
    SetMode();
    static PPCContext c, was;
    static const PPCContext fresh{};
    std::memcpy((void*)&c, (const void*)&fresh, sizeof c);
    c.fpscr.csr = c.fpscr.getcsr();
    Make(c, i, kind);
    W(kBlock + 8336, R(kBlock + 8336) | 1u << Below(16));
    W(kMaterial + 8, R(kMaterial + 8) | 0x10000u << Below(16));
    uint8_t table[48];
    std::memcpy(table, base + kTable, sizeof table);
    const uint32_t what = Below(8);
    switch (what) {
      case 0: hand::g_state[kind == kResetAll ? hand::kReset : hand::kSampler] = 1; break;
      case 1: banjo::renut_gpu::detail::g_active = -1; break;
      case 2: W(kBlock + 4, 0); break;                                // no device
      case 3: W(kBlock + 4, kDevice + (One(2) ? 4 : 8)); break;       // not aligned,
      case 4: W(kBlock + 4, One(2) ? kBlock + 16 * Below(500) + 16 : kBlock - 16 * (1 + Below(200)) - 0x2000); break;  // in one another
      case 5: W(kTable + 4 * Below(12), 28 + Below(9)); break;        // another table,
      case 6: { static const uint32_t at[] = {0, 1, 2, 4, 5, 6}; W(kDevice + 0x1D4 + 4 * at[Below(6)], 0x8214BBA0); break; }  // another setter
      default:                                                        // the constant's own reasons
        W(kMaterial + 8, R(kMaterial + 8) | 0x8000);
        if (One(2)) hand::g_state[hand::kConstants] = 1;
        else c.r5.u64 = (One(2) ? kBlock : kDevice) + 16 * Below(300);
        break;
    }
    const bool applies = what < 5 || (what < 7 ? kind != kResetAll : kind == kUsed);
    std::memcpy((void*)&was, (const void*)&c, sizeof c);
    std::memcpy(before.data(), base + kData, kSize);
    Clear();
    if (applies) {
      ++by[what];
      const bool ran = Native(kind, c);
      const bool untouched = !std::memcmp(base + kData, before.data(), kSize) && !native::g_touch[g_slot].chunks &&
                             !std::memcmp((void*)&was, (void*)&c, sizeof c);
      if (ran && taken++ < 6) std::printf("  %s took a case it should leave (%u)\n", kNames[kind], what);
      if (!ran && !untouched && written++ < 6) std::printf("  %s declined after a store (%u)\n", kNames[kind], what);
    }
    std::memcpy(base + kTable, table, sizeof table);
    std::memset(hand::g_state, 2, sizeof hand::g_state);
    banjo::renut_gpu::detail::g_active = 1;
  }
  std::printf("left to the game: %u calls (", calls);
  for (uint32_t n : by) std::printf(" %u", n);
  std::printf(" ), %u taken all the same, %u after a store\n", taken, written);
  return taken || written;
}

// The time of a call as the game makes most of them: a recording device, everything set already but `changed` words of the device.
void Measure(int kind, uint32_t samplers, uint32_t changed, uint32_t calls) {
  using C = std::chrono::steady_clock;
  static PPCContext c;
  static const PPCContext fresh{};
  std::memcpy((void*)&c, (const void*)&fresh, sizeof c);
  c.fpscr.csr = c.fpscr.getcsr();
  c.r1.u64 = kStack + 0x8000;
  do SetMode(); while (g_slot >= native::kTouchSlots || !native::g_setter_hot.on || native::g_setter_hot.round3 != 0x7F || native::g_log_slot == g_slot);
  Make(c, 0, kind);
  for (uint32_t a = kDevice; a < kDevice + 0x3400; a += 4) W(a, R(a) & 0x3FFFFFFF);
  static const uint32_t setters[] = {0x82137268, 0x821372A0, 0x821372D8, 0x8214BBA0, 0x82134BE8, 0x82134CA8, 0x82137310};
  for (uint32_t k = 0; k < std::size(setters); ++k) W(kDevice + 0x1D4 + 4 * k, setters[k]);
  for (uint32_t s = 0; s < 26; ++s) W(kDevice + off::Textures + 4 * s, s < 6 ? kTextures + 64 * s : 0);
  W(kBlock + 8336, (1u << samplers) - 1);
  W(kMaterial + 8, ((1u << samplers) - 1) << 16);
  W(kBlock + 8372, 0), W(kBlock + 8376, 1), W(kBlock + 8380, 1), W(kBlock + 8392, 1);
  W(kBlock + 8344, 0), W(kBlock + 8348, 0);
  const uint32_t r3 = c.r3.u32;
  double took[2] = {1e9, 1e9};
  Game(kind, c);
  std::vector<uint8_t> drawn(base + kDevice, base + kDevice + 0x3400);
  const auto put = [&](uint32_t at, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(drawn.data() + at, &v, 4); };
  for (uint32_t n = changed; n; --n) put((n % 4 ? 0x480 + Below(0x180) : 0x2880 + Below(0x100)) & ~3u, rng() & 0x3FFFFFFF);
  if (changed)
    for (uint32_t s = 0; s < 6; ++s) put(off::Textures + 4 * s, kTextures + 64 * s);
  for (int round = 0; round < 10; ++round)
    for (int side = 0; side < 2; ++side) {
      double total = 0;
      for (uint32_t i = 0; i < calls;) {
        const uint32_t batch = changed ? 1 : calls;
        if (changed) std::memcpy(base + kDevice, drawn.data(), drawn.size());
        const auto t0 = C::now();
        for (uint32_t k = 0; k < batch; ++k) {
          c.r3.u64 = r3;
          c.r4.u64 = kBlock;
          if (side) Native(kind, c); else Game(kind, c);
        }
        total += std::chrono::duration<double>(C::now() - t0).count();
        i += batch;
      }
      took[side] = std::min(took[side], total / calls * 1e9);
    }
  std::printf("%s, %u samplers, %u words changed: game %.0f ns, native %.0f ns a call\n", kNames[kind], kind == kResetAll ? 20 : samplers,
              changed, took[0], took[1]);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  g_test_base = base = ReserveGuest();
  CommitGuest(base, 0x200000);  // the store cards
  CommitGuest(base + kData, kSize + 0x10000);
  CommitGuest(base + kStack, kStackLen);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  rng.seed(argc > 3 ? atoi(argv[3]) : 1);
  g_null_clears_fetch = argc > 3 && atoi(argv[3]) % 2 == 0;  // (read once: with every other seed)
  std::memset(hand::g_state, 2, sizeof hand::g_state);
  const uint32_t calls = atoi(argv[2]);
  for (uint32_t i = 0; i < calls; ++i) Compare(i, Below(kKinds));
  int r = Declines(calls / 8 + 1);
  for (int k = 0; k < kKinds; ++k) {
    const Totals& t = g_totals[k];
    std::printf("%s: %u calls, %u declined, %u different; %u changed nothing, %u wrote to the log; chunks marked a call: game %.2f, "
                "native %.2f (%.3f beside the game's and the tags')\n",
                kNames[k], t.calls, t.declined, t.bad, t.same, t.logged, double(t.marks_game) / t.calls, double(t.marks_native) / t.calls,
                double(t.marks_more) / t.calls);
    r |= t.bad != 0;
  }
  const uint32_t runs = calls / 40 + 100;
  Measure(kChanged, 3, 0, runs), Measure(kChanged, 1, 0, runs), Measure(kUsed, 4, 0, runs);
  Measure(kResetAll, 0, 0, runs), Measure(kResetAll, 0, 40, runs);
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
