// ac1-nx (2026-12-26): the physics' test of a capsule (a person) against one triangle of the town's meshes, sub_82A0E8E8 with what
// it calls: sub_82AB83B0 (the triangle's own numbers), sub_82AB9428 (the test), sub_82AB80A8 (the nearest points of two edges) and
// the collector's sub_82A303C0. Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
// r3, r4 = the two bodies: +0 the shape, +8 its place (four columns, 16 bytes each). A shape: +16 its radius, from +32 its points
//   (the capsule's two ends; the triangle's three corners). r5: +4 how far apart still counts.
// r6 = who keeps the nearest contact: +4 its distance, +8 there is one, +16 where, +32 which way and how far, +44 the same distance.
//
// The game's code works in vectors that it writes to the stack number by number and reads back whole (the A57 waits for each of
// those), and it goes to and fro between the vector unit, where a number under 1.2e-38 is a zero, and the scalar one, where it is
// not: a write of the mode word each time, 44 ns on the console, up to twenty of them a call. Here nothing goes through memory and
// everything runs in the vector unit's mode. The same operations on the same numbers in the same order, so the same bits, as long
// as no scalar step meets a number that small: the processor's sticky flags say so (Small). They may be another function's, or a
// vector's, where such a number is a zero in the game too: they are cleared and the test is done once more, and if they are
// up again the call is declined and the game's own code does it. Up to the first ways out (most calls) no scalar step can meet one:
//   * the triangle's plane: |N|^2 and its inverse root come from vectors, so they are zero, not finite or at least 1.2e-38, and the
//     root is over 1e-19; its product with the inverse length of a side is flushed by the vector that takes it, in the game as here;
//   * the radii and the margin are looked at (Plain), and their sum is not zero.
// Not a number, or too large for one: the comparisons are the game's own, so the way taken is, and a contact with such a number in
// it is declined (a NaN's sign and payload depend on the order of the factors). So is one that the game takes from a place it never
// wrote: both its distances start at 3.4e38 or below -3.4e38, and only a margin or a radius of that size lets one of those through.
// Not written: the frames (dead at the return), so `inexact` in hand.txt. Also declined: anything not aligned to 16 bytes, another
// collector than sub_82A303C0, and a thread whose timers are on (the game's code writes two marks then).
// Checked: tools/tests/ac1_capsule_native.
#ifndef AC1_CAPSULE_WAY  // the test counts which ways were taken
#define AC1_CAPSULE_WAY(k) ((void)0)
#endif
namespace n_82A0E8E8 {

using V = simde__m128;
using u8 = uint8_t;
using u32 = uint32_t;

// A guest vector, its first word in lane 0 (the generated code has it in lane 3).
[[gnu::always_inline]] inline V Get(const u8* p) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))));
#else
  return simde_mm_castsi128_ps(simde_mm_shuffle_epi8(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p)),
                                                     simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)));
#endif
}
[[gnu::always_inline]] inline void Put(u8* p, V v) {
#if defined(__aarch64__)
  vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(simde__m128_to_neon_f32(v))));
#else
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p),
                        simde_mm_shuffle_epi8(simde_mm_castps_si128(v),
                                              simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)));
#endif
}
[[gnu::always_inline]] inline u32 Word(const u8* p) {
  u32 w;
  std::memcpy(&w, p, 4);
  return __builtin_bswap32(w);
}
[[gnu::always_inline]] inline float Single(const u8* p) { return std::bit_cast<float>(Word(p)); }

[[gnu::always_inline]] inline V All(float x) { return simde_mm_set1_ps(x); }
template <int L>
[[gnu::always_inline]] inline float Lane(V v) {
#if defined(__aarch64__)
  return vgetq_lane_f32(simde__m128_to_neon_f32(v), L);
#else
  return simde_mm_cvtss_f32(simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(L, L, L, L)));
