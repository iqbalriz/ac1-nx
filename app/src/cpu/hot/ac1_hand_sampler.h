// ac1-nx (2026-12-26): the two loops that give each texture of a drawing its six default sampler states, sub_82137188 (the samplers
// that the state block notes as changed) and sub_827E05D8 (those that a material uses, and one pixel constant behind them).
// Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
// The state block: +4 the device, +8336 the changed samplers (bit 0 to 15), +8376 and +8380 the filters for MagFilter and MinFilter.
// The game goes through a table of its own, six pairs of a setter's place in the device's table and a value, and calls each setter
// through its pointer: 3,757 calls a frame in the town, nearly all of them for what is set already. Here the table and the six pointers
// are looked at first, and the renderer works out a sampler's words once (samplers::SetDefaults in d3d/ac1_sampler_native.cpp).
//
// The same bytes, tags and marks at the end, and r3, r4, r5, r10 as the loop leaves them; with the pixel constant r3 and r4 alone (r3 and r4
// are all that a caller may read, tools/reg_liveness.py). Not written: the frames (dead at the return), so `inexact` in hand.txt.
// Checked: tools/tests/ac1_sampler_native. Declined before anything is written: another table or setter, the game's own renderer,
// blocks that are not aligned to 16 bytes or lie in one another.
namespace samplers {

// The renderer's side: d3d/ac1_sampler_native.cpp.
bool Ours();
void SetDefaults(uint32_t device, uint32_t marked, uint32_t mag, uint32_t min);
void Reset(uint32_t device, uint32_t state);  // ac1_hand_reset.h's

constexpr uint32_t kState = 8396, kDevice = 0x3194;  // how much of the two blocks is used

[[gnu::always_inline]] inline uint32_t Word(uint8_t* base, uint32_t address) {
  uint32_t v;
  std::memcpy(&v, ::banjo::hot::Raw(base, address), 4);
  return __builtin_bswap32(v);
}
[[gnu::always_inline]] inline bool Apart(uint32_t a, uint32_t a_bytes, uint32_t b, uint32_t b_bytes) {
  return b - a >= a_bytes && a - b >= b_bytes;
}
[[gnu::always_inline]] inline bool Blocks(uint32_t state, uint32_t device) {
  return device && !((state | device) & 15u) && detail::Straight(state, kState) && detail::Straight(device, kDevice) &&
         Apart(state, kState, device, kDevice);
}
// The game's table and the device's setters as SetDefaults takes them.
[[gnu::always_inline]] inline bool Usual(uint8_t* base, uint32_t state, uint32_t device) {
  if (!Blocks(state, device)) return false;
  const uint8_t* const table = ::banjo::hot::Raw(base, 0x82BFBD0C);
  const uint8_t* const setters = ::banjo::hot::Raw(base, device + 0x1D4);  // AddressU, V, W, BorderColor, MagFilter, MinFilter, MipFilter
  const auto differs = [](const uint8_t* pair, uint32_t first, uint32_t second) {
    uint64_t v;
    std::memcpy(&v, pair, 8);
    return v ^ __builtin_bswap64(uint64_t(first) << 32 | second);
  };
  const uint64_t wrong = differs(table, 0, 0) | differs(table + 8, 4, 0) | differs(table + 16, 8, 0) |        // AddressU, V, W
                         differs(table + 24, 20, 1) | differs(table + 32, 16, 1) | differs(table + 40, 24, 1) |  // Min-, Mag-, MipFilter
                         differs(setters, 0x82137268, 0x821372A0) | differs(setters + 4, 0x821372A0, 0x821372D8) |
                         differs(setters + 16, 0x82134BE8, 0x82134CA8) | differs(setters + 20, 0x82134CA8, 0x82137310);
  return !wrong && Ours();
}
// The loop itself, for the samplers of `marked` (not 0), with the note of the changed ones as it will be.
[[gnu::always_inline]] inline void Loop(PPCContext& __restrict ctx, uint8_t* base, uint32_t state, uint32_t device, uint32_t marked,
                                        uint32_t noted) {
  SetDefaults(device, marked, Word(base, state + 8376), Word(base, state + 8380));
  ctx.r3.u64 = device;
  ctx.r4.u64 = 31 - __builtin_clz(marked);
  ctx.r5.u64 = 1;
  ctx.r10.u64 = noted;
}
[[gnu::always_inline]] inline void Note(uint8_t* base, uint32_t state, uint32_t noted) {
  noted = __builtin_bswap32(noted);
  std::memcpy(::banjo::hot::Raw(base, state + 8336), &noted, 4);
  ::banjo::hot::Card(base, state + 8336, 4);
}

}  // namespace samplers

namespace n_82137188 {  // r3 = the state block
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frame is not written
  if (!On(kSampler)) [[unlikely]] return false;
  const uint32_t state = ctx.r3.u32, marked = samplers::Word(base, state + 8336) & 0xFFFFu;
  if (marked) {
    const uint32_t device = samplers::Word(base, state + 4);
    if (!samplers::Usual(base, state, device)) [[unlikely]] return false;
    samplers::Loop(ctx, base, state, device, marked, marked);
  }
  samplers::Note(base, state, marked);  // (the bits past 15 go)
  return true;
}
}  // namespace n_82137188

namespace n_827E05D8 {  // r3 = the material: +8 its samplers in the upper half, bit 15 for the constant; r4 = the state block; r5: the constant's at +48
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kSampler)) [[unlikely]] return false;
  const uint32_t material = ctx.r3.u32, state = ctx.r4.u32, used = samplers::Word(base, material + 8), marked = used >> 16;
  const bool constant = (used & 0x8000u) != 0;
  if (!marked && !constant) return true;
  const uint32_t device = samplers::Word(base, state + 4);
  if (marked && !samplers::Usual(base, state, device)) [[unlikely]] return false;
  if (constant) {
    // The game writes the samplers first and reads the constant after them: the same while it lies in neither block.
    const uint32_t value = (ctx.r5.u32 + 48u) & ~15u;
    if (!On(kConstants) || !samplers::Blocks(state, device) || !samplers::Apart(value, 16, state, samplers::kState) ||
        !samplers::Apart(value, 16, device, samplers::kDevice) || !samplers::Apart(material + 8, 4, state, samplers::kState) ||
        !samplers::Apart(material + 8, 4, device, samplers::kDevice)) [[unlikely]]
      return false;
    const PPCRegister r3 = ctx.r3, r4 = ctx.r4, r5 = ctx.r5, r6 = ctx.r6;
    ctx.r3.u64 = state;
    ctx.r4.u64 = 16;
    ctx.r5.u64 = value;
    ctx.r6.u64 = 1;
    if (!constants::Upload<4112, 6016, 8, 224, false>(ctx, base)) [[unlikely]] {
      ctx.r3 = r3, ctx.r4 = r4, ctx.r5 = r5, ctx.r6 = r6;
      return false;
    }
  }
  if (marked) {
    const PPCRegister r3 = ctx.r3, r4 = ctx.r4;
    const uint32_t noted = samplers::Word(base, state + 8336) | marked;
    samplers::Loop(ctx, base, state, device, marked, noted);
    samplers::Note(base, state, noted);
    if (constant) ctx.r3 = r3, ctx.r4 = r4;  // (what the constant's writer leaves)
  }
  return true;
}
}  // namespace n_827E05D8
