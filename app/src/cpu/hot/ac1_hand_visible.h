// ac1-nx (2026-12-25): the scene's visibility test of one object, sub_827D81C8 with what it calls (sub_827D8428, the box tests
// sub_827B7DD0 and sub_827B7FF0). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
// r3 = the object: +0 and +16 its box's two corners (four floats each), +32 the lists it is in, +36 flags, +148 the shadow maps
//   it is in, +160 flags, +168 its distance from the eye;
// r4 = what is known of it already, r5 = the kinds asked for (0: all), r7 to r10 = masks for +32;
// r6 = the view: six planes at +0, six of a shadow map each at +384, +288 and +192, the light's way at +480, the eye at +496,
//   a bit table for each of three kinds at +696 + 12 k, distance limits at +728 to +740.
// Returns r3 (36: not to be seen); both callers read nothing else.
//
// The game goes from plane to plane, two corners each and a branch behind every one. Here four planes at once, planes 0 to 3 and
// then 2 to 5: the answers are "outside any of them" and "cut by any of them", so two planes twice change nothing. The same
// products, the same order of the adds, (x + y) + (z + w), and the same comparisons in the same flush mode; the distance is
// the game's own arithmetic. Not written: the frames (dead at the return), so `inexact` in hand.txt.
// Checked: tools/tests/ac1_visible_native. Declined: an object or view that is not aligned to 16 bytes.
namespace n_827D81C8 {

using V = simde__m128;

[[gnu::always_inline]] inline bool Any(V mask) {
#if defined(__aarch64__)
  return vget_lane_u64(vreinterpret_u64_u16(vmovn_u32(vreinterpretq_u32_f32(simde__m128_to_neon_f32(mask)))), 0) != 0;
#else
  return simde_mm_movemask_ps(mask) != 0;
#endif
}
[[gnu::always_inline]] inline V Pick(V mask, V set, V clear) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vbslq_f32(vreinterpretq_u32_f32(simde__m128_to_neon_f32(mask)), simde__m128_to_neon_f32(set),
                                             simde__m128_to_neon_f32(clear)));
#else
  return simde_mm_or_ps(simde_mm_and_ps(mask, set), simde_mm_andnot_ps(mask, clear));
#endif
}

// Four planes: x of each in c[0], y in c[1], z in c[2], w in c[3]; and which of the numbers are below zero.
struct Four {
  V c[4], below[4];
};
[[gnu::always_inline]] inline void Load(Four& p, const uint8_t* at) {
#if defined(__aarch64__)
  const uint32x4x4_t q = vld4q_u32(reinterpret_cast<const uint32_t*>(at));
  for (int k = 0; k < 4; ++k)
    p.c[k] = simde__m128_from_neon_f32(vreinterpretq_f32_u8(vrev32q_u8(vreinterpretq_u8_u32(q.val[k]))));
#else
  alignas(16) uint32_t w[4][4];
  for (int i = 0; i < 4; ++i)
    for (int k = 0; k < 4; ++k) {
      uint32_t v;
      std::memcpy(&v, at + 16 * i + 4 * k, 4);
      w[k][i] = __builtin_bswap32(v);
    }
  for (int k = 0; k < 4; ++k) p.c[k] = simde_mm_load_ps(reinterpret_cast<const float*>(w[k]));
#endif
  for (int k = 0; k < 4; ++k) p.below[k] = simde_mm_cmpgt_ps(simde_mm_setzero_ps(), p.c[k]);
}

// A box: each number of its two corners in all four lanes.
struct Box {
  V lo[4], hi[4];
};
template <int Lane>
[[gnu::always_inline]] inline V All(V v) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vdupq_laneq_f32(simde__m128_to_neon_f32(v), Lane));
#else
  return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(Lane, Lane, Lane, Lane));
#endif
}
[[gnu::always_inline]] inline void Spread(V (&out)[4], V v) {  // the guest's first word is the host's lane 3
  out[0] = All<3>(v);
  out[1] = All<2>(v);
  out[2] = All<1>(v);
  out[3] = All<0>(v);
}