#endif
}
template <int L>
[[gnu::always_inline]] inline V SetLane(V v, float x) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vsetq_lane_f32(x, simde__m128_to_neon_f32(v), L));
#else
  return simde_mm_insert_ps(v, simde_mm_set_ss(x), L << 4);
#endif
}
// v with lane 3 from w's lane L.
template <int L>
[[gnu::always_inline]] inline V Last(V v, V w) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vcopyq_laneq_f32(simde__m128_to_neon_f32(v), 3, simde__m128_to_neon_f32(w), L));
#else
  return simde_mm_insert_ps(v, w, L << 6 | 3 << 4);
#endif
}
[[gnu::always_inline]] inline V Mul(V a, V b) { return simde_mm_mul_ps(a, b); }
[[gnu::always_inline]] inline V Add(V a, V b) { return simde_mm_add_ps(a, b); }
[[gnu::always_inline]] inline V Sub(V a, V b) { return simde_mm_sub_ps(a, b); }
[[gnu::always_inline]] inline V MulAdd(V a, V b, V c) { return REX_VMADDFP(a, b, c); }
// a * b[L], and a * b[L] + c as the generated vmaddfp rounds it.
template <int L>
[[gnu::always_inline]] inline V Mul(V a, V b) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vmulq_laneq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b), L));
#else
  return simde_mm_mul_ps(a, simde_mm_shuffle_ps(b, b, SIMDE_MM_SHUFFLE(L, L, L, L)));
#endif
}
template <int L>
[[gnu::always_inline]] inline V MulAdd(V a, V b, V c) {
#if defined(__aarch64__) && defined(REX_VMX_FUSED_MADD)
  return simde__m128_from_neon_f32(vfmaq_laneq_f32(simde__m128_to_neon_f32(c), simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b), L));
#else
  return REX_VMADDFP(a, simde_mm_shuffle_ps(b, b, SIMDE_MM_SHUFFLE(L, L, L, L)), c);
#endif
}
// c - a * b: vnmsubfp, whose zero has the other sign (every use here adds something to it that is not a zero).
[[gnu::always_inline]] inline V Less(V a, V b, V c) {
#if defined(__aarch64__) && defined(REX_VMX_FUSED_MADD)
  return simde__m128_from_neon_f32(vfmsq_f32(simde__m128_to_neon_f32(c), simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)));
#else
  return REX_VNMSUBFP(a, b, c);
#endif
}
[[gnu::always_inline]] inline float Fused(float a, float b, float c) { return float(rex::ppc::FmaddsSingleKnown(a, b, c)); }
[[gnu::always_inline]] inline V Turned(V v) {  // (y, z, x, w)
  return simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(3, 0, 2, 1));
}
// The game's a.yzx * b.zxy - a.zxy * b.yzx, w as well: the products as (z, x, y, w), then turned.
[[gnu::always_inline]] inline V Cross(V a, V b) { return Turned(Sub(Mul(a, Turned(b)), Mul(Turned(a), b))); }
// vmsum3fp: (x + y) + (z + 0).
[[gnu::always_inline]] inline float Dot(V a, V b) {
#if defined(__aarch64__)
  return vaddvq_f32(vsetq_lane_f32(0.0f, vmulq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)), 3));
#else
  return simde_mm_cvtss_f32(simde_mm_dp_ps(a, b, 0x71));
#endif
}
// Four of them, one a lane.
[[gnu::always_inline]] inline V Dots(V a0, V b0, V a1, V b1, V a2, V b2, V a3, V b3) {
#if defined(__aarch64__)
  const auto three = [](V a, V b) { return vsetq_lane_f32(0.0f, vmulq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)), 3); };
  return simde__m128_from_neon_f32(vpaddq_f32(vpaddq_f32(three(a0, b0), three(a1, b1)), vpaddq_f32(three(a2, b2), three(a3, b3))));
