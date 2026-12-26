// ac1-nx (2026-12-26): the game's function that puts the bones of a mesh section into its ring (0x827E1F08; the ring: ac1_bones.cpp), by
// hand. Checked: tools/tests/ac1_bones_native.
//
// r3 = the drawn part (+12 the section's number), r4 = the drawing's context (+4 the game's device), r5 = the object (+156 its pose, +172
// its scale), r6 = the mesh (+0 the sections, 268 bytes each).
//   A section: +0 how many bones (up to 32), +4 the record of their place, +12 the bind matrix of each (0: none), +140 its number in the pose.
//   A pose: +0 where it stands, +88 the form of its bones, +92 the skeleton, +96 the bones: a place and a turn (a quaternion) each, as 16-bit
//   numbers (form 2, 16 bytes) or as floats (32 bytes).
//
// The ring takes, for each bone, the columns of bind x scale x pose. The game writes the pose's matrix to the stack, multiplies it with a
// copy of the bind matrix row by row (0x82136C70) and turns the product; here the bind matrix is read by columns, and the sums give the rows
// of the ring as they are stored. The same products, the same sums in the same order, fused where the game's code is (REX_VNMSUBFP): the
// same bits (only which one of two different NaNs survives a product is up to the compiler, there and here).
#include "renut_pch.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include <rex/cvar.h>
#include <rex/system/xmemory.h>

#include "ac1_bones.h"

REXCVAR_DECLARE(bool, ac1_bones_native);

// The game's function 0x827E1A18, which gives a record its place. Its name in two pieces: a function that a source names by its address counts
// as hooked for tools/switch_hot_bulk.py and would get no machine copy any more.
#define AC1_JOIN(a, b) a##b
#define AC1_EXTERN(name) REX_EXTERN(name)
AC1_EXTERN(AC1_JOIN(sub_827E, 1A18));

