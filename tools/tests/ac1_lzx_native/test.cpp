// ac1-nx (2026-12-26): the hand-written loops of the unpacker (app/src/cpu/hot/ac1_hand_lzx.h) against the game's own generated code
// (extract.py): the game's XMemDecompress unpacks the pieces of one of its archives (tools/ac1_forge.c says how they lie there), whole
// and damaged, and at each call of the two loops both run on the same state: every byte of the state and the window, the result and
// the store cards are compared. build_run.py builds and runs it as the PC build does, build_run_arm.py as the Switch build does
// (qemu-aarch64). test.exe <image> <archive.forge> [pieces [seed]]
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

REX_EXTERN(__imp__sub_829D5348);
REX_EXTERN(__imp__sub_829D4F28);
REX_EXTERN(__imp__sub_829D85E0);
REX_EXTERN(__imp__sub_829D8D50);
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
constexpr uint32_t kContext = 0x40100000, kSize = 0x40000, kIn = 0x40200000, kInLen = 0x20000, kOut = 0x40300000, kStack = 0x70100000,
                   kStackLen = 0x100000;  // damaged pieces make the game's code read far around it
uint8_t* base;
std::mt19937 rng;
uint32_t Below(uint32_t n) { return rng() % n; }
void W(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(base + a, &v, 4); }
uint32_t R(uint32_t a) { uint32_t v; std::memcpy(&v, base + a, 4); return __builtin_bswap32(v); }

struct Loop {
  const char* name;
  uint64_t calls = 0, bytes = 0, failed = 0, declined = 0, over = 0;
  double game = 0, native = 0;
} g_loops[2] = {{"verbatim"}, {"aligned"}};
uint32_t g_bad = 0, g_unmarked = 0, g_piece = 0;
volatile int g_in = 0;  // 1 the game's loop, 2 the native, 0 anything else of the game's
volatile uint32_t g_steps = 0;
std::vector<uint8_t> g_before(kSize), g_game(kSize), g_native(kSize);

// The code where the two part: the shortest block they do not agree on, and the state before it.
void Where(const PPCContext& ctx, PPCFunc* game, bool (*native)(PPCContext& __restrict, uint8_t*)) {
  uint8_t* const at = base + kContext;
  static std::vector<uint8_t> one(kSize);
  const auto same = [&](uint32_t bytes) {
    PPCContext g = ctx, n = ctx;
    g.r5.u64 = n.r5.u64 = bytes;
    std::memcpy(at, g_before.data(), kSize);
    game(g, base);
    std::memcpy(one.data(), at, kSize);
    std::memcpy(at, g_before.data(), kSize);
    return !native(n, base) || (n.r3.u32 == g.r3.u32 && !std::memcmp(one.data(), at, kSize));
  };
  uint32_t low = 0, high = ctx.r5.u32;
  while (high - low > 1) {
    const uint32_t mid = (low + high) / 2;
    (same(mid) ? low : high) = mid;
  }
  PPCContext g = ctx;
  g.r5.u64 = low;
  std::memcpy(at, g_before.data(), kSize);
  game(g, base);
  const uint32_t state = ctx.r3.u32;
  const auto show = [&](const char* who) {
    std::printf("    %s: place %u, offsets %X %X %X, input %X, bits %08X, held %d\n", who, R(state + 11960), R(state + 12), R(state + 16), R(state + 20), R(state + 11012), R(state + 11952),
                int8_t(base[state + 11956]));
  };
  show("before");
  std::memcpy(one.data(), at, kSize);
  for (int k = 0; k < 2; ++k) {
    std::memcpy(at, g_before.data(), kSize);
    g = ctx;
    g.r5.u64 = high;
    if (k) native(g, base); else game(g, base);
    std::printf("    r3 %d ", g.r3.s32);
    show(k ? "native" : "game");
  }
  std::printf("    aligned table:");
  for (int k = 0; k < 128; ++k) std::printf(" %d", int8_t(one[state - kContext + 3508 + k]));
  std::printf("; lengths");
  for (int k = 0; k < 8; ++k) std::printf(" %d", one[state - kContext + 3636 + k]);
  std::puts("");
}

