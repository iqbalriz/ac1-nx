// ac1-nx (2026-12-26): the state reset at the start of a drawing job, sub_821334D0 (r3 = the state block, +4 the device): some 300
// calls of the device's setters (25 render states, ten sampler states for each of 20 samplers, 20 textures, both shaders) and all
// shader constants of the block. Nearly all the states are set to what they are already. Included inside `namespace banjo::hand` at
// the end of banjo_hand_natives.h, behind ac1_hand_sampler.h; no #include lines.
//
// Here a few passes over the device (samplers::Reset in d3d/ac1_sampler_native.cpp). The same bytes, tags and marks at the end, the
// number mode as the game leaves it, and r4 and r8, all that a caller may read (tools/reg_liveness.py). Not written: the frame (dead at
// the return), so `inexact` in hand.txt. Checked: tools/tests/ac1_sampler_native. Declined before anything is written: the game's
// own renderer, blocks that are not aligned to 16 bytes or lie in one another.
namespace n_821334D0 {
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frame is not written
  if (!On(kReset)) [[unlikely]] return false;
  const uint32_t state = ctx.r3.u32, device = samplers::Word(base, state + 4);
  if (!samplers::Blocks(state, device) || !samplers::Ours()) [[unlikely]] return false;
  ctx.fpscr.disableFlushMode();
  samplers::Reset(device, state);
  ::banjo::hot::Card(base, device, 0x2E68);  // (as far as the game's inlined code stores; the setters mark no cards)
  ctx.r4.u64 = 0;
  ctx.r8.u64 = *::banjo::hot::Raw(base, state + 8195);  // (the last byte it reads)
  return true;
}
}  // namespace n_821334D0