namespace ac1::bones {
namespace {

using u32 = uint32_t;
using V = simde__m128;  // a guest vector with its x in lane 0

[[gnu::always_inline]] inline uint8_t* At(uint8_t* base, u32 address) { return REX_RAW_ADDR(address); }
[[gnu::always_inline]] inline u32 Load(uint8_t* base, u32 address) {
  u32 word;
  std::memcpy(&word, At(base, address), 4);
  return __builtin_bswap32(word);
}
[[gnu::always_inline]] inline u32 Load16(uint8_t* base, u32 address) {
  uint16_t half;
  std::memcpy(&half, At(base, address), 2);
  return __builtin_bswap16(half);
}

struct Columns {
  V x, y, z, w;
};

#if defined(__aarch64__)
[[gnu::always_inline]] inline V Words(uint32x4_t v) {
  return simde__m128_from_neon_f32(vreinterpretq_f32_u8(vrev32q_u8(vreinterpretq_u8_u32(v))));
}
[[gnu::always_inline]] inline V Vector(const uint8_t* at) { return Words(vreinterpretq_u32_u8(vld1q_u8(at))); }
[[gnu::always_inline]] inline Columns Matrix(const uint8_t* at) {
  const uint32x4x4_t m = vld4q_u32(reinterpret_cast<const uint32_t*>(at));
  return {Words(m.val[0]), Words(m.val[1]), Words(m.val[2]), Words(m.val[3])};
}
[[gnu::always_inline]] inline void Store(uint8_t* at, V v) {
  vst1q_u8(at, vrev32q_u8(vreinterpretq_u8_f32(simde__m128_to_neon_f32(v))));
}
[[gnu::always_inline]] inline simde__m128i Shorts(const uint8_t* at) {
  return simde__m128i_from_neon_i32(vmovl_s16(vreinterpret_s16_u8(vrev16_u8(vld1_u8(at)))));
}
template <int Lane>
[[gnu::always_inline]] inline V Times(V v, V by) {
  return simde__m128_from_neon_f32(vmulq_laneq_f32(simde__m128_to_neon_f32(v), simde__m128_to_neon_f32(by), Lane));
}
[[gnu::always_inline]] inline V Xxyy(V v) {
  const float32x4_t n = simde__m128_to_neon_f32(v);
  return simde__m128_from_neon_f32(vzip1q_f32(n, n));
}
[[gnu::always_inline]] inline V Yzwx(V v) {
  const float32x4_t n = simde__m128_to_neon_f32(v);
  return simde__m128_from_neon_f32(vextq_f32(n, n, 1));
}
[[gnu::always_inline]] inline V Zywz(V v) {
  const float32x4_t n = simde__m128_to_neon_f32(v);
  return simde__m128_from_neon_f32(vzip2q_f32(n, vextq_f32(n, n, 3)));
}
#else
[[gnu::always_inline]] inline simde__m128i Swapped(simde__m128i v) {
  return simde_mm_shuffle_epi8(v, simde_mm_set_epi32(0x0C0D0E0F, 0x08090A0B, 0x04050607, 0x00010203));
}
[[gnu::always_inline]] inline V Vector(const uint8_t* at) {
  return simde_mm_castsi128_ps(Swapped(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(at))));
}
[[gnu::always_inline]] inline Columns Matrix(const uint8_t* at) {
  Columns m{Vector(at), Vector(at + 16), Vector(at + 32), Vector(at + 48)};
  SIMDE_MM_TRANSPOSE4_PS(m.x, m.y, m.z, m.w);
  return m;
}
[[gnu::always_inline]] inline void Store(uint8_t* at, V v) {
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(at), Swapped(simde_mm_castps_si128(v)));
}
[[gnu::always_inline]] inline simde__m128i Shorts(const uint8_t* at) {
  return simde_mm_srai_epi32(simde_mm_shuffle_epi8(simde_mm_loadl_epi64(reinterpret_cast<const simde__m128i*>(at)),
                                                   simde_mm_set_epi8(6, 7, -1, -1, 4, 5, -1, -1, 2, 3, -1, -1, 0, 1, -1, -1)),
                             16);
}
template <int Lane>
[[gnu::always_inline]] inline V Times(V v, V by) {
  return simde_mm_mul_ps(v, simde_mm_shuffle_ps(by, by, SIMDE_MM_SHUFFLE(Lane, Lane, Lane, Lane)));
}
[[gnu::always_inline]] inline V Xxyy(V v) { return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(1, 1, 0, 0)); }
[[gnu::always_inline]] inline V Yzwx(V v) { return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(0, 3, 2, 1)); }
[[gnu::always_inline]] inline V Zywz(V v) { return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(2, 3, 1, 2)); }
#endif

[[gnu::always_inline]] inline V Sum(V a, V b) { return simde_mm_add_ps(a, b); }

// Four 16-bit numbers of a turn as the game reads them: 3 with the number added to its bits, times 128.0039, less 3 times that.
[[gnu::always_inline]] inline V Turn(simde__m128i shorts) {
  const V times = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0xC3000100)));
  const V thrice = simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0xC3C00180)));
  return REX_VNMSUBFP(simde_mm_castsi128_ps(simde_mm_add_epi32(shorts, simde_mm_set1_epi32(0x40400000))), times, thrice);
}

}  // namespace