// Which of the four planes have the corner that takes `below` where the plane's number is below zero, `else_` elsewhere, in front.
[[gnu::always_inline]] inline V InFront(const Four& p, const V (&below)[4], const V (&else_)[4]) {
  V m[4];
  for (int k = 0; k < 4; ++k) m[k] = simde_mm_mul_ps(p.c[k], Pick(p.below[k], below[k], else_[k]));
  return simde_mm_cmpgt_ps(simde_mm_add_ps(simde_mm_add_ps(m[0], m[1]), simde_mm_add_ps(m[2], m[3])), simde_mm_setzero_ps());
}

// sub_827B7DD0. 2: outside one of the six planes; 3: cut by one; 1: inside them all.
[[gnu::always_inline]] inline uint32_t Plain(const uint8_t* planes, const Box& b) {
  Four p, q;
  Load(p, planes);
  Load(q, planes + 32);
  if (Any(simde_mm_or_ps(InFront(p, b.hi, b.lo), InFront(q, b.hi, b.lo)))) return 2;
  return Any(simde_mm_or_ps(InFront(p, b.lo, b.hi), InFront(q, b.lo, b.hi))) ? 3 : 1;
}
// sub_827B7FF0: the box and the same one moved, as one body. Outside a plane only when both are.
[[gnu::always_inline]] inline uint32_t Swept(const uint8_t* planes, const Box& b, const Box& s) {
  Four p, q;
  Load(p, planes);
  Load(q, planes + 32);
  const V pb = InFront(p, b.hi, b.lo), ps = InFront(p, s.hi, s.lo), qb = InFront(q, b.hi, b.lo), qs = InFront(q, s.hi, s.lo);
  if (Any(simde_mm_or_ps(simde_mm_and_ps(pb, ps), simde_mm_and_ps(qb, qs)))) return 2;
  if (Any(simde_mm_or_ps(simde_mm_or_ps(pb, ps), simde_mm_or_ps(qb, qs)))) return 3;
  return Any(simde_mm_or_ps(simde_mm_or_ps(InFront(p, b.lo, b.hi), InFront(p, s.lo, s.hi)),
                            simde_mm_or_ps(InFront(q, b.lo, b.hi), InFront(q, s.lo, s.hi))))
             ? 3
             : 1;
}