void Both(PPCContext& ctx, PPCFunc* game, bool (*native)(PPCContext& __restrict, uint8_t*), Loop& loop) {
  using C = std::chrono::steady_clock;
  uint8_t* const at = base + kContext;
  PPCContext g = ctx, n = ctx;
  bool ran = false;
  std::memcpy(g_before.data(), at, kSize);
  const auto Game = [&] {
    const auto t = C::now();
    g_in = 1;
    game(g, base);
    g_in = 0;
    loop.game += std::chrono::duration<double>(C::now() - t).count();
    std::memcpy(g_game.data(), at, kSize);
  };
  const auto Native = [&] {
    std::memset(base + (kContext >> 12), 1, kSize >> 12);  // the cards: not marked
    const auto t = C::now();
    g_in = 2;
    ran = native(n, base);
    g_in = 0;
    loop.native += std::chrono::duration<double>(C::now() - t).count();
    std::memcpy(g_native.data(), at, kSize);
    for (uint32_t p = 0; p < kSize; p += 4096)
      if (std::memcmp(g_native.data() + p, g_before.data() + p, 4096) && base[(kContext + p) >> 12] != 0) ++g_unmarked;
  };
  if (loop.calls & 1) {  // each first in turns: the second finds everything in the caches
    Game();
    std::memcpy(at, g_before.data(), kSize);
    Native();
  } else {
    Native();
    std::memcpy(at, g_before.data(), kSize);
    Game();
  }
  std::memcpy(at, g_game.data(), kSize);
  ++loop.calls;
  loop.bytes += ctx.r5.u32;
  loop.failed += g.r3.s32 < 0;
  loop.over += g.r3.s32 > 0;
  if (!ran) ++loop.declined;
  const std::vector<uint8_t>& want = ran ? g_game : g_before;  // declined: nothing written
  if ((ran && g.r3.u32 != n.r3.u32) || g.r1.u32 != n.r1.u32 || g_native != want) {
    if (g_bad++ < 12) {
      uint32_t first = 0, count = 0;
      for (uint32_t k = kSize; k-- > 0;)
        if (g_native[k] != want[k]) first = k, ++count;
      std::printf("  piece %u, %s from %u, %u bytes%s: %u bytes differ, first at state + %d; r3 game %d native %d\n", g_piece, loop.name, ctx.r4.u32, ctx.r5.u32,
                  ran ? "" : " (declined)", count, int(first) - int(ctx.r3.u32 - kContext), g.r3.s32, n.r3.s32);
      Where(ctx, game, native);
      std::memcpy(at, g_game.data(), kSize);
    }
  }
  ctx = g;
}
}  // namespace

REX_HOOK_RAW(test_829D85E0) { Both(ctx, __imp__sub_829D85E0, banjo::hand::lzx::Verbatim, g_loops[0]); }
REX_HOOK_RAW(test_829D8D50) { Both(ctx, __imp__sub_829D8D50, banjo::hand::lzx::AlignedOffsets, g_loops[1]); }
REX_HOOK_RAW(__imp__MmQueryAddressProtect) { ctx.r3.u64 = 4; }  // ordinary memory

