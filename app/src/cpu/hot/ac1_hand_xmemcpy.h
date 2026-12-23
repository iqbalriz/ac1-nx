// ac1-nx (2026-12-23): XMemCpy, the XDK's block copy (sub_82130C60: the same 198 words as Project Gotham Racing 4's
// sub_826A4B88, whose native this is, natives/pgr4/pgr4_hand_audio2.h, without the frame's words: dead at the return, so
// `inexact` in hand.txt). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
// r3 = destination, r4 = source, r5 = bytes; r3 returned. The original copies forward (words, stvlx / stvrx heads and
// tails, 16-byte chunks, 128-byte blocks behind dcbzl inside the destination): one copy of the bytes and one card pass.
// Declined: nothing to copy, overlapping ranges, ranges that wrap or cross the physical view or touch the frame, and a
// byte loop whose step word (0x82BCAD84) is not 1.
namespace n_82130C60 {

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kXMemCpy)) [[unlikely]] return false;
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32, frame = ctx.r1.u32 - 512u;
  if (!n || !detail::Straight(dst, n) || !detail::Straight(src, n) || ac1rv::Overlap(dst, n, src, n) ||
      ac1rv::Overlap(dst, n, frame, 512) || ac1rv::Overlap(src, n, frame, 512)) [[unlikely]]
    return false;
  if (n < 16 && ac1rv::GetW(base, 0x82BCAD84u) != 1u) [[unlikely]] return false;
  std::memcpy(::banjo::hot::Raw(base, dst), ::banjo::hot::Raw(base, src), n);
  ::banjo::hot::Card(base, dst, n);
  return true;
}

}  // namespace n_82130C60