#else
  return simde_mm_or_ps(simde_mm_or_ps(simde_mm_dp_ps(a0, b0, 0x71), simde_mm_dp_ps(a1, b1, 0x72)),
                        simde_mm_or_ps(simde_mm_dp_ps(a2, b2, 0x74), simde_mm_dp_ps(a3, b3, 0x78)));
#endif
}
[[gnu::always_inline]] inline V Flip(V v) { return simde_mm_xor_ps(v, simde_mm_set1_ps(-0.0f)); }
[[gnu::always_inline]] inline bool Any(V mask) {
#if defined(__aarch64__)
  return vget_lane_u64(vreinterpret_u64_u16(vmovn_u32(vreinterpretq_u32_f32(simde__m128_to_neon_f32(mask)))), 0) != 0;
#else
  return simde_mm_movemask_ps(mask) != 0;
#endif
}
// Which lanes are below zero: x 8, y 4, z 2, w 1.
[[gnu::always_inline]] inline u32 Below(V v) {
#if defined(__aarch64__)
  static constexpr uint32_t kBits[4] = {8, 4, 2, 1};
  return vaddvq_u32(vandq_u32(vcltzq_f32(simde__m128_to_neon_f32(v)), vld1q_u32(kBits)));
#else
  const int m = simde_mm_movemask_ps(simde_mm_cmpgt_ps(simde_mm_setzero_ps(), v));
  return u32((m & 1) << 3 | (m & 2) << 1 | (m & 4) >> 1 | (m & 8) >> 3);
#endif
}
// Every number of v is smaller than 2^64: no infinity, no NaN, and not the 3.4e38 the game starts a distance with.
[[gnu::always_inline]] inline bool Usual(V v) {
#if defined(__aarch64__)
  return vmaxvq_u32(vreinterpretq_u32_f32(vabsq_f32(simde__m128_to_neon_f32(v)))) < 0x5F800000u;
#else
  const simde__m128i bits = simde_mm_and_si128(simde_mm_castps_si128(v), simde_mm_set1_epi32(0x7FFFFFFF));
  return simde_mm_movemask_epi8(simde_mm_cmplt_epi32(bits, simde_mm_set1_epi32(0x5F800000))) == 0xFFFF;
#endif
}
// Zero, or from FLT_MIN to 2^64, no sign.
[[gnu::always_inline]] inline bool Plain(u32 bits) { return bits == 0 || bits - 0x00800000u < 0x5F800000u - 0x00800000u; }

// A step since the last look met a number under FLT_MIN and other than zero, or made one. a, b, c: what has to be worked out by now.
[[gnu::always_inline]] inline bool Small(V a, V b, u32 c) {
#if defined(__aarch64__)
  uint64_t flags;
  __asm__ volatile("mrs %0, fpsr" : "=r"(flags) : "w"(a), "w"(b), "r"(c));
  return (flags & 0x88u) != 0;  // IDC, UFC: with FZ on, an operand or a result that was flushed
#else
  __asm__ volatile("" : : "x"(a), "x"(b), "r"(c));
  return (simde_mm_getcsr() & 0x12u) != 0;  // DE, UE
#endif
}
[[gnu::always_inline]] inline void ClearSmall() {
#if defined(__aarch64__)
  __asm__ volatile("msr fpsr, xzr" : : : "memory");
#else
  simde_mm_setcsr(simde_mm_getcsr() & ~0x3Fu);
  __asm__ volatile("" : : : "memory");
#endif
}

struct Contact {
  V pos, normal;
  float distance;
};
// kOut: one of the first ways out; kNone: no contact; kNear: `out` is one, nearer than the margin.
enum Way { kOut, kNone, kNear, kDecline };

