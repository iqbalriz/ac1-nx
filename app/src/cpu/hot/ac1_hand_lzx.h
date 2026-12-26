// ac1-nx (2026-12-26): the two inner loops of XMemDecompress's LZX, the game's unpacking of everything it loads: sub_829D85E0 (a
// verbatim block) and sub_829D8D50 (a block with aligned offsets), both from the window's place 257 on (the bytes before go through
// the game's own code, which writes them twice). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no
// #include lines.
//
// What the state holds and in which order it is used was compared with gtav-nx's native of the same XDK function there
// (sub_837A0D88, app/src/gtav/gtav_native_rewrites.cpp, github.com/LoLrD/gtav-nx, GPL-3.0); its way of copying a match is the one here.
// The rest is written anew: 64 bits of the stream at a time instead of 16, a refill for up to three literals, both kinds of block.
//
// r3 = the state, r4 = the place in the window, r5 = bytes to unpack; r3 returned: how far the last match reached over the end, or -1
// where the input is used up. The state: +0 the window, +8 its mask, +12 the last three offsets, +24 the main tree's table (10 bits),
// +2072 the length tree's (8 bits), +2584 and +3256 their code lengths, +3508 and +3636 the aligned tree's, +3644 and +9020 the
// trees behind the tables, +11012 the input and +11016 its end, +11952 the next 32 bits, +11956 how many of them count, less 16,
// +11960 the place in the window, +12004 an offset slot's bits and +12056 its first offset.
// The stream: 16-bit words, the lower byte first, the highest bit of a word first.
// Not written: the frame and the volatile registers (dead at the return), so `inexact` in hand.txt.
// Checked: tools/tests/ac1_lzx_native, on the game's own archives and on damaged ones.
namespace lzx {

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;

[[gnu::always_inline]] inline u32 Word(const u8* p) {
  u32 w;
  std::memcpy(&w, p, 4);
  return __builtin_bswap32(w);
}
[[gnu::always_inline]] inline void Put(u8* p, u32 w) {
  w = __builtin_bswap32(w);
  std::memcpy(p, &w, 4);
}
[[gnu::always_inline]] inline int32_t Entry(const u8* p, u64 index) {
  uint16_t h;
  std::memcpy(&h, p + 2 * index, 2);
  return int16_t(__builtin_bswap16(h));
}
// The next four words of the stream, the first one highest.
[[gnu::always_inline]] inline u64 Next64(const u8* p) {
  u64 v;
  std::memcpy(&v, p, 8);
#if defined(__aarch64__)
  asm("rev %0, %0\n\trev16 %0, %0" : "+r"(v));
  return v;
#else
  v = __builtin_bswap64(v);
  return (v & 0x00FF00FF00FF00FFull) << 8 | (v >> 8 & 0x00FF00FF00FF00FFull);
#endif
}
template <u32 N>
[[gnu::always_inline]] inline void Two(u8* dst, const u8* src, u32 len) {  // N to 2 N bytes, both read before either is written
  u8 a[N], b[N];
  std::memcpy(a, src, N), std::memcpy(b, src + len - N, N);
  std::memcpy(dst, a, N), std::memcpy(dst + len - N, b, N);
}
[[gnu::always_inline]] inline void Move16(u8* dst, const u8* src) {
#if defined(__aarch64__)
  vst1q_u8(dst, vld1q_u8(src));
#else
  u8 v[16];
  std::memcpy(v, src, 16), std::memcpy(dst, v, 16);
#endif
}
// A match of 2 to 257 bytes. The game: 16 at a time where the two places are 16 bytes or the match's length apart, else a byte after
// the other; exactly `len` bytes are changed.
[[gnu::always_inline]] inline void Match(u8* w, u32 pos, u32 src, u32 len) {
  u8* d = w + pos;
  const u8* s = w + src;
  const u32 apart = pos - src;
  if (src < pos && (apart >= 16 || apart >= len)) [[likely]] {
    if (len >= 16) {
      const u32 last = len - 16;
      for (u32 i = 0; i < last; i += 16) Move16(d + i, s + i);
      Move16(d + last, s + last);  // the bytes it writes again are the same ones
    } else if (len >= 8) {
      Two<8>(d, s, len);
    } else if (len >= 4) {
      Two<4>(d, s, len);
    } else {
      Two<2>(d, s, len);
    }
    return;
  }
  if (apart >= len) {  // the source lies ahead, in what the window held before
    std::memmove(d, s, len);
    return;
  }
  u32 i = 0;
  if (apart) {
    // A pattern shorter than the match: from a multiple of its length that is 8 or more on, eight bytes at a time.
    static constexpr u8 kReach[16] = {0, 8, 8, 9, 8, 10, 12, 14, 8, 9, 10, 11, 12, 13, 14, 15};
    const u32 reach = kReach[apart];
    for (const u32 first = std::min(len, reach - apart); i < first; ++i) d[i] = s[i];
    for (; i + 8 <= len; i += 8) {
      u64 v;
      std::memcpy(&v, d + i - reach, 8), std::memcpy(d + i, &v, 8);
    }
  }
  for (; i < len; ++i) d[i] = s[i];
}

// A code is 16 bits at most. The game does not ask whether a tree could be built, though: in one from a damaged piece the way can go
// on, and there the game's code sees the 17 to 32 bits it holds at that moment and zeros behind them.
[[gnu::noinline, gnu::cold]] inline int32_t Deep(const u8* tree, int32_t e, u64 bits, u32 count) {
  bits &= ~0ull << (64 - (17 + ((count - 17) & 15)));
  for (u32 at = 46; e < 0; at -= at != 0) e = Entry(tree, u32(-2 * e) + u32(bits >> at & 1));
  return e;
}
// The code at the top of `bits` (`count` of them are there): a table for its first `First` bits, a tree behind it.
template <u32 First>
[[gnu::always_inline]] inline int32_t Code(const u8* table, const u8* tree, u64 bits, u32 count) {
  int32_t e = Entry(table, bits >> (64 - First));
  for (u32 at = 63 - First; e < 0; --at) {
    if (at == 46) [[unlikely]] return Deep(tree, e, bits, count);
    e = Entry(tree, u32(-2 * e) + u32(bits >> at & 1));
  }
  return e;
}

template <bool Aligned, class Drop, class Bits>
[[gnu::always_inline]] inline u32 Offset(const u8* s, u32 slot, u32 (&last)[3], const Drop& drop, const Bits& bits) {
  u32 offset;
  if (slot > 2) {
    const u32 n = s[12004 + slot];
    offset = Word(s + 12056 + 4 * slot);
    if (Aligned && n >= 3) {
      if (n > 3) {
        offset += u32(bits() >> (64 - (n - 3))) << 3;
        drop(n - 3);
      }
      const u32 low = u32(int32_t(int8_t(s[3508 + (bits() >> 57)])));
      drop(s[3636 + low]);
      offset += low;
    } else if (n) {
      offset += u32(bits() >> (64 - n));
      drop(n);
    }
    last[2] = last[1];
    last[1] = last[0];
  } else {
    offset = last[slot];
    last[slot] = last[0];
  }
  last[0] = offset;
  return offset;
}

constexpr u32 kState = 12304;

template <bool Aligned>
[[gnu::always_inline]] inline bool Block(PPCContext& __restrict ctx, uint8_t* base) {
  const u32 state = ctx.r3.u32, from = ctx.r4.u32, bytes = ctx.r5.u32;
  if (!detail::Straight(state, kState)) [[unlikely]] return false;
  u8* const s = ::banjo::hot::Raw(base, state);
  const u32 window = Word(s), mask = Word(s + 8), in_at = Word(s + 11012), in_end = Word(s + 11016);
  const u32 in_size = in_end - in_at, room = mask + 1 + 260;  // a match may reach 257 bytes over the window's end
  // A window as the game makes it, input, state and window apart, and a place in it. Anything else is the game's.
  if (mask > 0x1FFFFFu || (mask & (mask + 1)) || from > mask || bytes > mask + 1 - from || in_size - 1u > 0x1FFFFFu ||
      !detail::Straight(window, room) || !detail::Straight(in_at, in_size + 4) || ac1rv::Overlap(window, room, state, kState) ||
      ac1rv::Overlap(window, room, in_at, in_size + 4) || ac1rv::Overlap(state, kState, in_at, in_size + 4)) [[unlikely]]
    return false;
  // Every code length is 16 at most, except in a damaged piece (the game does not look): then its own code goes through it.
  simde__m128i longest = simde_mm_setzero_si128();
  for (u32 at = 2584; at < 3508; at += 16)  // the main and the length tree's; from 3505 on nothing is kept
    longest = simde_mm_max_epu8(longest, simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(s + std::min(at, 3505u - 16u))));
  if (simde_mm_movemask_epi8(simde_mm_cmpeq_epi8(simde_mm_max_epu8(longest, simde_mm_set1_epi8(16)), simde_mm_set1_epi8(16))) != 0xFFFF) [[unlikely]]
    return false;
  const int32_t held = int8_t(s[11956]);
  if (held < 1 || held > 16) [[unlikely]] return false;
  if (!bytes) [[unlikely]] {
    Put(s + 11960, from & mask);
    ::banjo::hot::Card(base, state + 11960, 4);
    ctx.r3.u64 = 0;
    return true;
  }
  u8* const w = ::banjo::hot::Raw(base, window);
  const u8* const in0 = ::banjo::hot::Raw(base, in_at);
  const u8* const stop = in0 + in_size;
  const u8* in = in0;
  u32 last[3] = {Word(s + 12), Word(s + 16), Word(s + 20)};
  u32 pos = from;
  const u32 end = from + bytes;
  u64 bits = u64(Word(s + 11952)) << 32;  // the stream from here on, from the top
  u32 count = u32(held) + 16;             // how many of them are there (more may be set: they are the right ones)
  const auto Bits = [&] { return bits; };
  bool failed = false;