namespace {
// One piece as the archive holds it (its own head in front); -1 or how much came out.
int64_t Unpack(const uint8_t* piece, uint32_t size) {
  std::memset(base + kIn, 0, kInLen);
  std::memcpy(base + kIn, piece, size);
  PPCContext c{};
  c.fpscr.csr = c.fpscr.getcsr();
  c.r1.u64 = kStack + 0x8000;
  c.r3.u64 = kContext, c.r4.u64 = kOut, c.r5.u64 = kStack + 0x9000, c.r6.u64 = kIn, c.r7.u64 = size;
  g_steps = g_steps + 1;
  __imp__sub_829D4F28(c, base);
  return c.r3.u32 ? -1 : int64_t(R(kStack + 0x9000));
}

struct Piece {
  size_t at;
  uint32_t packed, unpacked;
};

int Run(const std::vector<uint8_t>& file, uint32_t most) {
  static const uint8_t magic[8] = {0x10, 0x04, 0xFA, 0x99, 0x57, 0xFB, 0xAA, 0x33};
  std::vector<Piece> pieces;
  const auto H = [&](size_t at) { return uint32_t(file[at]) << 8 | file[at + 1]; };
  for (size_t i = 0; i + 17 < file.size();) {
    i = size_t(std::search(file.begin() + i, file.end(), magic, magic + 8) - file.begin());
    if (i + 17 >= file.size()) break;
    const uint32_t n = H(i + 15);
    size_t at = i + 17 + 4 * size_t(n);
    if (H(i + 8) != 1 || file[i + 10] != 3 || at > file.size()) { ++i; continue; }
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t u = H(i + 17 + 4 * k), z = H(i + 19 + 4 * k);
      if (at + 4 + z > file.size()) break;
      if (u != z) pieces.push_back({at + 4, z, u});
      at += 4 + z;
    }
    i += 8;
  }
  const size_t found = pieces.size();
  std::shuffle(pieces.begin(), pieces.end(), rng);
  if (pieces.size() > most) pieces.resize(most);
  PPCContext c{};
  c.fpscr.csr = c.fpscr.getcsr();
  c.r1.u64 = kStack + 0x8000;
  c.r3.u64 = 0, c.r4.u64 = 0, c.r5.u64 = kContext, c.r6.u64 = kSize;
  __imp__sub_829D5348(c, base);
  W(kContext + 8, 0);  // its caller's (829D4798)
  uint32_t wrong = 0, damaged = 0, refused = 0;
  std::vector<uint8_t> copy;
  Loop whole[2];
  for (int round = 0; round < 2; ++round) {
    for (const Piece& p : pieces) {
      const uint8_t* from = file.data() + p.at;
      if (!round) {
        wrong += Unpack(from, p.packed) != int64_t(p.unpacked);
        ++g_piece;
        continue;
      }
      // Damaged behind its head: some bytes changed, or the end missing.
      copy.assign(from, from + p.packed);
      const uint32_t head = copy[0] == 0xFF ? 5 : 2;
      if (p.packed <= head + 8) continue;
      if (Below(3) == 0) {
        const uint32_t left = head + 4 + Below(p.packed - head - 4);
        copy.resize(left);
        copy[head - 2] = uint8_t((left - head) >> 8), copy[head - 1] = uint8_t(left - head);
      } else {
        for (uint32_t n = 1 + Below(4); n; --n) copy[head + (Below(2) ? Below(p.packed - head) : (p.packed - head) / 2 + Below((p.packed - head) / 2))] = uint8_t(rng());
      }
      ++damaged;
      refused += Unpack(copy.data(), uint32_t(copy.size())) != int64_t(p.unpacked);
      ++g_piece;
    }
    if (!round) whole[0] = g_loops[0], whole[1] = g_loops[1];
  }
  std::printf("%zu pieces in the archive, %zu unpacked (%u wrong), %u damaged (%u refused)\n", found, pieces.size(), wrong, damaged, refused);
  uint64_t declined = 0;
  for (int k = 0; k < 2; ++k) {
    const Loop &a = whole[k], &l = g_loops[k];
    declined += a.declined;  // whole pieces are all the native's; a damaged one may begin a block with its input used up
    std::printf("%s: %llu calls (%llu out of input, %llu over the end), %llu declined; whole pieces: %.1f MB, game %.2f ns, native %.2f ns a byte\n", l.name,
                (unsigned long long)l.calls, (unsigned long long)l.failed, (unsigned long long)l.over, (unsigned long long)l.declined, double(a.bytes) / 1e6,
                a.game / double(a.bytes) * 1e9, a.native / double(a.bytes) * 1e9);
  }
  std::printf("%u different, %u pages not marked\n", g_bad, g_unmarked);
  return g_bad || g_unmarked || wrong || declined || !g_loops[0].calls || !g_loops[1].calls;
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
// The game's own code never ends on some damaged pieces (a tree that leads back into itself): the run is over then, and that is no
// difference. In the native it is one.
static DWORD WINAPI Watch(void*) {
  for (uint32_t last = ~0u;; last = g_steps) {
    Sleep(4000);
    if (last != g_steps) continue;
    std::printf("piece %u does not end in %s; %u different, %u pages not marked before it\n", g_piece,
                g_in == 2 ? "the native" : g_in ? "the game's loop" : "the game's code around the loops", g_bad, g_unmarked);
    ExitProcess(g_in == 2 || g_bad || g_unmarked ? 1 : 5);
  }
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
  CommitGuest(base + 0x40000000, 0x4000000);  // with the input and the output; wide, for the tables of damaged pieces
  CommitGuest(base + kStack - kStackLen, 2 * kStackLen);
  CommitGuest(base + 0x82000000, 0x2000000);
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  std::fread(base + 0x82000000, 1, 0x2000000, f);
  std::fclose(f);
  if (!(f = std::fopen(argv[2], "rb"))) return 2;
  std::vector<uint8_t> file;
  for (size_t n = 0, got = 1; got; n += got) {
    file.resize(n + (1 << 20));
    got = std::fread(file.data() + n, 1, 1 << 20, f);
    if (!got) file.resize(n);
  }
  std::fclose(f);
  rng.seed(argc > 4 ? atoi(argv[4]) : 1);
#ifdef _WIN32
  CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr);
#endif
  const int r = Run(file, argc > 3 ? uint32_t(atoi(argv[3])) : ~0u);
  if (g_failed_checks) std::printf("%d checks of the generated code failed\n", g_failed_checks);
  std::puts(r ? "FAILED" : "all the same");
  return r;
}