inline bool Run(PPCContext& __restrict ctx, uint8_t* base) {
  using u8 = uint8_t;
  using u32 = uint32_t;
  using u64 = uint64_t;
  const u32 object = ctx.r3.u32, view = ctx.r6.u32;
  if (((object | view) & 15u) || !detail::Straight(object, 176) || !detail::Straight(view, 752)) [[unlikely]] return false;
  u8* const o = ::banjo::hot::Raw(base, object);
  const u8* const v = ::banjo::hot::Raw(base, view);
  const u32 m7 = ctx.r7.u32, m8 = ctx.r8.u32, m9 = ctx.r9.u32, m10 = ctx.r10.u32;
  const auto word = [](const u8* p) {
    u32 w;
    std::memcpy(&w, p, 4);
    return __builtin_bswap32(w);
  };
  const auto put = [](u8* p, u32 w) {
    w = __builtin_bswap32(w);
    std::memcpy(p, &w, 4);
  };
  const auto vec = [](const u8* p) {
    return simde_mm_castsi128_ps(REX_BSWAP128(simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(p))));
  };
  const auto join = [&](u32 mask) { put(o + 32, word(o + 32) | mask); };
  const auto leave = [&](u32 mask) { put(o + 32, word(o + 32) & mask); };
  const auto done = [&](u64 r3) {
    ::banjo::hot::Card(base, object + 32, 140);
    ctx.r3.u64 = r3;
    return true;
  };

  // The distance from the eye to the nearest point of the box: x * rsqrt(x), one Newton step more than the estimate; 0 stays 0.
  const V half = simde_mm_set1_ps(0.5f);
  ctx.fpscr.enableFlushMode();
  const V eye = vec(v + 496), lo = vec(o), hi = vec(o + 16);
  u32 flags = word(o + 160);
  const V way = simde_mm_sub_ps(eye, rex::ppc::VMinFp(rex::ppc::VMaxFp(eye, lo), hi));
  const V square = simde_mm_dp_ps(way, way, 0xFF);
  const V guess = REX_VRSQRTEFP(square);
  const V better = REX_VMADDFP(guess, REX_VNMSUBFP(simde_mm_mul_ps(square, half), simde_mm_mul_ps(guess, guess), half), guess);
  const V scaled = Pick(simde_mm_cmpeq_ps(square, simde_mm_setzero_ps()), square, simde_mm_mul_ps(square, better));
  const u32 far_bits = u32(simde_mm_extract_epi32(simde_mm_castps_si128(scaled), 3));
  const double distance = rex::ppc::SingleToDoublePure(far_bits);
  put(o + 168, rex::ppc::QuietSingleBits(far_bits));
  const auto beyond = [&](u32 limit) { return rex::ppc::SingleToDoublePure(word(v + limit)) < distance; };

  const u32 bit = (flags >> 12) & 0x3FFFu;
  const u32 hidden = (*::banjo::hot::Raw(base, word(v + 696 + 12 * (flags >> 26 & 3u)) + (bit >> 3)) >> (7u - (bit & 7u))) & 1u;
  flags = (flags & ~4u) | hidden << 2;
  put(o + 160, flags);
  if ((flags & 0x20u) || hidden || ((flags & 0x800u) && beyond(728)) || ((flags & 0x400u) && beyond(732))) {
    leave(m8 | m10);
    return done(36);
  }
  if (ctx.r5.u32 && !(word(o + 36) >> 21 & ctx.r5.u32 & 0xFFu)) {
    leave(m8 & m10);
    o[148] = 0;
    return done(36);
  }

  const u8* const fixed = ::banjo::hot::Raw(base, 0x82CC28E0u);  // which numbers of a corner are not the object's, and what they are
  const V mask = vec(fixed), with = vec(fixed + 16);
  const V corner_lo = Pick(mask, with, lo), corner_hi = Pick(mask, with, hi);
  Box b;
  Spread(b.lo, corner_lo);
  Spread(b.hi, corner_hi);

  // sub_827D8428: the object in the view, and its shadow (the box moved along the light's way). The upper half of `known` is what
  // the game's bit clearing (rlwinm with a mask around the word's end) leaves in the register: nothing reads it.
  u64 known = ctx.r4.u64;
  if (known & 2u) {
    const u32 at = Plain(v, b);
    if (at == 2) {
      known = (known & ~u64(6)) | 4u;
      leave(m8);
    } else {
      join(m7);
      if (at == 1) known = u64(u32(known) & ~2u) << 32 | (u32(known) & ~0x42u) | 17u;
    }
  } else if (known & 1u) {
    join(m7);
  } else if (known & 4u) {
    leave(m8);
  }
  if ((known & 0x40u) && (known & 4u)) {
    const V move = simde_mm_mul_ps(vec(v + 480), simde_mm_set1_ps(float(word(o + 36) >> 11 & 0xFFu)));
    Box s;
    Spread(s.lo, simde_mm_add_ps(corner_lo, move));
    Spread(s.hi, simde_mm_add_ps(corner_hi, move));
    const u32 at = Swept(v, b, s);
    if (at == 2) {
      known = (known & ~u64(0x60)) | 0x20u;
      leave(m10);
    } else {
      join(m9);
      if (at == 1) known = u64(u32(known)) << 32 | (u32(known) & ~0x40u) | 16u;
    }
  } else if (known & 0x50u) {
    join(m9);
  } else if (known & 0x20u) {
    leave(m10);
  }

  // The shadow maps, the smallest first: from the first one that holds the whole object no further.
  u32 maps = 0;
  if ((known & 0x50u) && (flags & 8u)) {
    if (((flags & 0x800u) && beyond(736)) || ((flags & 0x400u) && beyond(740))) {
      leave(m10);
      known = (known & ~u64(0x60)) | 0x20u;
    } else {
      u32 left = 3, one = 8;
      for (u32 at = 384; left; --left, one >>= 1, at -= 96) {
        const u32 in = Plain(v + at, b);
        if (in != 2) maps |= one;
        if (in == 1) break;
      }
      if (!left) maps |= 1u;
    }
  }
  o[148] = u8(maps);
  return done(known);
}

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kVisible)) [[unlikely]] return false;
  return Run(ctx, base);
}

}  // namespace n_827D81C8
