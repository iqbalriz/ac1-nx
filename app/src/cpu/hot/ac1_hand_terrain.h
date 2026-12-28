// ac1-nx (2026-12-28): the two costly parts of building the ground anew (ac1_terrain.cpp says when and why), same results.
// Used by app/src/ac1_terrain.cpp and by tools/tests/ac1_terrain_native. Needs cpu/hot/banjo_hand_natives.h before it.
#pragma once

#include <atomic>
#include <bit>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace banjo::hand::terrain {

// sub_827EDD28: the ground's directions (two bytes a point) from its heights (16 bits a point, 258 a row, rows 516 bytes apart).
// r3 -> +12 the heights' scale, +16 the points' distance; r4 the level (each one doubles it), r5 the directions, r6 their row in
// points, r7 the heights, r9 points a row, r10 rows. Eight points at a time, each step rounded as there. false: nothing done.
[[nodiscard, gnu::hot]] inline bool Directions([[maybe_unused]] PPCContext& ctx, [[maybe_unused]] uint8_t* base) {
#if defined(__aarch64__)
  const uint32_t from = ctx.r7.u32, to = ctx.r5.u32, wide = ctx.r9.u32, rows = ctx.r10.u32, pitch = ctx.r6.u32 << 1;
  const uint32_t level = ctx.r4.u8 & 0x3Fu, frame = ctx.r1.u32 - 256u;
  if (!wide || !rows || wide > 4096 || rows > 4096 || pitch > 65536 || level > 30) return false;
  const uint32_t first = from - 516u, read = 516u * (rows + 1u) + 2u * wide, written = pitch * (rows - 1u) + 2u * wide;
  if (!detail::Straight(first, read) || !detail::Straight(to, written)) return false;
  const auto apart = [](uint64_t a, uint64_t n, uint64_t b, uint64_t m) { return a + n <= b || b + m <= a; };
  if (!apart(first, read, to, written) || !apart(frame, 256, to, written) || !apart(frame, 256, first, read)) return false;
  const auto word = [&](uint32_t a) {
    uint32_t w;
    std::memcpy(&w, ::banjo::hot::Raw(base, a), 4);
    return std::bit_cast<float>(__builtin_bswap32(w));
  };
  ctx.fpscr.disableFlushMode();
  const float scale = word(ctx.r3.u32 + 12) * 0x1.000100p-16f;  // 0x37800080
  const float apart_by = word(ctx.r3.u32 + 16) / float(int32_t(1u << level)) * 2.0f;
  const float32x4_t scale4 = vdupq_n_f32(scale), up4 = vdupq_n_f32(apart_by * apart_by), one = vdupq_n_f32(1.0f);
  const float32x4_t half = vdupq_n_f32(0.5f), most = vdupq_n_f32(255.0f);
  const auto slope = [&](uint16x4_t a, uint16x4_t b) __attribute__((always_inline)) {
    return vnegq_f32(vmulq_f32(vcvtq_f32_s32(vreinterpretq_s32_u32(vsubl_u16(a, b))), scale4));
  };
  const auto byte = [&](float32x4_t v, float32x4_t inverse) __attribute__((always_inline)) {
    return vcvtq_u32_f32(vmulq_f32(vmulq_f32(vaddq_f32(vmulq_f32(inverse, v), one), half), most));  // over 255: cut off below
  };
  const auto eight = [&](const uint8_t* above, const uint8_t* left, const uint8_t* right, const uint8_t* below, uint8_t* out) __attribute__((always_inline)) {
    const auto load = [](const uint8_t* p) __attribute__((always_inline)) { return vreinterpretq_u16_u8(vrev16q_u8(vld1q_u8(p))); };
    const uint16x8_t a = load(above), b = load(below), l = load(left), r = load(right);
    const auto four = [&](uint16x4_t a4, uint16x4_t b4, uint16x4_t l4, uint16x4_t r4, uint32x4_t& x, uint32x4_t& y) __attribute__((always_inline)) {
      const float32x4_t fy = slope(a4, b4), fx = slope(r4, l4);
      const float32x4_t length = vsqrtq_f32(vaddq_f32(vfmaq_f32(vmulq_f32(fy, fy), fx, fx), up4));
      const float32x4_t inverse = vdivq_f32(one, length);
      x = byte(fx, inverse), y = byte(fy, inverse);
    };
    uint32x4_t x0, y0, x1, y1;
    four(vget_low_u16(a), vget_low_u16(b), vget_low_u16(l), vget_low_u16(r), x0, y0);
    four(vget_high_u16(a), vget_high_u16(b), vget_high_u16(l), vget_high_u16(r), x1, y1);
    uint8x8x2_t two;
    two.val[0] = vqmovn_u16(vcombine_u16(vqmovn_u32(y0), vqmovn_u32(y1)));
    two.val[1] = vqmovn_u16(vcombine_u16(vqmovn_u32(x0), vqmovn_u32(x1)));
    vst2_u8(out, two);
  };
  for (uint32_t row = 0; row < rows; ++row) {
    const uint8_t* const at = ::banjo::hot::Raw(base, from) + 516u * size_t(row);  // the point's own row
    uint8_t* const out = ::banjo::hot::Raw(base, to) + pitch * size_t(row);
    uint32_t k = 0;
    for (; k + 8 <= wide; k += 8) eight(at - 516 + 2 * k, at - 2 + 2 * k, at + 2 + 2 * k, at + 516 + 2 * k, out + 2 * k);
    if (const uint32_t left = wide - k) {
      uint8_t in[4][16] = {}, last[16];
      std::memcpy(in[0], at - 516 + 2 * k, 2 * left), std::memcpy(in[1], at - 2 + 2 * k, 2 * left);
      std::memcpy(in[2], at + 2 + 2 * k, 2 * left), std::memcpy(in[3], at + 516 + 2 * k, 2 * left);
      eight(in[0], in[1], in[2], in[3], last);
      std::memcpy(out + 2 * k, last, 2 * left);
    }
    ::banjo::hot::Card(base, to + pitch * row, 2 * wide);
  }
  return true;
#else
  return false;
#endif
}

// sub_82829FE8: what a corner is worth to the sorter of the ground's triangles, from its place in the cache (r3 -> +0) and how many
// triangles still need it (+8) alone: two calls of pow. Each answer is worked out once and kept.
inline std::atomic<uint32_t> g_worth[64][64];  // the answer's bits; 0 = not asked yet (an answer of 0.0 is worked out each time)
template <class Game>
inline void Worth(PPCContext& ctx, uint8_t* base, Game&& game) {
  const auto word = [&](uint32_t a) {
    uint32_t w;
    std::memcpy(&w, ::banjo::hot::Raw(base, a), 4);
    return __builtin_bswap32(w);
  };
  const uint32_t place = word(ctx.r3.u32) + 1u, need = word(ctx.r3.u32 + 8);  // place -1: not in the cache
  if (place >= 64 || need >= 64) return game(ctx, base);
  std::atomic<uint32_t>& kept = g_worth[place][need];
  if (const uint32_t bits = kept.load(std::memory_order_relaxed)) {
    ctx.fpscr.disableFlushMode();  // as the game's own leaves it
    ctx.f1.f64 = double(std::bit_cast<float>(bits));
    return;
  }
  game(ctx, base);
  kept.store(std::bit_cast<uint32_t>(float(ctx.f1.f64)), std::memory_order_relaxed);
}

}  // namespace banjo::hand::terrain
