// ac1-nx (2026-12-25): a drawing's shader constants, sub_821368B0 (vertex) and sub_82136770 (pixel) with what they call (the
// device's writers sub_82135618 and sub_821357B8). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h;
// no #include lines.
//
// r3 = the state block: +4 the device, a copy of every register from +16 (vertex) or +4112 (pixel) on; r4 = the first register,
// r5 = the values, r6 = how many. What the copy has already is left out; every stretch that differs goes into the copy and into
// the device (+1920 vertex, +6016 pixel), and its groups of four into the device's 64-bit word at +0 or +8 of what has changed.
//
// The game compares, writes the copy and then calls the writer, which reads the stretch again with unaligned loads. Here one pass:
// two loads, one comparison, two stores. The same bytes at the end; r3 and r4 as the writer leaves them, all that a caller reads.
// Not written: the frames (dead at the return), so `inexact` in hand.txt. Checked: tools/tests/ac1_constants_native.
// Declined before anything is written: blocks that are not aligned to 16 bytes or lie in one another.
namespace constants {

template <uint32_t kCopy, uint32_t kDevice, uint32_t kWord, uint32_t kEnd, bool kFirstChecked>
[[gnu::always_inline]] inline bool Upload(PPCContext& __restrict ctx, uint8_t* base) {
  using u8 = uint8_t;
  using u32 = uint32_t;
  using u64 = uint64_t;
  constexpr u32 kSelfBytes = kCopy + 16 * kEnd, kDeviceBytes = kDevice + 16 * kEnd;
  const u32 self = ctx.r3.u32, start = ctx.r4.u32, data = ctx.r5.u32, count = ctx.r6.u32;
  if ((kFirstChecked && start >= kEnd) || start + count > kEnd || !count) return true;  // as the game: nothing
  if (((self | data) & 15u) || start > kEnd || count > kEnd || !detail::Straight(self, kSelfBytes) ||
      !detail::Straight(data, 16 * count)) [[unlikely]]
    return false;
  u8* const copy = ::banjo::hot::Raw(base, self) + kCopy + 16 * start;
  const u8* const from = ::banjo::hot::Raw(base, data);
  struct Pair {
    u64 a, b;
  };
  const auto load = [](const u8* p) {
    Pair v;
    std::memcpy(&v, p, 16);
    return v;
  };
  const auto same = [](Pair x, Pair y) { return ((x.a ^ y.a) | (x.b ^ y.b)) == 0; };
  u32 at = 0;
  Pair v;
  while (same(v = load(from + 16 * at), load(copy + 16 * at)))
    if (++at == count) return true;

  u32 device;
  std::memcpy(&device, ::banjo::hot::Raw(base, self + 4), 4);
  device = __builtin_bswap32(device);
  const auto apart = [](u32 a, u32 a_bytes, u32 b, u32 b_bytes) { return b - a >= a_bytes && a - b >= b_bytes; };
  if ((device & 15u) || !detail::Straight(device, kDeviceBytes) || !apart(self, kSelfBytes, device, kDeviceBytes) ||
      !apart(data, 16 * count, device, kDeviceBytes) || !apart(data, 16 * count, self, kSelfBytes)) [[unlikely]]
    return false;
  u8* const out = ::banjo::hot::Raw(base, device) + kDevice + 16 * start;
  const u32 first = at;
  u32 end;
  u64 changed = 0;
  do {
    const u32 begin = at;
    do {
      std::memcpy(copy + 16 * at, &v, 16);
      std::memcpy(out + 16 * at, &v, 16);
    } while (++at < count && !same(v = load(from + 16 * at), load(copy + 16 * at)));
    end = at;
    const u32 low = (start + begin) >> 2, high = (start + end - 1) >> 2;
    changed |= u64(int64_t(u64(1) << 63) >> (high - low)) >> low;
    while (at < count && same(v = load(from + 16 * at), load(copy + 16 * at))) ++at;
  } while (at < count);
  u8* const word = ::banjo::hot::Raw(base, device) + kWord;
  u64 w;
  std::memcpy(&w, word, 8);
  w |= __builtin_bswap64(changed);
  std::memcpy(word, &w, 8);
  ::banjo::hot::Card(base, self + kCopy + 16 * (start + first), 16 * (end - first));
  ::banjo::hot::Card(base, device + kDevice + 16 * (start + first), 16 * (end - first));
  ::banjo::hot::Card(base, device + kWord, 8);
  ctx.r3.u64 = device;
  ctx.r4.u64 = 16;
  return true;
}

template <class S, uint32_t kCopy, uint32_t kDevice, uint32_t kWord, uint32_t kEnd, bool kFirstChecked>
[[gnu::always_inline]] inline bool Try(PPCContext& __restrict ctx, uint8_t* base) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kConstants)) [[unlikely]] return false;
  return Upload<kCopy, kDevice, kWord, kEnd, kFirstChecked>(ctx, base);
}

}  // namespace constants

namespace n_821368B0 {  // vertex: 256 registers
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  return constants::Try<S, 16, 1920, 0, 256, true>(ctx, base);
}
}  // namespace n_821368B0

namespace n_82136770 {  // pixel: 224 registers
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  return constants::Try<S, 4112, 6016, 8, 224, false>(ctx, base);
}
}  // namespace n_82136770