void Write(PPCContext& ctx, uint8_t* base, uint32_t section, uint32_t object, uint32_t place) {
  const u32 n = Load(base, section), pose = Load(base, object + 156);
  u32 scale = Load(base, object + 172);
  if ((scale & 0x7FFFFFFFu) > 0x7F800000u)
    scale |= 0x00400000u;  // through the game's float registers: a NaN comes out quiet
  bool bound = false;  // a bone with a bind matrix
  if (pose)
    for (u32 i = 0; i < n; ++i)
      bound |= Load(base, section + 12 + 4 * i) != 0;

  // The game tests |scale - 1| > 0.0005 with denormals on, the matrices are worked out with them off. One switch does: the test
  // gives the same answer either way (a denormal scale is 1 away from 1, and no difference but 0 is below 2^-24).
  const bool scaled = std::fabs(std::bit_cast<float>(scale) - 1.0f) > 0.0005f;
  if (bound)
    ctx.fpscr.enableFlushMode();
  else
    ctx.fpscr.disableFlushMode();
  __asm__ __volatile__("" : : : "memory");  // the numbers are loaded, so worked with, behind the switch: the compiler does not see that it matters

  uint8_t* out = At(base, place & ~15u);
  alignas(16) u32 plain[16] = {};  // the scale alone: a bone without a bind matrix, or an object without a pose
  plain[0] = plain[5] = plain[10] = __builtin_bswap32(scale);
  plain[15] = __builtin_bswap32(0x3F800000u);

  const u32 form = pose ? Load(base, pose + 88) : 0, bones = pose ? Load(base, pose + 96) : 0;
  const bool shorts = form == 2, composed = !shorts && (scaled ? form == 1 : form != 0);
  u32 skeleton[3] = {};
  if (composed && bound) {
    const u32 at = Load(base, pose + 92);
    skeleton[0] = Load(base, at + 52);
    skeleton[1] = Load(base, at + 84);
    skeleton[2] = Load(base, at + 4);
  }
  const V stands = bound ? Vector(At(base, pose & ~15u)) : simde_mm_setzero_ps();
  const V zero = simde_mm_setzero_ps(), one = simde_mm_set1_ps(1.0f), size = simde_mm_set1_ps(std::bit_cast<float>(scale));

  for (u32 i = 0; i < n; ++i, out += 64) {
    const u32 bind = Load(base, section + 12 + 4 * i);
    if (!pose || !bind) {
      for (u32 k = 0; k < 64; k += 16)
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(out + k), simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(plain + k / 4)));
      continue;
    }

    const u32 bone = Load(base, section + 140 + 4 * i);
    V q, t;  // the turn and the place
    if (shorts) {
      const u32 from = bones + (bone << 4);
      const uint8_t* at = At(base, from);
      uint8_t cut[16];
      if (bones & 7u) [[unlikely]] {  // the game's loads end where the next 16 bytes begin, zeros behind
        std::memset(cut, 0, sizeof(cut));
        for (u32 half = 0; half < 16; half += 8)
          std::memcpy(cut + half, At(base, from + half), std::min(8u, 16u - ((from + half) & 15u)));
        at = cut;
      }
      q = Turn(Shorts(at + 8));
      t = Sum(REX_VCFSX_N(Shorts(at), 11), stands);
    } else if (composed) {
      const u32 row = Load16(base, skeleton[1] + (((Load16(base, skeleton[0] + (bone << 1)) + 1) << 1) & 0x1FFFEu)) * 3;
      const u32 from = bones + Load16(base, skeleton[2] + ((row * 2 + form + 2) << 1));
      q = Vector(At(base, (from + 16) & ~15u));
      t = Sum(Vector(At(base, from & ~15u)), stands);
    } else {
      const u32 from = bones + (bone << 5);
      q = Vector(At(base, (from + 16) & ~15u));
      t = Vector(At(base, from & ~15u));
    }

    // The turn's matrix (0x8213E078):  1-2yy-2zz  2xy+2wz    2xz-2wy      plus  2xz+2wy    2xy+2wz    -  2yz+2wx
    //                                  2xy-2wz    1-2xx-2zz  2yz+2wx      minus 2xz-2wy    2xy-2wz    -  2yz-2wx
    //                                  2xz+2wy    2yz-2wx    1-2xx-2yy    diag  1-2xx-2zz  1-2xx-2yy  -  1-2yy-2zz
    const V twice = Sum(q, q), square = simde_mm_mul_ps(q, twice);
    const V a = simde_mm_mul_ps(Xxyy(q), Zywz(twice)), b = Times<3>(Yzwx(twice), q);
    const V plus = Sum(a, b), minus = simde_mm_sub_ps(a, b);
    const V diag = simde_mm_sub_ps(simde_mm_sub_ps(one, Xxyy(square)), Zywz(square));

    Columns m = Matrix(At(base, bind & ~15u));
    // The last column of the scale and of the pose is 0 0 0 1. Not multiplied with the 1: that would only take a denormal away and make
    // a NaN quiet, as the sum does.
    if (scaled) {
      const V x0 = simde_mm_mul_ps(m.x, zero), y0 = simde_mm_mul_ps(m.y, zero), z0 = simde_mm_mul_ps(m.z, zero);
      const V wz = Sum(simde_mm_mul_ps(m.w, zero), z0), yx = Sum(y0, x0);
      m = {Sum(wz, Sum(y0, simde_mm_mul_ps(m.x, size))), Sum(wz, Sum(simde_mm_mul_ps(m.y, size), x0)),
           Sum(Sum(simde_mm_mul_ps(m.w, zero), simde_mm_mul_ps(m.z, size)), yx), Sum(Sum(m.w, z0), yx)};
    }
    Store(out, Sum(Sum(Times<0>(m.w, t), Times<0>(m.z, plus)), Sum(Times<1>(m.y, minus), Times<3>(m.x, diag))));
    Store(out + 16, Sum(Sum(Times<1>(m.w, t), Times<3>(m.z, minus)), Sum(Times<0>(m.y, diag), Times<1>(m.x, plus))));
    Store(out + 32, Sum(Sum(Times<2>(m.w, t), Times<1>(m.z, diag)), Sum(Times<3>(m.y, plus), Times<0>(m.x, minus))));
    Store(out + 48, Sum(Sum(m.w, simde_mm_mul_ps(m.z, zero)), Sum(simde_mm_mul_ps(m.y, zero), simde_mm_mul_ps(m.x, zero))));
  }
  rex::memory::MarkStoreCardsAt(base, place, 64 * n);
  __asm__ __volatile__("" : : : "memory");  // and stored before the next switch
}

