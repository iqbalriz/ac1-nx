// ac1-nx (2026-12-23): XAudio's sample-rate converter, 16-bit mono in, 256 or so floats out, linear interpolation with a
// gain ramp (sub_828CF3E0). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
// r3 = the source (big-endian int16), r5 = the output (floats, stvx128: rounded down to 16), r6 = samples (signed, done in
// blocks of 8, at least one), r7 = the state:
//   +0 the buffer's start, +4 its frames, +8 frames consumed (out), +13 channels, +20 the output's start, +24 its size,
//   +28 samples written (out), +36 gain now, +40 gain wanted, +44 step, +48 position (0..1).
// Position and step are 32.32 fixed point. Block of 8: each sample's pair (cur, next) at source + 2 * int(position), then
// out = (next - cur) * (frac * gain) + cur * gain, frac in 31 bits; the gains and fractions step by 8 samples.
// The generated code gathers each of the 16 halfwords with an lvlx (a load, a table load and two shuffles); here each pair
// is one 4-byte load. The same operations on the same values otherwise (REX_VMADDFP, REX_VCFSX_N, the flush modes).
// Not written: the frame (r1 - 160 up, dead at the return), so `inexact` in hand.txt; the callers read no register it leaves.
// Checked: tools/tests/ac1_audio_natives. Declined: an odd source, an output that is not one stretch or that
// overlaps the state.
namespace n_828CF3E0 {

inline bool Run(PPCContext& __restrict ctx, uint8_t* base) {
  using u8 = uint8_t;
  using u32 = uint32_t;
  const u32 st = ctx.r7.u32, dst = ctx.r5.u32, dst0 = dst & ~15u;
  const int32_t count = ctx.r6.s32;
  u32 src = ctx.r3.u32;
  const u32 blocks = count <= 8 ? 1u : (u32(count) + 7u) >> 3;
  if ((src & 1u) || blocks > 4096u || !detail::Straight(st, 52) || !detail::Straight(dst0, 32 * blocks) ||
      (uint64_t(dst0) < uint64_t(st) + 52 && uint64_t(st) < uint64_t(dst0) + 32 * blocks)) [[unlikely]]
    return false;
  u8* const s = ::banjo::hot::Raw(base, st);
  const auto word = [](const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return __builtin_bswap32(v);
  };
  const auto put = [](u8* p, u32 v) {
    v = __builtin_bswap32(v);
    std::memcpy(p, &v, 4);
  };
  const auto real = [&](const u8* p) { return std::bit_cast<float>(word(p)); };

  ctx.fpscr.disableFlushMode();
  const float g0 = std::bit_cast<float>(rex::ppc::QuietSingleBits(word(s + 36))), g1 = real(s + 40);
  const uint64_t pos0 = uint64_t(rex::ppc::fctidz(double(real(s + 48)) * 4294967296.0));
  const uint64_t step = uint64_t(rex::ppc::fctidz(double(real(s + 44)) * 4294967296.0));
  const float inc = float(REX_FDIVS(REX_FSUBS(double(g1), double(g0)), double(float(double(int64_t(count))))));
  const float inc8 = float(REX_FMULS_KNOWN(double(inc), 8.0));
  put(s + 36, rex::ppc::QuietSingleBits(word(s + 40)));
  ctx.fpscr.enableFlushModeUnconditional();

  const simde__m128 incv = simde_mm_set1_ps(inc), inc8v = simde_mm_set1_ps(inc8), g0v = simde_mm_set1_ps(g0);
  simde__m128 ga = REX_VMADDFP(incv, simde_mm_setr_ps(0.0f, 1.0f, 2.0f, 3.0f), g0v);
  simde__m128 gb = REX_VMADDFP(incv, simde_mm_setr_ps(4.0f, 5.0f, 6.0f, 7.0f), g0v);
  const u32 p0 = u32(pos0), st32 = u32(step);
  const auto ramp = [&](u32 k) {
    return simde_mm_setr_epi32(int(p0 + k * st32), int(p0 + (k + 1) * st32), int(p0 + (k + 2) * st32),
                               int(p0 + (k + 3) * st32));
  };
  simde__m128i fa = ramp(0), fb = ramp(4);
  const simde__m128i f8 = simde_mm_set1_epi32(int(8u * st32));
  uint64_t pos = pos0;
  u8* d = ::banjo::hot::Raw(base, dst0);
  ::banjo::hot::Card(base, dst0, 32 * blocks);

  // cur and next of a pair as signed words: bytes (a hi, a lo, b hi, b lo) -> a | b << 16 in host order.
  const auto swap16 = [](simde__m128i v) {
#if defined(__aarch64__)
    return simde__m128i_from_neon_u8(vrev16q_u8(simde__m128i_to_neon_u8(v)));
#else
    return simde_mm_or_si128(simde_mm_slli_epi16(v, 8), simde_mm_srli_epi16(v, 8));
#endif
  };
  const auto store = [](u8* at, simde__m128 v) {
#if defined(__aarch64__)
    vst1q_u8(at, vrev32q_u8(simde__m128i_to_neon_u8(simde_mm_castps_si128(v))));
#else
    alignas(16) u32 w[4];
    simde_mm_store_si128((simde__m128i*)w, simde_mm_castps_si128(v));
    for (u32& x : w) x = __builtin_bswap32(x);
    std::memcpy(at, w, 16);
#endif
  };
  const auto mix = [](simde__m128i pairs, simde__m128i frac, simde__m128 gain) {
    const simde__m128 cur = REX_VCFSX_N(simde_mm_srai_epi32(simde_mm_slli_epi32(pairs, 16), 16), 15);
    const simde__m128 next = REX_VCFSX_N(simde_mm_srai_epi32(pairs, 16), 15);
    const simde__m128 fr = REX_VCFUX_N(simde_mm_srli_epi32(frac, 1), 31);
    const simde__m128 cg = simde_mm_mul_ps(cur, gain);
    const simde__m128 diff = simde_mm_sub_ps(next, cur);
    return REX_VMADDFP(diff, simde_mm_mul_ps(fr, gain), cg);
  };
  for (u32 b = 0; b < blocks; ++b, d += 32) {
    alignas(16) u32 q[8];
    for (u32 k = 0; k < 8; ++k) {
      std::memcpy(&q[k], ::banjo::hot::Raw(base, src + (u32(pos >> 32) << 1)), 4);
      pos += step;
    }
    src += u32(pos >> 32) << 1;
    pos &= 0xFFFFFFFFu;
#if defined(__aarch64__)
    const simde__m128i qa = simde__m128i_from_neon_u32(vld1q_u32(q)), qb = simde__m128i_from_neon_u32(vld1q_u32(q + 4));
#else
    const simde__m128i qa = simde_mm_load_si128((simde__m128i*)q), qb = simde_mm_load_si128((simde__m128i*)(q + 4));
#endif
    store(d, mix(swap16(qa), fa, ga));
    store(d + 16, mix(swap16(qb), fb, gb));
    ga = simde_mm_add_ps(ga, inc8v);
    gb = simde_mm_add_ps(gb, inc8v);
    fa = simde_mm_add_epi32(fa, f8);
    fb = simde_mm_add_epi32(fb, f8);
  }
  const u32 end = dst + 32 * blocks;
  const u32 used = rex::ppc::divwu(src - word(s), u32(s[13]) << 1), frames = word(s + 4);
  put(s + 8, used < frames ? used : frames);
  const u32 made = (end - word(s + 20)) >> 2, room = word(s + 24);
  put(s + 28, made < room ? made : room);
  ::banjo::hot::Card(base, st, 52);
  ctx.fpscr.disableFlushMode();
  put(s + 48, std::bit_cast<u32>(float(double(pos) * 2.3283064365386962890625e-10)));
  return true;
}

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frame is not written
  if (!On(kResample)) [[unlikely]] return false;
  return Run(ctx, base);
}

}  // namespace n_828CF3E0