  const auto Main = [&] { return Code<10>(s + 24, s + 3644, bits, count); };
  const auto Length = [&] { return Code<8>(s + 2072, s + 9020, bits, count); };
  const auto copy = [&](u32 header, u32 offset) {
    const u32 len = header + 2;
    Match(w, pos, (pos - offset) & mask, len);
    pos += len;
  };

  // Most of it: the input's end is far enough away to read 8 bytes twice, the block's to write two literals before the next question.
  // `in` never lies behind the place the game's code would have read to, so its question for the input's end is a no throughout.
  if (in_size > 32 && bytes > 2) {
    const u8* const in_far = stop - 24;
    const u32 far = end - 2;
    const auto refill = [&] {  // 49 to 64 afterwards
      bits |= Next64(in) >> count;
      const u32 words = (64 - count) >> 4;
      in += 2 * words;
      count += 16 * words;
    };
    const auto drop = [&](u32 n) {
      bits <<= n;
      count -= n;
    };
    // The most a match takes behind its code: a length of 16 bits; an offset's 17, or 14 and an aligned code of 7.
    constexpr u32 kMatchBits = 16 + (Aligned ? 14 + 7 : 17);
    while (pos < far && in < in_far) {
      if (count < 49) refill();
      int32_t code = Main();
      drop(s[2584 + code]);
      if (code < 256) {
        w[pos++] = u8(code);
        code = Main();  // 33 or more are left
        drop(s[2584 + code]);
        if (code < 256) {
          w[pos++] = u8(code);
          code = Main();  // 17 or more
          drop(s[2584 + code]);
          if (code < 256) {
            w[pos++] = u8(code);
            continue;
          }
        }
      }
      if (count < kMatchBits) refill();
      code -= 256;
      u32 header = u32(code) & 7;
      if (header == 7) {
        const int32_t more = Length();
        drop(s[3256 + more]);
        header += u32(more);
      }
      copy(header, Offset<Aligned>(s, u32(code) >> 3, last, drop, Bits));
    }
  }

