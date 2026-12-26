// ac1-nx (2026-12-26): a person's pose from an animation, sub_8238D778 with the sixteen track readers it calls through the table at
// 0x82CB1AA0 (sub_821EE350, sub_821F0E08 and so on), their searches sub_821F42D0 / sub_821F4188 and the blend of two rotations
// (sub_821DA8F0, sub_821DA868; along the arc: sub_8213DBD0, sub_8213DD00, sub_8213DE10, sub_8213DFA8). Included inside
// `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
// r3 = what is played: +4 (its +96: which level), +16 a mask, +20 (its +4: the time), +28 (its +36: where each track lies), +40 for each
//   track the key it was at last, +56 the skeleton (+4 its bones, 12 bytes each, where a bone's part of the pose begins at +4; +84 the
//   bone of a track), +60 the lists (+0 the entries: a track's number and its bone's; +4, +40, +44 which of them for which level).
// r4 = where to: +88 how the pose is kept (0 here), +96 the pose. r5: with +16, which level.
//
// A track is a byte that says how its keys are kept, a byte with their number n, n - 1 times (bytes or half words) and the keys. The
// game takes one track after the other: finds the two keys about the time (from where it was last), makes two rotations or two places of
// them, blends them and writes the result. On the console most of that is waiting: for the track's memory, for the key's, for two
// writes of the mode word a track (44 ns each), and for one long chain of vector steps, which the A57 could work on four of at once.
// Here a block of tracks goes through together: their addresses first, with a prefetch each; then what they are and where their last
// key lies, with a prefetch; then the search; then the numbers, a track a lane, four or eight tracks at a time. Every step on the
// numbers is the game's, in its order, so the bits are the same.
//
// The order of the tracks can only be told from the pose where two of them write to the same place: a block ends before a track that
// does not lie behind all of the block's others. A reader that is not one of the sixteen
// is called as the game calls it, with everything before it written. Declined, with nothing written: a pose kept in another way
// (+88), a time or one of the three factors that is not a usual number.
// Not written: the frames and the volatile registers (dead at the return), so `inexact` in hand.txt.
// Checked: tools/tests/ac1_anim_native. The one thing left open there: which of two different NaNs a sum hands on, for keys kept as
// floats that hold NaNs (the compiler may turn a sum's sides round, in the game's code as here).
#ifndef AC1_ANIM_WAY  // the test counts which ways were taken
#define AC1_ANIM_WAY(k, n) ((void)0)
#endif
namespace n_8238D778 {

using V = simde__m128;
using I = simde__m128i;
using u8 = uint8_t;
using u32 = uint32_t;

[[gnu::always_inline]] inline u32 Word(const u8* p) {
  u32 w;
  std::memcpy(&w, p, 4);
  return __builtin_bswap32(w);
}
[[gnu::always_inline]] inline u32 Half(const u8* p) {
  uint16_t h;
  std::memcpy(&h, p, 2);
  return __builtin_bswap16(h);
}
// Zero, or from FLT_MIN to 2^64, no sign.
[[gnu::always_inline]] inline bool Plain(u32 bits) { return bits == 0 || bits - 0x00800000u < 0x5F800000u - 0x00800000u; }

// ---- four lanes, a track each

[[gnu::always_inline]] inline V All(float x) { return simde_mm_set1_ps(x); }
[[gnu::always_inline]] inline V AllBits(u32 x) { return simde_mm_castsi128_ps(simde_mm_set1_epi32(int(x))); }
[[gnu::always_inline]] inline I Ints(u32 x) { return simde_mm_set1_epi32(int(x)); }

// A word of each, as it lies in memory (the byte with the lowest address lowest).
[[gnu::always_inline]] inline I Words(const u8* a, const u8* b, const u8* c, const u8* d) {
#if defined(__aarch64__)
  typedef uint32_t Any __attribute__((aligned(1), may_alias));
  uint32x4_t v = vsetq_lane_u32(*reinterpret_cast<const Any*>(a), vdupq_n_u32(0), 0);
  v = vld1q_lane_u32(reinterpret_cast<const Any*>(b), v, 1);
  v = vld1q_lane_u32(reinterpret_cast<const Any*>(c), v, 2);
  v = vld1q_lane_u32(reinterpret_cast<const Any*>(d), v, 3);
  return simde__m128i_from_neon_u32(v);
#else
  u32 w[4];
  std::memcpy(w, a, 4), std::memcpy(w + 1, b, 4), std::memcpy(w + 2, c, 4), std::memcpy(w + 3, d, 4);
  return simde_mm_set_epi32(int(w[3]), int(w[2]), int(w[1]), int(w[0]));
#endif
}
// The bytes of each word turned round.
[[gnu::always_inline]] inline I Turned(I v) {
#if defined(__aarch64__)
  return simde__m128i_from_neon_u8(vrev32q_u8(simde__m128i_to_neon_u8(v)));
#else
  return simde_mm_shuffle_epi8(v, simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
#endif
}
template <int N>
[[gnu::always_inline]] inline I Right(I v) {
#if defined(__aarch64__)
  return simde__m128i_from_neon_u32(vshrq_n_u32(simde__m128i_to_neon_u32(v), N));
#else
  return simde_mm_srli_epi32(v, N);
#endif
}
template <int N>
[[gnu::always_inline]] inline I RightSigned(I v) {
#if defined(__aarch64__)
  return simde__m128i_from_neon_i32(vshrq_n_s32(simde__m128i_to_neon_i32(v), N));
#else
  return simde_mm_srai_epi32(v, N);
#endif
}
template <int N>
[[gnu::always_inline]] inline I Left(I v) {
#if defined(__aarch64__)
  return simde__m128i_from_neon_u32(vshlq_n_u32(simde__m128i_to_neon_u32(v), N));
#else
  return simde_mm_slli_epi32(v, N);
#endif
}
[[gnu::always_inline]] inline I And(I a, I b) { return simde_mm_and_si128(a, b); }
// All ones where the bit is set.
[[gnu::always_inline]] inline V Has(I v, u32 bit) {
#if defined(__aarch64__)
  return simde__m128_from_neon_u32(vtstq_u32(simde__m128i_to_neon_u32(v), vdupq_n_u32(bit)));
#else
  return simde_mm_castsi128_ps(simde_mm_cmpeq_epi32(simde_mm_and_si128(v, Ints(bit)), Ints(bit)));
#endif
}
[[gnu::always_inline]] inline V Zero(I v) { return simde_mm_castsi128_ps(simde_mm_cmpeq_epi32(v, simde_mm_setzero_si128())); }
[[gnu::always_inline]] inline V Number(I v) { return simde_mm_cvtepi32_ps(v); }
// m ? a : b, m all ones or zero in a lane.
[[gnu::always_inline]] inline V Sel(V m, V a, V b) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vbslq_f32(simde__m128_to_neon_u32(m), simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)));
#else
  return simde_mm_blendv_ps(b, a, m);
