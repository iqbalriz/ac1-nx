// ac1-nx (2026-12-26): two of the game's loops over the device's state setters, each in one pass over the device (called by the
// natives in cpu/hot/ac1_hand_sampler.h and ac1_hand_reset.h): six sampler states for each texture of a drawing, and the state
// reset at the start of a drawing job, some 300 setter calls. Nearly all of them set what is set already. Here the words that
// the setters of d3d_native_state.cpp would leave are worked out once and written as their own grouped writes are: compared,
// what differs stored and its chunks marked. A word that one setter changes and a later one of the same loop changes back is
// neither marked nor logged: nothing looks at the device in between.
//
// The dirty tags (m_Pending) stay of two kinds, as the game has them: those that its own inlined code sets go into the device as
// they are, a setter's through Device::Dirty, which leaves them out where the marks stand for them (g_tags_apart).
//
// A setter that changes there has to change here too: tools/tests/ac1_sampler_native compares the two, every byte and mark.
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "renut_engine/gpu/banjo_renut_select.h"
#include "renut_engine/gpu/d3d/d3d_native.h"

namespace banjo::hand::samplers {

namespace {

namespace native = ::renut::gpu::native;
namespace off = ::renut::gpu::native::off;
using ::renut::gpu::GuestPtr;
using native::Device;
using native::Extract;
using native::Insert;

// The sampler states that the device keeps as bytes, one for each of its 26 samplers, and HighPrecisionBlendEnable 0 to 3 behind them.
constexpr u32 kSamplerBytes = 0x2E8C, kSamplers = 26;
struct SamplerBytes {
  u8 max_anisotropy[kSamplers];
  u8 max_mip[kSamplers];
  u8 min_mip[kSamplers];
  u8 z_filter[kSamplers];  // bit 0 MagFilterZ, 1 MinFilterZ, 2 SeparateZFilterEnable
  u8 high_precision_blend[16];
};
constexpr u32 kZFilter = kSamplerBytes + offsetof(SamplerBytes, z_filter);

// D3DMAXANISOTROPY to the fetch constant's field.
constexpr u8 kAnisoFilter[17] = {0, 0, 2, 2, 3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5};

u32 Word(const u8* p) {
  return *reinterpret_cast<const be_u32*>(p);
}

// N contiguous words set as a group: each compared, only the changed ones written, and the lines they are in marked once, with the
// chain shadow's asked for as Device::TouchLogged does. The caller has checked compare-on-set and that the device is not the setter
// log's (Grouped): no log entries here. The lines from the first changed word to the last: for words within two lines, exactly those
// that hold a change. (pgr4-nx's Device::SetWordsCompared, A/B 607; the base has Device::SetWords in its place since port 1404, which
// takes 2 to 8 words and sets them one by one when one differs. The groups here have up to 16.)
template <u32 N>
[[gnu::always_inline]] inline void SetWordsCompared(const Device& d, u32 offset, const u32 (&value)[N]) {
  static_assert(N >= 1 && N <= 16);  // (at most 64 bytes: two lines at most)
  be_u32* const word = reinterpret_cast<be_u32*>(d.bytes + offset);
  u32 changed = 0;
  for (u32 k = 0; k < N; ++k) {
    if (u32(word[k]) != value[k]) {
      word[k] = value[k];
      changed |= 1u << k;
    }
  }
  if (!changed)
    return;
  const u32 first = offset + 4 * u32(std::countr_zero(changed));
  const u32 last = offset + 4 * u32(31 - std::countl_zero(changed)) + 3;
  native::g_touch[d.slot].chunks |= native::TouchBit(first) | native::TouchBit(last);
  if (d.slot == native::SetterField(native::g_setter_hot.chain_prefetch_slot, native::g_chain_prefetch_slot)) {
    const u8* const shadow = native::SetterField(native::g_setter_hot.chain_shadow, native::g_chain_shadow);
    __builtin_prefetch(shadow + (first & ~63u));
    __builtin_prefetch(shadow + (last & ~63u));
  }
}

// Whether SetWordsCompared may stand for SetW here.
bool Grouped(const Device& d) {
  return native::SetterField(native::g_setter_hot.touch_compare, native::g_touch_compare) &&
         d.slot != native::SetterField(native::g_setter_hot.log_slot, native::g_log_slot);
}

// Where it may not: word by word, marked and logged as the setters do it.
[[gnu::noinline, gnu::cold]] void SetWordsApart(Device d, u32 offset, const u32* words, u32 count) {
  for (u32 k = 0; k < count; ++k)
    d.SetW(offset + 4 * k, words[k]);
}

template <u32 N>
[[gnu::always_inline]] inline void SetWordsHere(Device& d, bool grouped, u32 offset, const u32 (&words)[N]) {
  if (grouped) [[likely]]
    SetWordsCompared(d, offset, words);
  else
    SetWordsApart(d, offset, words, N);
}
// The reset's groups: one function for each size (inlined at each of them the reset was 37 KB on the console).
template <u32 N>
[[gnu::noinline]] void SetWords(Device d, bool grouped, u32 offset, const u32 (&words)[N]) {
  SetWordsHere(d, grouped, offset, words);
}
[[gnu::always_inline]] inline void SetWord(Device& d, bool grouped, u32 offset, u32 value) {
  SetWords(d, grouped, offset, {value});
}

// MagFilter or MinFilter in a sampler's fetch words 3 and 4, less word 4's z filter (ZFilterBits): SsFilter's arithmetic.
template <bool kMag>
[[gnu::always_inline]] inline void Filter(u32& fetch3, u32& fetch4, u32 value, const u8* max_anisotropy) {
  constexpr u32 kShift = kMag ? 19 : 21, kFlag = kMag ? 10 : 11, kOther = kMag ? 11 : 10;
  constexpr u32 kFields = 3u << kShift | 0x0E000000u;
  const u32 anisotropic = value >> 2;
  const u32 either = Extract(fetch4, kOther, 1) | anisotropic;
  const u32 aniso = either ? kAnisoFilter[*max_anisotropy % 17] & ~(either - 1) : 0;  // (the byte is in a line of its own)
  const u32 bits = aniso << (25 - kShift) | anisotropic | value;
  fetch3 = (fetch3 & ~kFields) | ((bits << kShift) & kFields);
  fetch4 = Insert(fetch4, anisotropic, kFlag, 1);
}

u32 ZFilterBits(u32 fetch3, u32 z_filter) {
  const u32 folded = (fetch3 & 0x80080000u) | ((fetch3 >> 1) & 0x7FF7FFFFu);
  const u32 separate_mask = (z_filter >> 2) - 1;
  return ((Extract(folded, 19, 12) & separate_mask) + (z_filter & ~separate_mask)) & 3;
}

// The reset's render states; the names are the D3DRS_ ones without the prefix. 0x2E40 and on: the device's own copies of states
// whose register word depends on something else.
void ResetStates(Device& d, bool grouped) {
  const u32 own[10] = {(d.W(0x2E40) & 0xE000E000u) | 0x00010001u,  // SrcBlend 1, DestBlend 0, BlendOp 0, the alpha ones alike
                       d.W(0x2E44) & 0x3FFFFFFFu,                  // AlphaBlendEnable, SeparateAlphaBlendEnable 0
                       0,                                          // ScissorTestEnable
                       15, 15, 15, 15,                             // ColorWriteEnable 0 to 3
                       1, 0, 0};                                   // ZEnable, StencilEnable, PointSpriteEnable
  SetWords(d, grouped, 0x2E40, own);
  const u32 point[3] = {0x42800000, 0x3F800000, 0x42800000};  // PointSize 64, PointSizeMin 1, PointSizeMax 64
  SetWords(d, grouped, 0x2E6C, point);
  native::SetScissorRect(d, i32(d.W(off::ScissorRect)), i32(d.W(off::ScissorRect + 4)), i32(d.W(off::ScissorRect + 8)),
                         i32(d.W(off::ScissorRect + 12)));  // (without the test: the viewport)

  // What the bound targets change: the colour mask, and the formats that HighPrecisionBlendEnable 0 takes back.
  u32 color_mask = d.W(off::ColorMask) & 0xFFFF0000u;
  u64 format_tags = 0;
  for (u32 target = 0; target < 4; ++target) {
    if (!d.W(off::RenderTargets + 4 * target))
      continue;
    color_mask |= 0xFu << (4 * target);
    const u32 slot = target ? target + 1 : 0;  // (DepthInfo is between the first and the second)
    const u32 info = d.W(off::Color0Info + 4 * slot), format = Extract(info, 16, 4);
    if (format == 10 || format == 12) {
      SetWord(d, grouped, off::Color0Info + 4 * slot, Insert(info, format == 10 ? 2 : 3, 16, 4));
      format_tags |= u64(1) << (56 - slot);
    }
  }

  constexpr u32 kNoBlend = 0x10001, kOne = 0x3F800000;
  const u32 values[6] = {0xFFFF, color_mask, kOne, kOne, kOne, kOne};  // PrimitiveResetIndex, RB_COLOR_MASK, BlendFactor
  SetWords(d, grouped, 0x28D8, values);
  const u32 stencil[2] = {(d.W(0x2900) & 0xFF000000u) | 0x00FFFF00u, 0};  // StencilWriteMask, StencilMask 255, StencilRef 0; AlphaRef
  SetWords(d, grouped, 0x2900, stencil);
  const u32 control[5] = {0, 0,  // Wrap 0 to 15
                          (d.W(off::DepthControl) & 8u) | (d.W(off::DepthStencil) ? 2u : 0u) | 0x00700764u,  // ZWriteEnable, ZFunc 6, StencilFunc 7
                          kNoBlend, (d.W(off::ColorControl) & 0x00FFFFE0u) | 0xAA000007u};  // AlphaFunc 7, AlphaToMaskOffsets 0xAA
  SetWords(d, grouped, 0x292C, control);
  const u32 mode[3] = {d.W(off::ClipControl) & ~0x1003Fu,            // ClipPlaneEnable 0, ViewportEnable 1 (and the next but one)
                       (d.W(off::ModeControl) & ~0x1FFFu) | 0x208006u,  // CullMode 6, FillMode 0, no depth bias, MultiSampleAntiAlias,
                       0x43F};                                          // PrimitiveResetEnable
  SetWords(d, grouped, off::ClipControl, mode);
  const u32 blend[5] = {kNoBlend, kNoBlend, kNoBlend, 0x02000200, 0x04000010};  // targets 1 to 3; the point sizes as the registers want them
  SetWords(d, grouped, off::BlendControl1, blend);
  const u32 tessellation[3] = {d.W(0x2978) & ~3u, kOne, kOne};  // TessellationMode, MaxTessellationLevel, MinTessellationLevel
  SetWords(d, grouped, 0x2978, tessellation);
  const u32 depth_bias[4] = {};  // SlopeScaleDepthBias and DepthBias, front and back
  SetWords(d, grouped, 0x2A50, depth_bias);
  SetWord(d, grouped, 0x28B4, 0);                  // (ClipPlaneEnable)
  SetWord(d, grouped, 0x29C0, d.W(0x29C0) & ~1u);  // HalfPixelOffset
  SetWord(d, grouped, 0x2A00, 0xFFFF);             // MultiSampleMask

  // The tags of the states the game sets inline, then the setters'.
  d.SetPending(2, d.Pending(2) | 0x0000006018063A40ull);
  d.SetPending(3, d.Pending(3) | u64(7) << 47);
  d.SetPending(4, d.Pending(4) | u64(1) << 35 | 0x80000);
  d.Dirty(2, format_tags | u64(1) << 44 | u64(15) << 33 | 0x4E7);
  d.Dirty(3, u64(3) << 53);
  d.Dirty(4, u64(15) << 42);
}

// The reset's sampler states: the state block's filters, mip bias and anisotropy for the 16 samplers of the pixel shader, linear
// ones without either for the vertex shader's four.
void ResetSamplers(Device& d, bool grouped, const u8* block) {
  constexpr u32 kPixel = 16, kAll = 20;
  const u32 block_lod = u32(native::TruncateToI64(std::bit_cast<float>(Word(block + 8372)) * 32.0f));
  const u32 block_mag = Word(block + 8376), block_min = Word(block + 8380), block_anisotropy = Word(block + 8392);
  SamplerBytes bytes;
  static_assert(sizeof bytes == 120);
  std::memcpy(&bytes, d.bytes + kSamplerBytes, sizeof bytes);
  for (u32 s = 0; s < kAll; ++s) {
    const bool pixel = s < kPixel;
    const u32 fetch = off::TextureFetch + 24 * s, max_anisotropy = pixel ? block_anisotropy : 1;
    u32 fetch3 = d.W(fetch + 12), fetch4 = d.W(fetch + 16);
    Filter<true>(fetch3, fetch4, pixel ? block_mag : 1, &bytes.max_anisotropy[s]);  // (the old anisotropy: its setter comes later)
    Filter<false>(fetch3, fetch4, pixel ? block_min : 1, &bytes.max_anisotropy[s]);
    fetch3 = Insert(fetch3, 1, 23, 2);                       // MipFilter
    fetch4 = Insert(fetch4, pixel ? block_lod : 0, 12, 10);  // MipMapLodBias
    if (const u32 texture = d.W(off::Textures + 4 * s)) {    // MaxMipLevel 0, MinMipLevel 13, within the texture's own
      const be_u32* const levels = GuestPtr<const be_u32>(texture + 0x2C);
      const u32 word = levels ? u32(*levels) : 0;
      fetch4 = Insert(fetch4, Extract(word, 2, 4), 2, 4);
      fetch4 = Insert(fetch4, std::min(Extract(word, 6, 4), 13u), 6, 4);
    }
    if (fetch4 & 0xC00)
      fetch3 = Insert(fetch3, kAnisoFilter[max_anisotropy % 17], 25, 3);
    const u8 z_filter = bytes.z_filter[s] & ~7;
    fetch4 = (fetch4 & 0x003FFFFCu) | ZFilterBits(fetch3, z_filter);  // (HGradientExpBias, VGradientExpBias 0)
    const u32 low[2] = {d.W(fetch) & ~0x0007FC00u, d.W(fetch + 4) & ~0x800u};  // AddressU, V, W; PointBorderEnable
    const u32 high[3] = {fetch3, fetch4, (d.W(fetch + 20) & ~0x1FFu) | 0x18};  // BorderColor, TrilinearThreshold 3, AnisotropyBias
    SetWordsHere(d, grouped, fetch, low);
    SetWordsHere(d, grouped, fetch + 12, high);
    bytes.max_anisotropy[s] = u8(max_anisotropy);
    bytes.max_mip[s] = 0;
    bytes.min_mip[s] = 13;
    bytes.z_filter[s] = z_filter;
  }
  std::memset(bytes.high_precision_blend, 0, sizeof bytes.high_precision_blend);
  u32 words[2][15];
  std::memcpy(words, &bytes, sizeof words);
  for (u32 half = 0; half < 2; ++half) {
    for (u32& word : words[half])
      word = __builtin_bswap32(word);
    SetWords(d, grouped, kSamplerBytes + 60 * half, words[half]);
  }
  d.SetPending(3, d.Pending(3) | (0xFFFFFFFFu << (32 - kAll)));  // (inline ones among them for every sampler)
}

// The reset's last part, all shader constants from the state block: the float ones as they are (they have no marks, only their
// words of m_Pending), 16 integer and 16 boolean ones as D3DDevice_Set*ShaderConstantI and B put them.
void ResetConstants(Device& d, bool grouped, const u8* block) {
  const u64 keep = *reinterpret_cast<const be_u64*>(block + 8344);  // the vertex groups of four that stay
  u64 vertex = 0;
  for (u32 group = 0; group < 64; ++group) {
    if (keep >> group & 1)
      continue;
    std::memcpy(d.bytes + 0x780 + 64 * group, block + 16 + 64 * group, 64);
    vertex |= u64(1) << (63 - group);
  }
  std::memcpy(d.bytes + 0x1780, block + 4112, 224 * 16);
  d.SetPending(0, d.Pending(0) | vertex);
  d.SetPending(1, d.Pending(1) | 0xFFFFFFFFFFFFFF00ull);
  for (u32 pixel = 0; pixel < 2; ++pixel) {
    const u8 *const integers = block + 7696 + 256 * pixel, *const booleans = block + 8208 + 64 * pixel;
    u32 words[16], bits = 0;
    for (u32 i = 0; i < 16; ++i) {
      words[i] = u32(integers[16 * i + 11]) << 16 | u32(integers[16 * i + 7]) << 8 | integers[16 * i + 3];
      bits |= (booleans[4 * i + 3] & 1u) << i;
    }
    SetWords(d, grouped, 0x27A0 + 64 * pixel, words);
    SetWord(d, grouped, 0x2780 + 16 * pixel, (d.W(0x2780 + 16 * pixel) & 0xFFFF0000u) | bits);
  }
  d.SetPending(4, d.Pending(4) | u64(1) << 56);  // (inline for the integers)
}

}  // namespace

// Whether the setters are the renderer's hooks: with banjo_renderer = "native" they are the game's own.
bool Ours() {
#if defined(RENUT_HOOK_BISECT)  // (there each hook has a switch)
  return false;
#else
  return ::banjo::renut_gpu::Active();
#endif
}

// For each sampler of `marked` (not 0): AddressU, V and W 0, MinFilter, MagFilter, MipFilter 1.
[[gnu::hot]] void SetDefaults(u32 device, u32 marked, u32 mag, u32 min) {
  Device d = native::DeviceAt(device);
  const bool grouped = Grouped(d);
  u64 tags = 0;
  do {
    const u32 s = u32(std::countr_zero(marked)), fetch = off::TextureFetch + 24 * s;
    const u8* const max_anisotropy = d.bytes + kSamplerBytes + s;
    u32 fetch3 = d.W(fetch + 12), fetch4 = d.W(fetch + 16);
    Filter<false>(fetch3, fetch4, min, max_anisotropy);
    Filter<true>(fetch3, fetch4, mag, max_anisotropy);
    const u32 words[2] = {Insert(fetch3, 1, 23, 2), (fetch4 & ~3u) | ZFilterBits(fetch3, d.B(kZFilter + s))};
    SetWordsHere(d, grouped, fetch, {d.W(fetch) & ~0x0007FC00u});
    SetWordsHere(d, grouped, fetch + 12, words);
    tags |= u64(1) << (31 - s);
  } while (marked &= marked - 1);
  d.Dirty(3, tags);
}

// The reset, in the game's order where it matters: the sampler states read the textures that are taken away behind them.
[[gnu::hot]] void Reset(u32 device, u32 state) {
  Device d = native::DeviceAt(device);
  const bool grouped = Grouped(d);
  const u8* const block = GuestPtr<const u8>(state);
  ResetStates(d, grouped);
  ResetSamplers(d, grouped, block);
  for (u32 s = 0; s < 20; ++s)
    native::SetTexture(d, s, 0);
  native::SetVertexShader(d, 0);
  native::SetPixelShader(d, 0);
  ResetConstants(d, grouped, block);
}

}  // namespace banjo::hand::samplers