  // The rest as the game reads it, a word at a time: 17 to 32 bits are there before each code.
  while (count < 17) {
    bits |= u64(u32(in[0]) | u32(in[1]) << 8) << (48 - count);
    in += 2;
    count += 16;
  }
  while (count > 32) {
    count -= 16;
    in -= 2;
  }
  bits &= ~0ull << (64 - count);
  const auto drop = [&](u32 n) {
    bits <<= n;
    count -= n;  // may pass below 0: at most 17 of 17 or more
    while (count < 17) {
      bits |= u64(u32(in[0]) | u32(in[1]) << 8) << (48 - count);
      in += 2;
      count += 16;
    }
  };
  while (pos < end) {
    int32_t code = Main();
    if (in >= stop) {
      failed = true;
      break;
    }
    drop(s[2584 + code]);
    if (code < 256) {
      w[pos++] = u8(code);
      continue;
    }
    code -= 256;
    u32 header = u32(code) & 7;
    if (header == 7) {
      const int32_t more = Length();
      drop(s[3256 + more]);
      header += u32(more);
    }
    copy(header, Offset<Aligned>(s, u32(code) >> 3, last, drop, Bits));
  }

  ::banjo::hot::Card(base, window + from, pos - from);
  Put(s + 12, last[0]), Put(s + 16, last[1]), Put(s + 20, last[2]);
  ::banjo::hot::Card(base, state + 12, 12);
  if (failed) [[unlikely]] {
    ctx.r3.s64 = -1;
    return true;
  }
  Put(s + 11012, in_at + u32(in - in0));
  Put(s + 11952, u32(bits >> 32));
  s[11956] = u8(count - 16);
  Put(s + 11960, pos & mask);
  ::banjo::hot::Card(base, state + 11012, 4);
  ::banjo::hot::Card(base, state + 11952, 12);
  ctx.r3.u64 = pos - end;
  return true;
}

// Once each: the two places that call them are the game's own unpacker, a call a 32 KB piece.
[[gnu::noinline, gnu::hot]] inline bool Verbatim(PPCContext& __restrict ctx, uint8_t* base) { return Block<false>(ctx, base); }
[[gnu::noinline, gnu::hot]] inline bool AlignedOffsets(PPCContext& __restrict ctx, uint8_t* base) { return Block<true>(ctx, base); }

}  // namespace lzx

namespace n_829D85E0 {
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kLzx)) [[unlikely]] return false;
  return lzx::Verbatim(ctx, base);
}
}  // namespace n_829D85E0

namespace n_829D8D50 {
template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kLzx)) [[unlikely]] return false;
  return lzx::AlignedOffsets(ctx, base);
}
}  // namespace n_829D8D50