bool Native(PPCContext& ctx, uint8_t* base, int mark) {
  if (!REXCVAR_GET(ac1_bones_native))
    return false;
  const u32 object = ctx.r5.u32, section = Load(base, ctx.r6.u32) + *At(base, ctx.r3.u32 + 12) * 268u, record = section + 4;
  const u32 n = Load(base, section);
  // Declined: no bones, more than the game's stack frame holds, a stack or a ring that is not aligned.
  if (n - 1 >= 32 || ((ctx.r1.u32 | Load(base, kRing)) & 15u)) [[unlikely]]
    return false;
  if (Load(base, record + 4) != Load(base, kRing + 12)) {  // not there yet this frame: most likely this thread writes them. A bind matrix is a miss each
    __builtin_prefetch(At(base, object + 156));
    __builtin_prefetch(At(base, section + 140));
    for (u32 i = 0; i < n; ++i) {
      const u32 bind = Load(base, section + 12 + 4 * i);
      __builtin_prefetch(At(base, bind));
      __builtin_prefetch(At(base, bind + 48));
    }
  }
  ctx.r6.u64 = Load(base, ctx.r4.u32 + 4);
  ctx.r3.s64 = int32_t(kRing);
  ctx.r4.u64 = record;
  ctx.r5.u64 = n << 2;
  AC1_JOIN(sub_827E, 1A18)(ctx, base);  // the place and the frame's number into the record, the packet into the command ring
  if (const u32 place = ctx.r3.u32) {   // 0: there already, or another thread is at it
    Place(mark, record, object);
    Write(ctx, base, section, object, place);
  }
  return true;
}

}  // namespace ac1::bones