// sub_82AB80A8: the nearest points of the edge from p along d and the one from q along e. `at`: the one on the first; `apart`: from
// the second's to it; returns their distance's square. code: 1, 2 the first edge's far or near end, 4, 8 the second's.
struct Nearest {
  V at, apart;
  float square;
  u32 code;
};
[[gnu::always_inline]] inline Nearest Edges(V p, V d, float dd, V q, V e) {
  const V r = Sub(q, p);
  const V dots = Dots(d, e, e, e, d, r, e, r);
  const float de = Lane<0>(dots), ee = Lane<1>(dots), dr = Lane<2>(dots), er = Lane<3>(dots);
  const float de2 = de * de, whole = ee * dd;
  const float up = Fused(ee, dr, -(de * er)), down = __builtin_fabsf(whole - de2);
  Nearest n;
  float s, t;
  if (!(up * down < down * down)) {
    s = 1.0f, n.code = 1;
  } else if (!(up > 0.0f)) {
    s = 0.0f, n.code = 2;
  } else if (!(down > (de2 + whole) * std::bit_cast<float>(0x35800000u))) {  // side by side
    s = 1.0f, n.code = 1;
  } else {
    s = up / down, n.code = 0;
  }
  t = Fused(de, s, -er);
  const bool within = t < ee;
  if (within && t > 0.0f) {
    t = t / ee;
  } else {
    t = within ? 0.0f : 1.0f;
    n.code = within ? 8 : 4;
    const float x = Fused(de, t, dr);
    if (!(x > 0.0f)) {
      s = 0.0f, n.code |= 2;
    } else if (x < dd) {
      s = x / dd;
    } else {
      s = 1.0f, n.code |= 1;
    }
  }
  n.at = MulAdd(d, All(s), p);
  n.apart = Sub(n.at, MulAdd(e, All(t), q));
  n.square = Dot(n.apart, n.apart);
  return n;
}

// Everything after the first ways out.
struct Known {
  V end[2];      // the capsule's ends
  V corner[3];   // the triangle's corners
  V side[3];     // C - B, A - C, B - A
  V n;           // its plane's direction, w = 0
  V x, y, z;     // the three sides' directions and the plane's: x of each, y of each, z of each
  V q[2];        // how far the ends lie outside the three sides and over the plane
  float radius, r;  // the triangle's radius, and both together
};

// The capsule's edge goes through the plane inside the triangle.
[[gnu::always_inline]] inline void Through(const Known& k, const u32 (&in)[2], const float (&over)[2], Contact& c) {
  c.distance = std::bit_cast<float>(0xFF7FFFEEu);
  for (u32 e = 0; e < 2; ++e) {
    if ((in[e] & 14u) != 14u) continue;
    const float g = -__builtin_fabsf(over[e]) - k.r;
    if (!(g > c.distance)) continue;
    const float t = (in[e] & 1u) ? k.radius - over[e] : -k.radius - over[e];
    c.normal = (in[e] & 1u) ? k.n : Flip(k.n);
    c.pos = MulAdd(k.n, All(t), k.end[e]);
    c.distance = g;
  }
  const V dir = Sub(k.q[1], k.q[0]);
  alignas(16) float from[4], along[4], xs[4], ys[4], zs[4];
  simde_mm_store_ps(from, k.q[0]);
  simde_mm_store_ps(along, dir);
  simde_mm_store_ps(xs, k.x);
  simde_mm_store_ps(ys, k.y);
  simde_mm_store_ps(zs, k.z);
  const float w = along[3], w2 = w * w;
  for (u32 i = 0; i < 3; ++i) {
    const float reach = c.distance + k.r, a = from[i], b = along[i];
    const float inv = 1.0f / Fused(b, b, w2);
    float u = Fused(over[0], b, -(w * a));
    u = u * u;
    const float h2 = u * inv;
    if (!(h2 < reach * reach)) continue;
    float t = Fused(a, b, w * over[0]);
    t = -(t * inv);
    if (!(t > std::bit_cast<float>(0xB8D1B717u)) || !(t < std::bit_cast<float>(0x3F800347u))) continue;
    const V side = simde_mm_setr_ps(xs[i], ys[i], zs[i], 0.0f);
    const float k1 = w < 0.0f ? -w : w, k2 = -(w < 0.0f ? -b : b);
    const float h = -__builtin_sqrtf(h2);
    V v = MulAdd(k.n, All(k2), Mul(side, All(k1)));
    v = Mul(v, All(1.0f / __builtin_sqrtf(Dot(v, v))));
    const V along_t = All(t);
    V pos = Mul(Sub(All(1.0f), along_t), k.end[0]);
    pos = MulAdd(along_t, k.end[1], pos);
    c.pos = MulAdd(v, All(k.radius - h), pos);
    c.normal = v;
    c.distance = h - k.r;
  }
}