#endif
}
[[gnu::always_inline]] inline V Mul(V a, V b) { return simde_mm_mul_ps(a, b); }
[[gnu::always_inline]] inline V Add(V a, V b) { return simde_mm_add_ps(a, b); }
[[gnu::always_inline]] inline V Sub(V a, V b) { return simde_mm_sub_ps(a, b); }

// ---- the same for four or eight tracks: N vectors, each step on both before the next one

template <int N>
struct W {
  V v[N];
};
#define AC1_ANIM_EACH(result, expression)                \
  W<N> r;                                                \
  {                                                      \
    constexpr int k = 0;                                 \
    r.v[k] = (expression);                               \
  }                                                      \
  if constexpr (N == 2) {                                \
    constexpr int k = N - 1;                             \
    r.v[k] = (expression);                               \
  }                                                      \
  return r
template <int N>
[[gnu::always_inline]] inline W<N> Same(V c) { AC1_ANIM_EACH(r, c); }
template <int N>
[[gnu::always_inline]] inline W<N> operator*(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_mul_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> operator+(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_add_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> operator-(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_sub_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> operator^(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_xor_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> operator&(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_and_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> operator|(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_or_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> MulAdd(const W<N>& a, const W<N>& b, const W<N>& c) { AC1_ANIM_EACH(r, REX_VMADDFP(a.v[k], b.v[k], c.v[k])); }
// -(a * b - c)
template <int N>
[[gnu::always_inline]] inline W<N> Less(const W<N>& a, const W<N>& b, const W<N>& c) { AC1_ANIM_EACH(r, REX_VNMSUBFP(a.v[k], b.v[k], c.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> Inverse(const W<N>& a) { AC1_ANIM_EACH(r, REX_VREFP(a.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> InverseRoot(const W<N>& a) { AC1_ANIM_EACH(r, REX_VRSQRTEFP(a.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> Over(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_cmpgt_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> Equal(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_cmpeq_ps(a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> SameBits(const W<N>& a, const W<N>& b) {
  AC1_ANIM_EACH(r, simde_mm_castsi128_ps(simde_mm_cmpeq_epi32(simde_mm_castps_si128(a.v[k]), simde_mm_castps_si128(b.v[k]))));
}
template <int N>
[[gnu::always_inline]] inline W<N> Without(const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, simde_mm_andnot_ps(b.v[k], a.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> Sel(const W<N>& m, const W<N>& a, const W<N>& b) { AC1_ANIM_EACH(r, Sel(m.v[k], a.v[k], b.v[k])); }
template <int N>
[[gnu::always_inline]] inline W<N> Nearest(const W<N>& a) {
#if defined(__aarch64__)
  AC1_ANIM_EACH(r, simde__m128_from_neon_f32(vrndnq_f32(simde__m128_to_neon_f32(a.v[k]))));
#else
  AC1_ANIM_EACH(r, simde_mm_round_ps(a.v[k], SIMDE_MM_FROUND_TO_NEAREST_INT | SIMDE_MM_FROUND_NO_EXC));
#endif
}
template <int N>
[[gnu::always_inline]] inline W<N> Load(const float* p) { AC1_ANIM_EACH(r, simde_mm_loadu_ps(p + 4 * k)); }
#undef AC1_ANIM_EACH

// 1 / x as the game makes it: the estimate, two steps, and the estimate alone where the first step gave no number.
template <int N>
[[gnu::always_inline]] inline W<N> Divided(const W<N>& x) {
  const W<N> one = Same<N>(All(1.0f)), first = Inverse(x);
  const W<N> second = MulAdd(first, Less(x, first, one), first);
  return Sel(Equal(second, second), MulAdd(second, Less(x, second, one), second), first);
}

// ---- a block of tracks

constexpr u32 kBlock = 64;
enum What : u8 { kThree, kFour, kSix, kTwo, kTwelve, kPlaceFour, kPlaceSix, kByte, kGame };
struct Form {
  u8 wide;  // the times are half words
  u8 mask;  // the keys begin at a multiple of this + 1
  u8 step;  // from one key to the next
  u8 what;
};
inline constexpr Form kForms[] = {
    {0, 0, 0, kGame},                                    // 0: not asked yet
    {0, 0, 0, kGame},                                    // 1: another reader
    {1, 0, 3, kThree},     {0, 0, 3, kThree},            // 2, 3: sub_821EE350, sub_821EE218
    {1, 3, 4, kFour},      {0, 3, 4, kFour},             // 4, 5: sub_821EE918, sub_821EE770
    {1, 1, 6, kSix},       {0, 1, 6, kSix},              // 6, 7: sub_821EF098, sub_821EEF40
    {1, 1, 2, kTwo},       {0, 1, 2, kTwo},              // 8, 9: sub_821EDCE8, sub_821EDB38
    {1, 3, 12, kTwelve},   {0, 3, 12, kTwelve},          // 10, 11: sub_821EFC50, sub_821EFA88
    {1, 3, 4, kPlaceFour}, {0, 3, 4, kPlaceFour},        // 12, 13: sub_821F0E08, sub_821F0B78
    {1, 1, 6, kPlaceSix},  {0, 1, 6, kPlaceSix},         // 14, 15: sub_821F17D8, sub_821F1580
    {1, 0, 1, kByte},      {0, 0, 1, kByte},             // 16, 17: sub_821F3A28, sub_821F39B0
};
[[gnu::noinline]] inline u32 KindOf(uint8_t* base, u32 type) {
  const u32 reader = Word(::banjo::hot::Raw(base, 0x82CB1AA0u + 4 * type));
  switch (Word(::banjo::hot::Raw(base, reader + 8))) {
    case 0x821EE350u: return 2;
    case 0x821EE218u: return 3;
    case 0x821EE918u: return 4;
    case 0x821EE770u: return 5;
    case 0x821EF098u: return 6;
    case 0x821EEF40u: return 7;
    case 0x821EDCE8u: return 8;
    case 0x821EDB38u: return 9;
    case 0x821EFC50u: return 10;
    case 0x821EFA88u: return 11;
    case 0x821F0E08u: return 12;
    case 0x821F0B78u: return 13;
    case 0x821F17D8u: return 14;
    case 0x821F1580u: return 15;
    case 0x821F3A28u: return 16;
    case 0x821F39B0u: return 17;
  }
  return 1;
}

struct Lane {
  const u8* key;  // the one before the time
  u32 times;      // when it is and when the next one is, 16 bits each; 0: there is no next one (a next one's time is over the time, so over 0)
  u32 out;        // the pose's 16 bytes
};
struct Block {
  u32 data[kBlock], hint[kBlock], out[kBlock];
  const u8* keys[kBlock];
  Form form[kBlock];
  u32 n[8];
  Lane lanes[7][kBlock + 8];
  // The rotations: x y z w of the key before, then of the key after.
  alignas(16) float q[8][kBlock + 8];
  alignas(16) u32 times[kBlock + 8];
  alignas(16) u32 limit[kBlock + 8];  // a product under it: along the arc
  alignas(16) float share[kBlock + 8];
  u8* to[kBlock + 8];
  u8 arcs[kBlock + 16];
  u32 narcs;
  V time, first, second;  // and what a time is multiplied with to be seconds
};

// How far the time is from the first key's to the second's, 0 to 1.
template <int N>
[[gnu::always_inline]] inline W<N> Share(const Block& b, const W<N>& times) {
  W<N> t0, t1, t;
  for (int k = 0; k < N; ++k) {
    const I both = simde_mm_castps_si128(times.v[k]);
    t0.v[k] = Mul(Number(Right<16>(both)), b.first);
    t1.v[k] = Mul(Number(And(both, Ints(0xFFFFu))), b.second);
    t.v[k] = rex::ppc::VMinFp(t1.v[k], rex::ppc::VMaxFp(t0.v[k], b.time));
  }
  return (t - t0) * Divided(t1 - t0);
}
template <int N>
[[gnu::always_inline]] inline W<N> NoNext(const W<N>& times) {
  W<N> r;
  for (int k = 0; k < N; ++k) r.v[k] = Zero(simde_mm_castps_si128(times.v[k]));
  return r;
}
// Four tracks' x, y, z, w to where each belongs.
[[gnu::always_inline]] inline void Write(u8* a, u8* b, u8* c, u8* d, V x, V y, V z, V w) {
  const V xz = simde_mm_unpacklo_ps(x, z), yw = simde_mm_unpacklo_ps(y, w), xz2 = simde_mm_unpackhi_ps(x, z), yw2 = simde_mm_unpackhi_ps(y, w);
  const auto put = [](u8* p, V v) { simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p), Turned(simde_mm_castps_si128(v))); };
  put(a, simde_mm_unpacklo_ps(xz, yw));
  put(b, simde_mm_unpackhi_ps(xz, yw));
  put(c, simde_mm_unpacklo_ps(xz2, yw2));
  put(d, simde_mm_unpackhi_ps(xz2, yw2));
}

// ---- rotations

struct Four {
  V x, y, z, w;
};
// A key keeps three numbers of the four and two bits that say which one it left out: the largest, made from the others here.
[[gnu::always_inline]] inline Four Whole(V a, V b, V c, V p, V q, V sign, bool with_sign) {
  const V left = Sub(All(1.0f), Add(Mul(c, c), Add(Mul(b, b), Mul(a, a))));
  V big = Mul(left, REX_VRSQRTEFP(left));
  if (with_sign) big = Mul(big, sign);
  return {Sel(simde_mm_or_ps(p, q), a, big), Sel(p, b, Sel(q, big, a)), Sel(p, Sel(q, c, big), b), Sel(simde_mm_and_ps(p, q), big, c)};
}
template <int K>
[[gnu::always_inline]] inline Four Key(const u8* k0, const u8* k1, const u8* k2, const u8* k3, [[maybe_unused]] V alone) {
  const V down = AllBits(0xBF3504F3u);
  const auto number = [&](I bits, u32 scale) { return REX_VMADDFP(Number(bits), AllBits(scale), down); };
  const V none = simde_mm_setzero_ps();
  if constexpr (K == kThree) {  // bytes, a bit on top of the first two (from the byte before: never past the end)
    const I w = Words(k0 - 1, k1 - 1, k2 - 1, k3 - 1), m = Ints(0x7Fu);
    return Whole(number(And(Right<8>(w), m), 0x3C3671D7u), number(And(Right<16>(w), m), 0x3C3671D7u), number(And(Right<24>(w), m), 0x3C3671D7u),
                 Has(w, 1u << 23), Has(w, 1u << 15), none, false);
  } else if constexpr (K == kFour) {  // 2, 10, 10, 10 bits
    const I w = Turned(Words(k0, k1, k2, k3)), m = Ints(0x3FFu);
    return Whole(number(And(Right<20>(w), m), 0x3AB504F3u), number(And(Right<10>(w), m), 0x3AB504F3u), number(And(w, m), 0x3AB504F3u),
                 Has(w, 1u << 31), Has(w, 1u << 30), none, false);
  } else if constexpr (K == kSix) {  // half words, a bit on top of the first two
    const I u = Turned(Words(k0 - 2, k1 - 2, k2 - 2, k3 - 2)), w = Turned(Words(k0 + 2, k1 + 2, k2 + 2, k3 + 2)), m = Ints(0x7FFFu);
    // The reader of a lone key keeps the third's top bit.
    const I m3 = simde_mm_or_si128(m, And(simde_mm_castps_si128(alone), Ints(0x8000u)));
    return Whole(number(And(u, m), 0x3835065Du), number(And(Right<16>(w), m), 0x3835065Du), number(And(w, m3), 0x3835065Du), Has(w, 1u << 31),
                 Has(u, 1u << 15), none, false);
  } else if constexpr (K == kTwo) {  // 2 bits, the largest's sign, a bit, 4, 4, 4 (1 or -1 made of bits: a compiler's `-x` would turn a NaN's sign)
    const I w = Turned(Words(k0 - 2, k1 - 2, k2 - 2, k3 - 2)), m = Ints(0xFu);
    return Whole(number(And(Right<8>(w), m), 0x3DC11659u), number(And(Right<4>(w), m), 0x3DC11659u), number(And(w, m), 0x3DC11659u),
                 Has(w, 1u << 15), Has(w, 1u << 14), simde_mm_castsi128_ps(simde_mm_or_si128(And(Left<18>(w), Ints(1u << 31)), Ints(0x3F800000u))), true);
  } else {  // three floats, the bit at the end of the first two
    const I a = Turned(Words(k0, k1, k2, k3)), b = Turned(Words(k0 + 4, k1 + 4, k2 + 4, k3 + 4)), c = Turned(Words(k0 + 8, k1 + 8, k2 + 8, k3 + 8));
    return Whole(simde_mm_castsi128_ps(a), simde_mm_castsi128_ps(b), simde_mm_castsi128_ps(c), Has(b, 1u), Has(a, 1u), none, false);
  }
}
// The block's tracks of one kind to the end of the rotations, from place `at`.
template <int K>
[[gnu::always_inline]] inline u32 Take(uint8_t* base, Block& b, u32 at) {
  const u32 n = b.n[K];
  if (n == 0) return at;
  constexpr u32 step = K == kThree ? 3 : K == kFour ? 4 : K == kSix ? 6 : K == kTwo ? 2 : 12;
  Lane* const lanes = b.lanes[K];
  lanes[n] = lanes[n + 1] = lanes[n + 2] = lanes[n - 1];
  const I limit = Ints(K == kTwo ? 0x80000000u : 0x3F7D466Bu);  // the two-byte ones never go along the arc
  for (u32 i = 0; i < n; i += 4) {
    const Lane* const l = lanes + i;
    const auto word = [&](int k) { return reinterpret_cast<const u8*>(&l[k].times); };
    const I times = Words(word(0), word(1), word(2), word(3));
    const V alone = Zero(times);
    const auto next = [&](int k) { return l[k].times ? l[k].key + step : l[k].key; };
    const Four p = Key<K>(l[0].key, l[1].key, l[2].key, l[3].key, alone), q = Key<K>(next(0), next(1), next(2), next(3), alone);
    const u32 to = at + i;
    simde_mm_storeu_ps(b.q[0] + to, p.x);
    simde_mm_storeu_ps(b.q[1] + to, p.y);
    simde_mm_storeu_ps(b.q[2] + to, p.z);
    simde_mm_storeu_ps(b.q[3] + to, p.w);
    simde_mm_storeu_ps(b.q[4] + to, q.x);
    simde_mm_storeu_ps(b.q[5] + to, q.y);
    simde_mm_storeu_ps(b.q[6] + to, q.z);
    simde_mm_storeu_ps(b.q[7] + to, q.w);
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(b.times + to), times);
    simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(b.limit + to), limit);
    for (int k = 0; k < 4; ++k) b.to[to + k] = ::banjo::hot::Raw(base, l[k].out);
  }
  return at + n;
}

// sub_8213DE10: the arc tangent.
template <int N>
[[gnu::always_inline]] inline W<N> ArcTangent(const W<N>& t) {
  const auto c = [](u32 bits) { return Same<N>(AllBits(bits)); };
  const W<N> one = c(0x3F800000u), sign = c(0x80000000u);
  const W<N> size = Without(t, sign), over = Over(size, one);
  W<N> u = Sel(over, Divided(size), size);
  const W<N> wide = Over(u, c(0x3E8930A3u));  // over tan 15 degrees: turned back by 30
  const W<N> turned = (MulAdd(u, c(0x3F3B67AFu), u) + c(0xBF800000u)) * Divided(u + c(0x3FDDB3D7u));
  const W<N> base_angle = Sel(wide, Sel(over, c(0x3F860A92u), c(0x3F060A92u)), over & c(0x3FC90FDBu));
  u = Sel(wide, turned, u);
  const W<N> g = u * u;
  W<N> p = MulAdd(g, c(0xBF566BD7u), c(0xC107E9FBu)), q = g + c(0x4170624Fu);
  p = MulAdd(g, p, c(0xC1A40BFEu)), q = MulAdd(g, q, c(0x426E5052u));
  p = MulAdd(g, p, c(0xC15B0533u)), q = MulAdd(g, q, c(0x42AC5090u));
  p = p * g, q = MulAdd(g, q, c(0x422443E6u));
  W<N> r = MulAdd(u, p * Divided(q), u);
  r = Sel(Over(c(0x39800000u), Without(u, sign)), u, r);
  r = (r ^ (over & sign)) + base_angle;
  r = r ^ (Over(Same<N>(simde_mm_setzero_ps()), t) & sign);
  r = Sel(Over(t, c(0x7E800000u)), c(0x3FC90FDBu), r);
  return Sel(Over(c(0xFE800000u), t), c(0xBFC90FDBu), r);
}
// sub_8213DD00: the angle of (x, y).
template <int N>
[[gnu::always_inline]] inline W<N> Angle(const W<N>& y, const W<N>& x) {
  const auto c = [](u32 bits) { return Same<N>(AllBits(bits)); };
  const W<N> zero = Same<N>(simde_mm_setzero_ps()), sign = c(0x80000000u), all = c(0xFFFFFFFFu), endless = c(0x7F800000u);
  const W<N> y_endless = SameBits(Without(y, sign), endless), x_endless = SameBits(Without(x, sign), endless), sy = y & sign;
  const W<N> flat = Sel(SameBits(x & sign, zero), sy, c(0x40490FDBu) | sy), up = c(0x3FC90FDBu) | sy;
  W<N> known = Sel(Equal(y, zero), flat, Sel(Equal(x, zero), up, all));
  known = Sel(y_endless, Sel(x_endless, c(0x4016CBE4u) | sy, up), known);
  known = Sel(x_endless, Sel(Without(Over(y, zero), y_endless), flat, known), known);
  return Sel(SameBits(known, all), ArcTangent(y * Divided(x)), known);
}
// sub_8213DFA8: the sine.
template <int N>
[[gnu::always_inline]] inline W<N> Sine(const W<N>& a) {
  const auto c = [](u32 bits) { return Same<N>(AllBits(bits)); };
  const W<N> x = Less(c(0x40C90FDBu), Nearest(a * c(0x3E22F983u)), a), x2 = x * x;
  W<N> power = x2 * x, sum = MulAdd(c(0xBE2AAAABu), power, x);
  static constexpr u32 kSeries[] = {0x3C088889u, 0xB9500D01u, 0x3638EF1Du, 0xB2D7322Bu, 0x2F309231u, 0xAB573F9Fu, 0x274A963Cu, 0xA317A4DAu, 0x1EB8DC78u, 0x9A3B0DA1u};
#pragma GCC unroll 10
  for (const u32 k : kSeries) {
    power = power * x2;
    sum = MulAdd(c(k), power, sum);
  }
  return sum;
}

// sub_8213DBD0 for the tracks in b.arcs from i on: a and b weighted along the arc between them.
template <int N>
[[gnu::always_inline]] inline void Arc(const Block& b, const u8* which) {
  const auto pick = [&](const float* from) {
    W<N> r;
    for (int k = 0; k < N; ++k) {
      const auto one = [&](int j) { return reinterpret_cast<const u8*>(from + which[4 * k + j]); };
      r.v[k] = simde_mm_castsi128_ps(Words(one(0), one(1), one(2), one(3)));
    }
    return r;
  };
  const W<N> x0 = pick(b.q[0]), y0 = pick(b.q[1]), z0 = pick(b.q[2]), w0 = pick(b.q[3]), x1 = pick(b.q[4]), y1 = pick(b.q[5]), z1 = pick(b.q[6]),
             w1 = pick(b.q[7]), s = pick(b.share);
  const W<N> one = Same<N>(All(1.0f)), half = Same<N>(All(0.5f)), zero = Same<N>(simde_mm_setzero_ps()), sign = Same<N>(AllBits(0x80000000u));
  const W<N> dot = (w0 * w1 + z0 * z1) + (y0 * y1 + x0 * x1);
  const W<N> flip = Over(zero, dot) & sign, cosine = dot ^ flip;
  const W<N> apart = Over(Same<N>(AllBits(0x3F7FFF00u)), cosine);  // 1 - 1/65536
  const W<N> square = Less(cosine, cosine, one), guess = InverseRoot(square);
  const W<N> error = Less(square * half, guess * guess, half);
  const W<N> sine = Sel(Equal(error, error) ^ Equal(guess, guess), square, square * MulAdd(guess, error, guess));
  const W<N> over_sine = Divided(sine), angle = Angle(sine, cosine);
  const W<N> before = one + (s ^ sign), after = zero + s;
  const W<N> f = Sel(apart, Sine(before * angle) * over_sine, before), g = Sel(apart, Sine(after * angle) * over_sine, after) ^ flip;
  const W<N> x = MulAdd(x1, g, x0 * f), y = MulAdd(y1, g, y0 * f), z = MulAdd(z1, g, z0 * f), w = MulAdd(w1, g, w0 * f);
  for (int k = 0; k < N; ++k)
    Write(b.to[which[4 * k]], b.to[which[4 * k + 1]], b.to[which[4 * k + 2]], b.to[which[4 * k + 3]], x.v[k], y.v[k], z.v[k], w.v[k]);
}
[[gnu::noinline]] inline void Arcs(Block& b) {
  const u32 n = b.narcs;
  AC1_ANIM_WAY(4, n);
  for (u32 k = 0; k < 7; ++k) b.arcs[n + k] = b.arcs[n - 1];  // (the same once more, to the same place)
  for (u32 i = 0; i < n;) {
    if (n - i > 4) {
      Arc<2>(b, b.arcs + i);
      i += 8;
    } else {
      Arc<1>(b, b.arcs + i);
      i += 4;
    }
  }
}

// sub_821DA8F0 and sub_821DA868 for the rotations from place i on: straight from one to the other, then made one long.
template <int N>
[[gnu::always_inline]] inline void Straight(Block& b, u32 i, u32 end) {
  const W<N> x0 = Load<N>(b.q[0] + i), y0 = Load<N>(b.q[1] + i), z0 = Load<N>(b.q[2] + i), w0 = Load<N>(b.q[3] + i), x1 = Load<N>(b.q[4] + i),
             y1 = Load<N>(b.q[5] + i), z1 = Load<N>(b.q[6] + i), w1 = Load<N>(b.q[7] + i);
  const W<N> times = Load<N>(reinterpret_cast<const float*>(b.times + i)), half = Same<N>(All(0.5f));
  const W<N> s = Share(b, times), alone = NoNext(times);
  const W<N> dot = (w0 * w1 + z0 * z1) + (y0 * y1 + x0 * x1);
  const W<N> x = MulAdd(x1 - x0, s, x0), y = MulAdd(y1 - y0, s, y0), z = MulAdd(z1 - z0, s, z0), w = MulAdd(w1 - w0, s, w0);
  const W<N> square = (w * w + z * z) + (y * y + x * x), guess = InverseRoot(square);
  const W<N> scale = MulAdd(guess, Less(square * half, guess * guess, half), guess);
  const W<N> rx = Sel(alone, x0, x * scale), ry = Sel(alone, y0, y * scale), rz = Sel(alone, z0, z * scale), rw = Sel(alone, w0, w * scale);
  u32 arcs = 0;
  for (int k = 0; k < N; ++k) {
    simde_mm_storeu_ps(b.share + i + 4 * k, s.v[k]);
    Write(b.to[i + 4 * k], b.to[i + 4 * k + 1], b.to[i + 4 * k + 2], b.to[i + 4 * k + 3], rx.v[k], ry.v[k], rz.v[k], rw.v[k]);
    const I under = simde_mm_cmpgt_epi32(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(b.limit + i + 4 * k)), simde_mm_castps_si128(dot.v[k]));
    const I mask = simde_mm_andnot_si128(simde_mm_castps_si128(alone.v[k]), under);
#if defined(__aarch64__)
    static constexpr uint16_t kBits[4] = {1, 2, 4, 8};
    arcs |= u32(vaddv_u16(vand_u16(vmovn_u32(simde__m128i_to_neon_u32(mask)), vld1_u16(kBits)))) << (4 * k);
#else
    arcs |= u32(simde_mm_movemask_ps(simde_mm_castsi128_ps(mask))) << (4 * k);
#endif
  }
  if (end - i < 8) arcs &= (1u << (end - i)) - 1;
  u32 n = b.narcs;
  for (; arcs; arcs &= arcs - 1) b.arcs[n++] = u8(i + __builtin_ctz(arcs));
  b.narcs = n;
}
[[gnu::noinline]] inline void Turns(uint8_t* base, Block& b) {
  u32 n = Take<kThree>(base, b, 0);
  n = Take<kSix>(base, b, n);
  n = Take<kFour>(base, b, n);
  n = Take<kTwo>(base, b, n);
  n = Take<kTwelve>(base, b, n);
  u8 nowhere[16];
  for (u32 k = 0; k < 8; ++k) b.to[n + k] = nowhere;
  b.narcs = 0;
  for (u32 i = 0; i < n;) {
    if (n - i > 4) {
      Straight<2>(b, i, n);
      i += 8;
    } else {
      Straight<1>(b, i, n);
      i += 4;
    }
  }
  if (b.narcs) Arcs(b);
}

// ---- places

template <int K, int N>
[[gnu::always_inline]] inline void Place(uint8_t* base, const Block& b, const Lane* l) {
  constexpr u32 step = K == kPlaceFour ? 4 : 6;
  const V unit = AllBits(0x3A83126Fu);  // a thousandth
  W<N> x0, y0, z0, x1, y1, z1, times;
  for (int k = 0; k < N; ++k) {
    const Lane* const m = l + 4 * k;
    const auto word = [&](int j) { return reinterpret_cast<const u8*>(&m[j].times); };
    times.v[k] = simde_mm_castsi128_ps(Words(word(0), word(1), word(2), word(3)));
    const auto next = [&](int j) { return m[j].times ? m[j].key + step : m[j].key; };
    const auto read = [&](const u8* p0, const u8* p1, const u8* p2, const u8* p3, V& x, V& y, V& z) {
      if constexpr (K == kPlaceFour) {  // 11, 11, 10 bits
        const I w = Turned(Words(p0, p1, p2, p3));
        x = Mul(Number(RightSigned<21>(w)), unit), y = Mul(Number(RightSigned<21>(Left<11>(w))), unit), z = Mul(Number(RightSigned<22>(Left<22>(w))), unit);
      } else {  // half words
        const I u = Turned(Words(p0 - 2, p1 - 2, p2 - 2, p3 - 2)), w = Turned(Words(p0 + 2, p1 + 2, p2 + 2, p3 + 2));
        x = Mul(Number(RightSigned<16>(Left<16>(u))), unit), y = Mul(Number(RightSigned<16>(w)), unit), z = Mul(Number(RightSigned<16>(Left<16>(w))), unit);
      }
    };
    read(m[0].key, m[1].key, m[2].key, m[3].key, x0.v[k], y0.v[k], z0.v[k]);
    read(next(0), next(1), next(2), next(3), x1.v[k], y1.v[k], z1.v[k]);
  }
  const W<N> s = Share(b, times), alone = NoNext(times);
  const W<N> x = Sel(alone, x0, x0 + (x1 - x0) * s), y = Sel(alone, y0, y0 + (y1 - y0) * s), z = Sel(alone, z0, z0 + (z1 - z0) * s);
  for (int k = 0; k < N; ++k) {
    const auto to = [&](int j) { return ::banjo::hot::Raw(base, l[4 * k + j].out); };
    Write(to(0), to(1), to(2), to(3), x.v[k], y.v[k], z.v[k], simde_mm_setzero_ps());
  }
}
template <int K>
[[gnu::noinline]] inline void Places(uint8_t* base, Block& b) {
  Lane* const lanes = b.lanes[K];
  const u32 n = b.n[K];
  for (u32 k = 0; k < 7; ++k) lanes[n + k] = lanes[n - 1];  // (the same once more, to the same place)
  for (u32 i = 0; i < n;) {
    if (n - i > 4) {
      Place<K, 2>(base, b, lanes + i);
      i += 8;
    } else {
      Place<K, 1>(base, b, lanes + i);
      i += 4;
    }
  }
}

// ---- the walk

// sub_821F42D0 (half words) and sub_821F4188 (bytes): the key before the time, from the one it was last (h), or by halves.
// t: where the times begin; keys: their number and one more.
template <bool Wide>
[[gnu::noinline]] inline u32 Search(uint8_t* base, u32 t, u32 keys, u32 frame, u32 h) {
  const u8* const times = ::banjo::hot::Raw(base, t);
  const auto at = [&](u32 i) { return Wide ? Half(times + 2 * i) : u32(times[i]); };
  if (keys == 1 || frame < at(0)) return 0;
  const u32 last = keys - 1;
  if (h != ~0u) {
    const u8* const before = ::banjo::hot::Raw(base, t + (Wide ? 2 * (h - 1) : h - 1));  // (whatever lies there)
    if (frame >= (Wide ? Half(before) : u32(*before))) {
      for (; h < keys; ++h)
        if (h != 0 && at(h - 1) > frame) return h - 1;
      return last;
    }
  }
  u32 first = 0;
  for (u32 n = last; n > 0;) {
    const u32 half = n / 2;
    if (frame < at(first + half)) {
      n = half;
    } else {
      first += half + 1;
      n -= half + 1;
    }
  }
  return first;
}

// A reader this native does not know, called as the game's loop does.
[[gnu::noinline, gnu::cold]] inline void Game(PPCContext& __restrict ctx, uint8_t* base, u32 data, u32 hint, u32 out, u32 time_bits, u32 frame) {
  const auto put = [&](u32 address, u32 v) {
    v = __builtin_bswap32(v);
    std::memcpy(::banjo::hot::Raw(base, address), &v, 4);
  };
  const u32 reader = Word(::banjo::hot::Raw(base, 0x82CB1AA0u + 4 * *::banjo::hot::Raw(base, data)));
  const uint64_t sp = ctx.r1.u64;
  ctx.r1.u64 = sp - 176;
  put(ctx.r1.u32, u32(sp));
  put(ctx.r1.u32 + 84, time_bits);
  put(ctx.r1.u32 + 80, frame);
  ctx.r3.u64 = reader;
  ctx.r4.u64 = data;
  ctx.r5.u64 = out;
  ctx.r6.u64 = Word(::banjo::hot::Raw(base, reader + 4));
  ctx.r7.u64 = ctx.r1.u32 + 84;
  ctx.r8.u64 = ctx.r1.u32 + 80;
  ctx.r9.u64 = hint;
  ctx.ctr.u64 = Word(::banjo::hot::Raw(base, reader + 8));
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  ctx.r1.u64 = sp;
}

[[gnu::noinline]] inline bool Walk(PPCContext& __restrict ctx, uint8_t* base) {
  const auto raw = [&](u32 address) { return ::banjo::hot::Raw(base, address); };
  const u8* const self = raw(ctx.r3.u32);
  const u8* const target = raw(ctx.r4.u32);
  if (Word(target + 88) != 0) return false;
  const u8* const lists = raw(Word(self + 60));
  const u32 mask = Word(self + 16) & ctx.r5.u32;
  u32 first = 0, count;
  if (mask == ~0u) {
    count = Word(lists + 4) >> 18;
  } else {
    const u32 bit = mask > 1 ? 31 - u32(__builtin_clz(mask)) : 0;
    if (Word(lists + 44) >> 18 <= bit) return true;
    const u8* const row = raw(Word(lists + 40) + 14 * bit);
    first = Half(row);
    count = Half(row + 2 + 2 * (Word(raw(Word(self + 4) + 96)) >> 17 & 7));
  }
  if (count == 0) return true;

  const u32 time_bits = Word(raw(Word(self + 20) + 4)), rate = Word(raw(0x82C32444u)), unit0 = Word(raw(0x82CBAD70u)), unit1 = Word(raw(0x82CBAD74u));
  if (!Plain(time_bits & 0x7FFFFFFFu) || !Plain(rate) || !Plain(unit0) || !Plain(unit1)) [[unlikely]] return false;
  const double moment = rex::ppc::FmaddsSingleKnown(std::bit_cast<float>(rate), std::bit_cast<float>(time_bits), 0.5);
  if (!(__builtin_fabs(moment) < 2147483648.0)) [[unlikely]] return false;
  const u32 frame = u32(int64_t(moment));

  const u32 skeleton = Word(self + 56), pose = Word(target + 96), hints = Word(self + 40), tracks = Word(raw(Word(self + 28) + 36));
  const u32 bones = Word(raw(skeleton + 84)), parts = Word(raw(skeleton + 4)), list = Word(lists) + 4 * first;
  using ::banjo::hand::detail::Straight;
  if (!Straight(pose, 0x10010) || !Straight(hints, 0x40000) || !Straight(tracks, 0x40000) || !Straight(bones, 0x20000) || !Straight(parts, 0xC0000) ||
      !Straight(list, 4 * count)) [[unlikely]] return false;

  ctx.fpscr.enableFlushMode();
  Block b;
  b.time = AllBits(time_bits);
  b.first = AllBits(unit0);
  b.second = AllBits(unit1);
  u8 kinds[64] = {};
  const u8 *entry = raw(list), *const end = entry + 4 * count;
  const u8 *const bone_of = raw(bones), *const part_of = raw(parts), *const track_at = raw(tracks);
  u32 behind = 0;  // the end of the last 16 bytes written
  while (entry != end) {
    u32 n = 0;
    do {
      const u32 both = Word(entry), index = both >> 16;
      const u32 out = pose + Half(part_of + 12 * Half(bone_of + 2 * (both & 0xFFFFu)) + 4);
      if ((out & ~15u) < behind && n != 0) [[unlikely]] break;
      behind = (out & ~15u) + 16;
      const u32 data = Word(track_at + 4 * index);
      b.data[n] = data;
      b.hint[n] = hints + 4 * index;
      b.out[n] = out;
      __builtin_prefetch(raw(data));
      __builtin_prefetch(raw(hints + 4 * index));
      __builtin_prefetch(raw(out), 1);
      entry += 4;
    } while (++n < kBlock && entry != end);
    AC1_ANIM_WAY(0, 1);
    AC1_ANIM_WAY(1, n < kBlock && entry != end);

    u32 known = 0;
    for (; known < n; ++known) {
      const u8* const p = raw(b.data[known]);
      const u32 type = p[0], keys = p[1];
      u32 kind = type < 64 ? kinds[type] : 0;
      if (kind == 0) [[unlikely]] {
        kind = KindOf(base, type);
        if (type < 64) kinds[type] = u8(kind);
      }
      const Form form = kForms[kind];
      if (form.what == kGame || keys == 0) [[unlikely]] break;
      const u32 h = Word(raw(b.hint[known])), head = (keys << form.wide) + (form.wide ^ 1u);
      const u8* const first_key = p + ((head + form.mask) & ~u32(form.mask));
      b.keys[known] = first_key;
      b.form[known] = form;
      __builtin_prefetch(p + (uint64_t(h) << form.wide));
      __builtin_prefetch(first_key + uint64_t(form.step) * h);
    }

    for (u32& k : b.n) k = 0;
    for (u32 i = 0; i < known; ++i) {
      const u32 h = Word(raw(b.hint[i])), data = b.data[i];  // (again: the same track may have come before)
      const Form form = b.form[i];
      const u8* const p = raw(data);
      const u32 last = p[1] - 1u;
      const auto about = [&](u32 k) {  // the time of key k's beginning and its end, 16 bits each
        if (form.wide) return Word(p + 2 * k);
        const u32 two = Half(p + 1 + k);
        return (two & 0xFF00u) << 8 | (two & 0xFFu);
      };
      u32 lo = h, pair = 0;
      bool still = false;
      if (h < last) [[likely]] {
        pair = about(h);
        const u32 begin = form.wide ? Half(p + 2) : u32(p[2]);
        still = (frame < (pair & 0xFFFFu)) & ((h == 0) | ((pair >> 16 <= frame) & (begin <= frame)));
      }
      if (!still) {
        AC1_ANIM_WAY(2, 1);
        lo = form.wide ? Search<true>(base, data + 2, last + 1, frame, h) : Search<false>(base, data + 2, last + 1, frame, h);
        if (lo != h) {
          const u32 v = __builtin_bswap32(lo);
          std::memcpy(raw(b.hint[i]), &v, 4);
          ::banjo::hot::Card(base, b.hint[i], 4);
        }
        pair = lo == last ? 0 : about(lo);
        AC1_ANIM_WAY(3, lo == last);
      }
      const u8* const key = b.keys[i] + form.step * lo;
      if (form.what == kByte) [[unlikely]] {
        *raw(b.out[i]) = *key;
        continue;
      }
      if (lo == 0) pair &= 0xFFFFu;
      b.lanes[form.what][b.n[form.what]++] = {key, pair, b.out[i] & ~15u};
    }
    if (b.n[kPlaceFour]) Places<kPlaceFour>(base, b);
    if (b.n[kPlaceSix]) [[unlikely]] Places<kPlaceSix>(base, b);
    if (b.n[kThree] | b.n[kFour] | b.n[kSix] | b.n[kTwo] | b.n[kTwelve]) Turns(base, b);
    if (known) {
      const u32 from = b.out[0] & ~15u;
      ::banjo::hot::Card(base, from, (b.out[known - 1] & ~15u) + 16 - from);
    }
    if (known != n) [[unlikely]] {
      AC1_ANIM_WAY(5, 1);
      Game(ctx, base, b.data[known], b.hint[known], b.out[known], time_bits, frame);
      ctx.fpscr.enableFlushMode();
      entry -= 4 * (n - known - 1);
      behind = 0;
    }
  }
  return true;
}

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kAnim)) [[unlikely]] return false;
  return Walk(ctx, base);
}

}  // namespace n_8238D778
#undef AC1_ANIM_WAY
