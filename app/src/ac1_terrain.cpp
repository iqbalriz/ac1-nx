// ac1-nx (2026-12-28): the ground built anew without a standstill (ac1_terrain_fast). The picture stays the same.
//
// What happened. When the view jumps far (a view point reached, the start of a place), the game builds the ground around it anew in
// one frame, in one task (0x827CEF30). Console test 11b: 858 to 867 ms in one frame, three times in 21 minutes, and 268 to 298 ms in
// one soon after. Of 214 samples of such a task 116 stood in 0x827EDD28 (the ground's directions from its heights, point by point),
// 39 in pow, for 0x82829FE8 (the worth of a corner, asked again and again for the same few numbers).
// cpu/hot/ac1_hand_terrain.h has both; tools/tests/ac1_terrain_native compares them with the game's own code, bit for bit.
#include "renut_pch.h"

#include "cpu/banjo_hot_guest.h"
#include "cpu/hot/banjo_hand_natives.h"
#include "cpu/hot/ac1_hand_terrain.h"

#include <atomic>
#include <chrono>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(ac1_terrain_fast, true, "Assassin's Creed",
                    "The ground around a place the view jumps to is built with faster code of the same results (src/ac1_terrain.cpp). "
                    "false: the game's own");

REX_EXTERN(__imp__sub_827EDD28);
REX_EXTERN(__imp__sub_82829FE8);

namespace {
// How much ground was built, and in what time: at most one line in 5 s, at the first piece after that.
void Note(uint32_t points, int64_t ns, bool own) {
  static std::atomic<uint64_t> pieces{0}, all_points{0}, all_ns{0}, left{0};
  static std::atomic<int64_t> said{0};
  const uint64_t n = pieces.fetch_add(1, std::memory_order_relaxed) + 1;
  const uint64_t p = all_points.fetch_add(points, std::memory_order_relaxed) + points;
  const uint64_t t = all_ns.fetch_add(uint64_t(ns), std::memory_order_relaxed) + uint64_t(ns);
  const uint64_t l = left.fetch_add(own ? 0 : 1, std::memory_order_relaxed) + (own ? 0 : 1);
  const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  int64_t last = said.load(std::memory_order_relaxed);
  if (now - last < 5 || !said.compare_exchange_strong(last, now, std::memory_order_relaxed)) return;
  REXLOG_INFO("[ac1] the ground's directions: {} pieces so far, {} points in {:.1f} ms ({:.1f} ns a point); {} pieces by the game's own code", n, p,
              double(t) / 1e6, p ? double(t) / double(p) : 0.0, l);
}
}  // namespace

REX_HOOK_RAW(sub_827EDD28) {
  const uint32_t points = ctx.r9.u32 * ctx.r10.u32;
  const auto from = std::chrono::steady_clock::now();
  const bool own = REXCVAR_GET(ac1_terrain_fast) && banjo::hand::terrain::Directions(ctx, base);
  if (!own) __imp__sub_827EDD28(ctx, base);
  Note(points, std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from).count(), own);
}
REX_HOOK_RAW(sub_82829FE8) {
  if (REXCVAR_GET(ac1_terrain_fast)) return banjo::hand::terrain::Worth(ctx, base, [](PPCContext& c, uint8_t* b) { __imp__sub_82829FE8(c, b); });
  __imp__sub_82829FE8(ctx, base);
}