// The triangle's sides against the capsule's edge. one: for the edge as a whole, else for its end r.
[[gnu::always_inline]] inline void Sides(const Known& k, V d, float dd, const u32 (&in)[2], u32 r, bool one, Contact& c) {
  const u32 inside = one ? in[0] & in[1] : in[r];
  for (u32 i = 0; i < 3; ++i) {
    if (inside & (8u >> i)) continue;
    const V side = k.side[i];
    Nearest n = Edges(k.end[0], d, dd, k.corner[i == 2 ? 0 : i + 1], side);
    const float reach = c.distance + k.r;
    if (!(n.square < reach * reach)) continue;
    if ((1u << r) & n.code) {
      if (!one) continue;
      r = 1;
    }
    V v;
    if (n.code == 0) {
      v = Cross(d, side);
    } else if (n.square > std::bit_cast<float>(0x28800000u)) {
      v = n.apart;
    } else {
      alignas(16) float xs[4], ys[4], zs[4];
      simde_mm_store_ps(xs, k.x);
      simde_mm_store_ps(ys, k.y);
      simde_mm_store_ps(zs, k.z);
      n.apart = simde_mm_setr_ps(xs[i], ys[i], zs[i], 0.0f);
      v = Cross(d, side);
      if (!(Dot(v, v) > std::bit_cast<float>(0x28800000u))) v = n.apart;
    }
    v = Mul(v, All(1.0f / __builtin_sqrtf(Dot(v, v))));
    float w = Dot(v, n.apart);
    if (w < 0.0f) {
      v = Flip(v);
      w = -w;
    }
    c.pos = MulAdd(v, All(k.radius - w), n.at);
    c.normal = v;
    c.distance = w - k.r;
  }
}

// v in the place p0 to p3 (or against four planes).
[[gnu::always_inline]] inline V Placed(V p0, V p1, V p2, V p3, V v) {
  return Add(MulAdd<2>(p2, v, MulAdd<1>(p1, v, Mul<0>(p0, v))), p3);
}

// a: the capsule's shape, b: the triangle's; c, d: their places.
[[gnu::always_inline]] inline Way Test(const u8* never_asked, const u8* a, const u8* b, const u8* c, const u8* d, float margin,
                                       Contact& out) {
  const float radius = Single(b + 16), both = Single(a + 16) + radius, reach = both + margin;
  if (reach == 0.0f) [[unlikely]] return kDecline;

  // sub_82AB83B0: one over the length of each side and of N, from the triangle's own corners.
  const V a0 = Get(b + 32), b0 = Get(b + 48), c0 = Get(b + 64);
  const V s0 = Sub(c0, b0), s1 = Sub(a0, c0), s2 = Sub(b0, a0), n0 = Cross(s0, s1);
  const V squares = Dots(s0, s0, s1, s1, s2, s2, n0, n0);
  const V half = All(0.5f);
  const V guess = REX_VRSQRTEFP(squares);
  const V inv = MulAdd(guess, Less(Mul(squares, half), Mul(guess, guess), half), guess);
  const float plane = -(Lane<3>(squares) * Lane<3>(inv) * Lane<0>(inv));

  const V d0 = Get(d), d1 = Get(d + 16), d2 = Get(d + 32), d3 = Get(d + 48);
  const V A = Placed(d0, d1, d2, d3, a0), B = Placed(d0, d1, d2, d3, b0), C = Placed(d0, d1, d2, d3, c0);
  const V e0 = Get(c), e1 = Get(c + 16), e2 = Get(c + 32), e3 = Get(c + 48);
  const V P = Placed(e0, e1, e2, e3, Get(a + 32)), Q = Placed(e0, e1, e2, e3, Get(a + 48));

  // sub_82AB9428: the directions out of the three sides, in the plane, and the plane's own; x of all four in x, and so on.
  const V bc = Sub(C, B), ca = Sub(A, C), ab = Sub(B, A);
  const V n = Mul<3>(Cross(bc, ca), inv);
  const V low = simde_mm_unpacklo_ps(bc, ab), high = simde_mm_unpackhi_ps(bc, ab);
  const V mid_low = simde_mm_unpacklo_ps(ca, ca), mid_high = simde_mm_unpackhi_ps(ca, ca);
  const V sx = Mul(simde_mm_unpacklo_ps(low, mid_low), inv), sy = Mul(simde_mm_unpackhi_ps(low, mid_low), inv),
          sz = Mul(simde_mm_unpacklo_ps(high, mid_high), inv);
  const V x = Last<0>(Sub(Mul<2>(sy, n), Mul<1>(sz, n)), n);
  const V y = Last<1>(Sub(Mul<0>(sz, n), Mul<2>(sx, n)), n);
  const V z = Last<2>(Sub(Mul<1>(sx, n), Mul<0>(sy, n)), n);
  const V moved = SetLane<0>(simde_mm_setzero_ps(), plane);
  const V q0 = Placed(x, y, z, moved, Sub(P, A)), q1 = Placed(x, y, z, moved, Sub(Q, A));

  // Both ends beyond one side or over the plane; both under it.
  const V reach4 = All(reach);
  if (Any(simde_mm_and_ps(simde_mm_cmpgt_ps(q0, reach4), simde_mm_cmpgt_ps(q1, reach4)))) return AC1_CAPSULE_WAY(Lane<3>(q0) > reach && Lane<3>(q1) > reach ? 0 : 1), kOut;
  const float over0 = Lane<3>(q0), over1 = Lane<3>(q1);
  if (over0 < -reach && over1 < -reach) return AC1_CAPSULE_WAY(2), kOut;

  const Known k = {{P, Q}, {A, B, C}, {bc, ca, ab}, n, x, y, z, {q0, q1}, radius, both};
  const u32 in[2] = {Below(q0), Below(q1)};
  const float over[2] = {over0, over1};
  Contact at[2];
  at[0].distance = at[1].distance = std::bit_cast<float>(0x7F7FFFEEu);
  at[0].pos = at[0].normal = at[1].pos = at[1].normal = simde_mm_setzero_ps();

  bool through = false;
  if ((in[0] ^ in[1]) & 1u) {
    const V f = All(over0 / (over0 - over1));
    const V v = MulAdd(f, q1, Mul(Sub(All(1.0f), f), q0));
    through = simde_mm_movemask_epi8(simde_mm_cmpeq_epi32(
                  simde_mm_castps_si128(simde_mm_or_ps(simde_mm_cmpgt_ps(simde_mm_setzero_ps(), v), Get(never_asked))),
                  simde_mm_set1_epi32(-1))) == 0xFFFF;
  }
  if (through) {
    AC1_CAPSULE_WAY(3);
    Through(k, in, over, at[1]);
  } else {
    const V along = Sub(Q, P);
    const float square = Dot(along, along);
    if (((in[0] | in[1]) & 14u) != 14u) {
      AC1_CAPSULE_WAY(4);
      Sides(k, along, square, in, 0, true, at[0]);
    } else {
      for (u32 r = 0; r < 2; ++r) {
        if ((in[r] & 14u) != 14u) {
          AC1_CAPSULE_WAY(5);
          Sides(k, along, square, in, r, false, at[r]);
          continue;
        }
        const bool under = in[r] & 1u;
        AC1_CAPSULE_WAY(6);
        at[r].pos = MulAdd(n, All((under ? -radius : radius) - over[r]), k.end[r]);
        at[r].normal = under ? Flip(n) : n;
        at[r].distance = (under ? -over[r] : over[r]) - both;
      }
    }
  }
  out = at[at[0].distance < at[1].distance ? 0 : 1];
  return out.distance < margin ? kNear : kNone;
}

[[gnu::always_inline]] inline bool Run(PPCContext& __restrict ctx, uint8_t* base) {
  const auto raw = [&](u32 address) { return ::banjo::hot::Raw(base, address); };
  const u32 keeper = ctx.r6.u32;
  const u32 a = Word(raw(ctx.r3.u32)), c = Word(raw(ctx.r3.u32 + 8)), b = Word(raw(ctx.r4.u32)), d = Word(raw(ctx.r4.u32 + 8));
  constexpr u32 kEnd = 0xDFFFF000u;  // below it every stretch is one piece of the host's memory
  if (((a | b | c | d | keeper) & 15u) || a >= kEnd || b >= kEnd || c >= kEnd || d >= kEnd || keeper >= kEnd) [[unlikely]] return false;
  if (Word(raw(Word(raw(keeper)) + 4)) != 0x82A303C0u) [[unlikely]] return false;
  const u32 timers = Word(raw(Word(raw(ctx.r13.u32)) + 12));
  if (Word(raw(timers + 4)) < Word(raw(timers + 12))) [[unlikely]] return false;
  const u8 *const shape_a = raw(a), *const shape_b = raw(b);
  const u32 margin = Word(raw(ctx.r5.u32 + 4));
  if (!Plain(Word(shape_a + 16)) || !Plain(Word(shape_b + 16)) || !Plain(margin & 0x7FFFFFFFu)) [[unlikely]] return false;
  u8* const kept = raw(keeper);

  ctx.fpscr.enableFlushMode();
#if defined(__aarch64__)
  constexpr bool kLookAlways = false;
  const auto leave = [](bool done) { return done; };
#else
  // x86 says that an operand was that small only where it does not read it as zero: read as it is, and declined if there was one.
  constexpr bool kLookAlways = true;
  simde_mm_setcsr(ctx.fpscr.csr & ~0x7Fu);
  const auto leave = [&](bool done) {
    simde_mm_setcsr(ctx.fpscr.csr);
    return done;
  };
#endif
  __asm__ volatile("" : : : "memory");  // nothing below is worked out before the mode is set
  for (bool again = false;; again = true) {
    Contact found;
    found.pos = found.normal = simde_mm_setzero_ps();
    found.distance = 0.0f;
    const Way way = Test(raw(0x82CAB940u), shape_a, shape_b, raw(c), raw(d), std::bit_cast<float>(margin), found);
    if (way == kDecline) [[unlikely]] return leave(false);
    if (way == kOut && !kLookAlways) return true;
    // sub_82A303C0: the nearest one so far.
    const bool nearer = way == kNear && (!kept[8] || found.distance < Single(kept + 44));
    const V direction = SetLane<3>(found.normal, found.distance);
    if (!Small(found.pos, direction, nearer)) [[likely]] {
      if (!nearer) return leave(true);
      if (!Usual(found.pos) || !Usual(direction)) [[unlikely]] return leave(false);
      kept[8] = 1;
      Put(kept + 16, found.pos);
      Put(kept + 32, direction);
      const u32 distance = __builtin_bswap32(std::bit_cast<u32>(found.distance));
      std::memcpy(kept + 4, &distance, 4);
      ::banjo::hot::Card(base, keeper, 48);
      return leave(true);
    }
    if (again) [[unlikely]] return leave(false);
    AC1_CAPSULE_WAY(7);
    ClearSmall();
  }
}

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kCapsule)) [[unlikely]] return false;
  return Run(ctx, base);
}

}  // namespace n_82A0E8E8
#undef AC1_CAPSULE_WAY
