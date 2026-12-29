/**
 * @file    gpu/d3d/hooks/state.cpp
 * @brief   N&B's D3D state calls, hooked with the native ports (d3d_native.h).
 *
 * The render and sampler state setters are the ones N&B's state tables name
 * (D3D::InitializeApiState puts them into every device's dispatch table,
 * which the game's inline SetRenderState / SetSamplerState call through).
 * The rest are D3DDevice_Set* and the CDevice internals that write the ring.
 */
#include "renut_engine/gpu/d3d/ac1_query_table.h"  // ac1-nx (2026-12-26)
#include "ac1_bones.h"
#include "renut_engine/gpu/ssasr_host50.h"  // ssasr-nx (2026-11-26, batch 4)
#include <rex/latched_switch.h>  // port 459
#include <cstring>

#include <rex/hook.h>

#include "renut_engine/gpu/banjo_renut_select.h"
#include <rex/types.h>

#include "renut_engine/gpu/d3d/d3d_native.h"
#include "renut_engine/gpu/d3d/d3d_native_setters.h"  // port 1402
#include "renut_engine/gpu/guest/guest_memory.h"
#include "renut_engine/gpu/banjo_renut_tuning.h"  // blur-nx (2026-11-10, port 76; its key 213): OcclusionQueriesOn
#include "renut_engine/gpu/log.h"
#include "renut_engine/gpu/render/surfaces.h"  // blur-nx (2026-11-10, port 76; its key 215): NoteSurfaceHeader
#include "renut_engine/gpu/render/textures.h"  // ac1-nx (2026-12-23): TextureFrameLocked
#include "renut_engine/gpu/backend/queued.h"  // dmc_devil-nx: FlushDeferredVertices (D3DDevice_EndIndexedVertices_hook)
// Port 395 (Gears-NX): real occlusion queries (renut_occlusion_real)
#include "renut_engine/gpu/backend/backend.h"
#include "renut_engine/gpu/banjo_renut_record.h"  // record::ReportCounter
#include "renut_engine/gpu/banjo_renut_checks.h"  // port 1091: QueueKickFlush
#include "renut_engine/gpu/backend/render_thread.h"
#include "renut_engine/gpu/backend/video.h"
#include "renut_engine/gpu/guest/command_buffers.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <plume_render_interface.h>
#if defined(PLUME_DEKO3D)
#include <plume_deko3d.h>
#endif
#include <algorithm>
#include <bit>
#include <chrono>
#include <thread>  // port 1091

#include <rex/cvar.h>
#include "renut_engine/gpu/d3d/gpu_constants_rule.h"  // port 2022 (tested)
#include "renut_engine/gpu/occlusion_count_rule.h"  // port 550 (tested)

// katamari-nx (2026-11-24, the collection screen's columns 2 and 4): the game's viewport and scissor calls as given,
// and what the device holds after each, for a short window.
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_s, 0, "Katamari/Debug",
                     "Diagnostic: this many seconds after the first SetViewport, log the next "
                     "katamari_diag_viewport_log_count SetViewport / SetScissorRect calls with their arguments and the "
                     "device's viewport and window scissor after each ([vplog]; 0 = off)");
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_count, 400, "Katamari/Debug",
                     "Diagnostic: how many calls katamari_diag_viewport_log_s logs");
// dmc_devil-nx (527367bb, its D3DDevice_EndVertices_hook; BUGLOG DMC-02): see D3DDevice_EndIndexedVertices_hook.
REXCVAR_DEFINE_BOOL(dmc_end_vertices_flush, true, "Banjo/Enhancements",
                    "dmc_devil-nx: the end of a Begin*Vertices draw (EndIndexedVertices, or XDK 21119's called "
                    "EndVertices, where a port binds the same body) queues the device's deferred draw at once, with "
                    "its vertices and indices as the game has written them, as an ordinary draw is queued at its call "
                    "(on the 360 the inline data is complete in the ring at End). Exact: the device's next hook "
                    "copied the same bytes. "
                    "Inert until a port binds the hook. false: the ring pointer restored only, as before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

using namespace renut::gpu;

namespace {

// katamari_diag_viewport_log_s, read once (0: no [vplog]).
int32_t ViewportLogAt() {
  static std::atomic<int64_t> at_slot{std::numeric_limits<int64_t>::min()};  // port 1178
  return ::rex::LatchedInt(at_slot, [] { return REXCVAR_GET(katamari_diag_viewport_log_s); });
}
// Whether this call is in its window (game thread only): from that second for 15 s, calls
// that pass 'wanted' (the full-screen ones are thousands a frame), at most katamari_diag_viewport_log_count.
bool ViewportLogOn(bool wanted) {
  const int32_t at = ViewportLogAt();
  static const auto start = std::chrono::steady_clock::now();
  static int32_t left = REXCVAR_GET(katamari_diag_viewport_log_count);
  const auto since = std::chrono::steady_clock::now() - start;
  if (!wanted || left <= 0 || since < std::chrono::seconds(at) || since > std::chrono::seconds(at + 15))
    return false;
  --left;
  return true;
}

void ViewportLogAfter(const char *what, u32 device) {
  const native::Device d = native::ReadDevice(device);
  if (!d)
    return;
  const auto f = [&](u32 o) { return std::bit_cast<float>(d.W(o)); };
  const u32 tl = d.W(native::off::WindowScissorTL), br = d.W(native::off::WindowScissorBR);
  RGPU_INFO("[vplog]   after {}: viewport {} {} {} {} | scissor rect {} {} {} {} test {} | window {},{} - {},{} | "
            "vport x {} + {} y {} + {}",
            what, f(0x3160), f(0x3164), f(0x3168), f(0x316C), i32(d.W(0x317C)), i32(d.W(0x3180)), i32(d.W(0x3184)),
            i32(d.W(0x3188)), d.W(0x2E48), tl & 0x7FFF, (tl >> 16) & 0x7FFF, br & 0x7FFF, (br >> 16) & 0x7FFF,
            f(0x2908), f(0x290C), f(0x2910), f(0x2914));
}

// Port 1402 (host code round, 2026-12-27): the function of a hook with a short way (QuickHook, below the hooks) is a call of its
// own, not part of the hook: what the short way leaves.
#define QUICK_HOOKS_REST [[gnu::noinline]]
// (Port 1402: the drawing device's calls take the short way, QuickHook below the hooks; these are what is left.)
template <u32 State>
void SetRenderStateHook(u32 device, u32 value) {
  native::SetRenderStateHooked(device, State, value);
}

template <u32 State>
void SetSamplerStateHook(u32 device, u32 sampler, u32 value) {
  native::SetSamplerStateHooked(device, sampler, State, value);
}

template <u32 State>
u32 GetRenderStateHook(u32 device) {
  return native::GetRenderState(device, State);
}

template <u32 State>
u32 GetSamplerStateHook(u32 device, u32 sampler) {
  return native::GetSamplerState(device, sampler, State);
}

// The device's AddRef of a resource it hands out (D3DResource_AddRef,
// resource.cpp).
u32 AddRefResource(u32 resource) {
  return native::AddRefResource(resource);
}

// D3DSurface *GetRenderTarget(D3DDevice*, DWORD Index) [0x82636ED0]
u32 D3DDevice_GetRenderTarget_hook(u32 device, u32 index) {
  const native::Device d = native::ReadDevice(device);
  const u32 surface = d && index < 4 ? d.W(native::off::RenderTargets + index * 4) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DSurface *GetDepthStencilSurface(D3DDevice*) [0x82636F10]
u32 D3DDevice_GetDepthStencilSurface_hook(u32 device) {
  const native::Device d = native::ReadDevice(device);
  const u32 surface = d ? d.W(native::off::DepthStencil) : 0;
  if (surface)
    AddRefResource(surface);
  return surface;
}

// D3DVertexBuffer *GetStreamSource(D3DDevice*, UINT StreamNumber,
//     UINT *pOffsetInBytes, UINT *pStride) [0x82636E40]: the offset is the
// stream's fetch constant address less the buffer's.
u32 D3DDevice_GetStreamSource_hook(u32 device, u32 stream, mapped_u32 offset, mapped_u32 stride) {
  const native::Device d = native::ReadDevice(device);
  if (!d || stream >= 16)
    return 0;
  const u32 buffer = d.W(native::off::StreamSources + stream * 4);
  u32 bytes = 0;
  if (buffer) {
    const u32 fetch = d.W(native::off::TextureFetch + (95 - stream) * 8);
    bytes = fetch - native::GpuAddress(GuestPtr<const be_u32>(buffer)[6]);
    AddRefResource(buffer);
  }
  if (offset)
    *offset = bytes;
  if (stride)
    *stride = u32(d.B(native::off::StreamStrides + stream)) << 2;
  return buffer;
}

// void D3DDevice_GetViewport(D3DDevice*, D3DVIEWPORT9*) [0x82244B18]
void D3DDevice_GetViewport_hook(u32 device, mapped_u32 viewport) {
  const native::Device d = native::ReadDevice(device);
  if (!d || !viewport)
    return;
  for (u32 i = 0; i < 4; ++i)  // fctidz, the low word
    viewport[i] = u32(native::TruncateToI64(d.F(d3d::kDeviceOffsetViewport + i * 4)));  // dmc_devil-nx: d3d.h's (katamari-nx: 0x3170->0x3160)
  viewport[4] = d.W(d3d::kDeviceOffsetViewport + 16);  // min z, 0x3170 (katamari-nx: 0x3180->0x3170)
  viewport[5] = d.W(d3d::kDeviceOffsetViewport + 20);  // max z, 0x3174 (katamari-nx: 0x3184->0x3174)
}

// void D3DDevice_SetClipPlane(D3DDevice*, DWORD Index, const float *pPlane) [0x826370E8]
void D3DDevice_SetClipPlane_hook(u32 device, u32 index, mapped_u32 plane) {
  native::Device d = native::DeviceOf(device);
  if (!d || !plane || index >= 6)
    return;
  const u32 words[4] = {plane[0], plane[1], plane[2], plane[3]};
  d.SetWords(0x2820 + index * 16, words);
  d.Dirty(4, u64(1) << (54 - index));
}

// void D3DDevice_SetVertexFetchConstant(D3DDevice*, UINT VertexFetchRegister,
//     D3DVertexBuffer*, UINT Offset) [0x82637138]: a vertex fetch slot of the
// 3 in a fetch constant, made a vertex fetch constant first.
void D3DDevice_SetVertexFetchConstant_hook(u32 device, u32 reg, u32 vertex_buffer, u32 offset) {
  native::Device d = native::DeviceOf(device);
  const auto *vb = vertex_buffer ? GuestPtr<const be_u32>(vertex_buffer) : nullptr;
  if (!d || !vb || reg > 0x5F)
    return;
  const u32 slot = (0x5F - reg) / 3;
  const u32 part = (0x5F - reg) - slot * 3;
  const u32 constant = native::off::TextureFetch + slot * 24;
  const u32 type = d.W(constant) & 3;
  if (type == 0 || type == 2)
    std::memset(d.bytes + constant, 0, 24);
  d.TouchRange(constant, 24);  // banjo-nx (2026-10-26, banjo_renut_tags)
  d.SetW(constant, native::Insert(d.W(constant), 1, 0, 2));
  d.Dirty(3, u64(1) << (31 - slot));
  d.SetW(constant + part * 8, native::GpuAddress(u32(vb[6]) + offset));
  d.SetW(constant + part * 8 + 4, native::Insert(u32(vb[7]) - offset, 1, 28, 2));
}

// The boolean and integer shader constants (D3DDevice_Set{Vertex,Pixel}
// ShaderConstant{B,I}): bits from 0x2780 (vertex) / 0x2790 (pixel), a word
// of x, y, z bytes each from 0x27A0 / 0x27E0.
void SetShaderConstantsB(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceOf(device);
  if (!d || !data)
    return;
  // pgr4-nx (2026-12-10, the main game thread's host code): each word's bits gathered and set once (SetW's
  // compare-on-set and mark once a word, not once a bool). The same words, the same marks.
  for (u32 i = 0; i < count;) {
    const u32 first = start & 31;
    const u32 n = std::min<u32>(32 - first, count - i);
    u32 mask = 0, bits = 0;
    for (u32 k = 0; k < n; ++k) {
      mask |= 1u << (first + k);
      bits |= (u32(data[i + k]) & 1) << (first + k);
    }
    const u32 word = base + (start >> 5) * 4;
    d.SetW(word, (d.W(word) & ~mask) | bits);
    i += n;
    start += n;
  }
  d.Dirty(4, u64(1) << 56);
}

void SetShaderConstantsI(u32 device, u32 base, u32 start, mapped_u32 data, u32 count) {
  native::Device d = native::DeviceOf(device);
  if (!d || !data)
    return;
  for (u32 i = 0; i < count; ++i) {
    const u32 x = u32(data[i * 4]) & 0xFF, y = u32(data[i * 4 + 1]) & 0xFF;
    const u32 z = u32(data[i * 4 + 2]) & 0xFF;
    d.SetW(base + (start + i) * 4, (z << 16) | (y << 8) | x);
  }
  d.Dirty(4, u64(1) << 56);
}

// void D3DDevice_SetVertexShaderConstantB(D3DDevice*, UINT StartRegister,
//     const BOOL*, UINT BoolCount) [0x821F0B40], and the others alike.
void D3DDevice_SetVertexShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2780, start, data, count);
}
void D3DDevice_SetPixelShaderConstantB_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsB(device, 0x2790, start, data, count);
}
void D3DDevice_SetVertexShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x27A0, start, data, count);
}
void D3DDevice_SetPixelShaderConstantI_hook(u32 device, u32 start, mapped_u32 data, u32 count) {
  SetShaderConstantsI(device, 0x27E0, start, data, count);
}

// void D3DDevice_EndIndexedVertices(D3DDevice*) [0x8263ED90]: the inline end
// of BeginIndexedVertices, back to the ring pointer it saved.
// dmc_devil-nx (527367bb): XDK 21119 ends both Begin*Vertices forms with a called D3DDevice_EndVertices (DmC's
// sub_8253A390, "D3DDevice_EndVertices / EndIndexedVertices"); a port at such an XDK binds this body there:
//   BANJO_RENUT_HOOK(sub_<its address>, D3DDevice_EndIndexedVertices_hook);
// The saved ring pointer is d3d.h's kDeviceOffsetVerticesRingEnd (0x3474 here, the literal before), the one
// BeginVertices / BeginIndexedVertices store, so a port's remap of d3d.h moves both.
void D3DDevice_EndIndexedVertices_hook(u32 device) {
  native::Device d = native::DeviceOf(device);
  if (d)
    d.SetW(native::off::Ring, d.W(d3d::kDeviceOffsetVerticesRingEnd));  // katamari-nx: 0x3484->0x3474
  // dmc_devil-nx (dmc_end_vertices_flush): the draw's data is complete here; queued now rather than at the device's
  // next hook (the same bytes: the game writes a Begin*Vertices draw's data only between Begin and End).
  static std::atomic<int8_t> flush_latch{0};  // port 459: latched without a guard
  const bool flush = ::rex::LatchedFlag(flush_latch, [&] { return bool(REXCVAR_GET(dmc_end_vertices_flush)); });
  if (flush && d)
    FlushDeferredVertices(device);
}

// void D3DDevice_SetTexture(D3DDevice*, DWORD Sampler, D3DBaseTexture*,
//     UINT64 PendingMask3) [0x821FE558]; the mask is the sampler's fetch
// constant bit, which the port derives from Sampler.
QUICK_HOOKS_REST void D3DDevice_SetTexture_hook(u32 device, u32 sampler, u32 texture) {
  namespace h50 = ::ssasr::host50;
  if (h50::CensusOn()) [[unlikely]] {  // ssasr-nx (2026-11-26, batch 4 #50, #8): its time, and whether it changed anything
    const native::Device d = native::DeviceAt(device);
    const uint64_t before = d ? native::g_touch[d.slot].chunks : 0;
    if (d)
      native::g_touch[d.slot].chunks = 0;
    const uint64_t t0 = h50::Ticks();
    native::SetTexture(d, sampler, texture);
    h50::Add(h50::kTextureTicks, h50::Ticks() - t0);
    h50::Add(h50::kTextureCalls);
    if (d) {
      if (!native::g_touch[d.slot].chunks)
        h50::Add(h50::kTextureSame);
      native::g_touch[d.slot].chunks |= before;
    }
    return;
  }
  native::SetTexture(native::DeviceAt(device), sampler, texture);
}

// void D3DDevice_SetStreamSource(D3DDevice*, UINT StreamNumber, D3DVertexBuffer*,
//     UINT OffsetInBytes, UINT Stride, UINT64 PendingMask3) [0x821F9438]
QUICK_HOOKS_REST void D3DDevice_SetStreamSource_hook(u32 device, u32 stream, u32 vertex_buffer, u32 offset,
                                    u32 stride) {
  namespace h50 = ::ssasr::host50;
  if (h50::CensusOn()) [[unlikely]] {  // ssasr-nx (2026-11-26, batch 4 #50, #12)
    const native::Device d = native::DeviceAt(device);
    const uint64_t before = d ? native::g_touch[d.slot].chunks : 0;
    if (d)
      native::g_touch[d.slot].chunks = 0;
    const uint64_t t0 = h50::Ticks();
    native::SetStreamSource(d, stream, vertex_buffer, offset, stride);
    h50::Add(h50::kStreamTicks, h50::Ticks() - t0);
    h50::Add(h50::kStreamCalls);
    if (d) {
      if (!native::g_touch[d.slot].chunks)
        h50::Add(h50::kStreamSame);
      native::g_touch[d.slot].chunks |= before;
    }
    return;
  }
  native::SetStreamSource(native::DeviceAt(device), stream, vertex_buffer, offset, stride);
}

// void D3DDevice_SetIndices(D3DDevice*, D3DIndexBuffer*) [0x821DE438]
QUICK_HOOKS_REST void D3DDevice_SetIndices_hook(u32 device, u32 index_buffer) {
  native::SetIndices(native::DeviceAt(device), index_buffer);
}

// void D3DDevice_SetVertexDeclaration(D3DDevice*, D3DVertexDeclaration*) [0x821D5060]
QUICK_HOOKS_REST void D3DDevice_SetVertexDeclaration_hook(u32 device, u32 declaration) {
  native::SetVertexDeclaration(native::DeviceAt(device), declaration);
}

// Port 1408 (host code round, 2026-12-27): the [vplog] diagnostic's side of the three hooks below, out of them: each does the
// whole call with its two lines and says so, or says that this call is not one to log.
[[gnu::cold, gnu::noinline]] bool LoggedSetViewport(u32 device, u32 viewport) {
  const auto *v = GuestPtr<const be_u32>(viewport);
  if (!v || !ViewportLogOn(u32(v[2]) <= 300 || u32(v[3]) <= 300))
    return false;
  RGPU_INFO("[vplog] SetViewport(struct {:08X}): {} {} {} {} z {} {}", viewport, u32(v[0]), u32(v[1]), u32(v[2]),
            u32(v[3]), std::bit_cast<float>(u32(v[4])), std::bit_cast<float>(u32(v[5])));
  native::SetViewport(native::DeviceOf(device), viewport);
  ViewportLogAfter("SetViewport", device);
  return true;
}
[[gnu::cold, gnu::noinline]] bool LoggedSetViewport(u32 device, float x, float y, float width, float height, float min_z,
                                                    float max_z) {
  if (!ViewportLogOn(width <= 300.0f || height <= 300.0f))
    return false;
  RGPU_INFO("[vplog] D3D::SetViewport(floats): {} {} {} {} z {} {}", x, y, width, height, min_z, max_z);
  native::SetViewport(native::DeviceOf(device), x, y, width, height, min_z, max_z);
  ViewportLogAfter("D3D::SetViewport", device);
  return true;
}
[[gnu::cold, gnu::noinline]] bool LoggedSetScissorRect(u32 device, mapped_u32 rect) {
  const i32 r[4] = {i32(u32(rect[0])), i32(u32(rect[1])), i32(u32(rect[2])), i32(u32(rect[3]))};
  if (!ViewportLogOn(!(r[0] == 0 && r[1] == 0 && ((r[2] == 65535 && r[3] == 65535) || (r[2] == 1280 && r[3] == 720)))))
    return false;
  RGPU_INFO("[vplog] SetScissorRect: {} {} {} {}", r[0], r[1], r[2], r[3]);
  native::SetScissorRect(native::DeviceOf(device), r[0], r[1], r[2], r[3]);
  ViewportLogAfter("SetScissorRect", device);
  return true;
}

// void D3DDevice_SetViewport(D3DDevice*, const D3DVIEWPORT9*) [0x821F2090]
QUICK_HOOKS_REST void D3DDevice_SetViewport_hook(u32 device, u32 viewport) {
  if (ViewportLogAt() > 0 && LoggedSetViewport(device, viewport)) [[unlikely]]
    return;
  native::SetViewport(native::DeviceAt(device), viewport);
}

// void D3D::SetViewport(D3DDevice*, float X, float Y, float Width, float Height,
//     float MinZ, float MaxZ) [0x821F2110]
void D3D_SetViewport_hook(u32 device, float x, float y, float width, float height, float min_z,
                          float max_z) {
  if (ViewportLogAt() > 0 && LoggedSetViewport(device, x, y, width, height, min_z, max_z)) [[unlikely]]
    return;
  native::SetViewport(native::DeviceAt(device), x, y, width, height, min_z, max_z);
}

// void D3DDevice_SetScissorRect(D3DDevice*, const RECT*) [0x821F2368]
QUICK_HOOKS_REST void D3DDevice_SetScissorRect_hook(u32 device, mapped_u32 rect) {
  if (!rect)
    return;
  if (ViewportLogAt() > 0 && LoggedSetScissorRect(device, rect)) [[unlikely]]
    return;
  native::SetScissorRect(native::DeviceAt(device), i32(u32(rect[0])), i32(u32(rect[1])),
                         i32(u32(rect[2])), i32(u32(rect[3])));
}

// void D3D::SetSurfaceClip(CDevice*, int, int, int, int) [0x821F2460]: the
// window scissor and per-tile clip packets, nothing else.
void D3D_SetSurfaceClip_hook(u32 /*device*/, u32, u32, u32, u32) {}

// void D3DDevice_SetRenderTarget(D3DDevice*, DWORD Index, D3DSurface*) [0x82248BD0]
QUICK_HOOKS_REST void D3DDevice_SetRenderTarget_hook(u32 device, u32 index, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetRenderTarget(native::DeviceOf(device), index, surface);
}

// void D3DDevice_SetDepthStencilSurface(D3DDevice*, D3DSurface*) [0x82248FB0]
QUICK_HOOKS_REST void D3DDevice_SetDepthStencilSurface_hook(u32 device, u32 surface) {
  NoteSurfaceHeader(surface);  // blur-nx (2026-11-10, port 76; its key 215: blur_renut_stack_surface_headers)
  native::SetDepthStencilSurface(native::DeviceOf(device), surface);
}

// void D3D::SetSurfaceInfo(CDevice*, D3DSurface*) [0x82248F20]
void D3D_SetSurfaceInfo_hook(u32 device, u32 surface) {
  native::SetSurfaceInfo(native::DeviceOf(device), surface);
}

// void D3DDevice_SetPredication(D3DDevice*, DWORD PredicationMask) [0x821F9A48]
QUICK_HOOKS_REST void D3DDevice_SetPredication_hook(u32 device, u32 mask) {
  native::SetPredication(native::DeviceOf(device), mask);
}

// void D3DDevice_SetCommandBufferPredication(D3DDevice*, DWORD TilePredication,
//     DWORD RunPredication) [0x826411C0]
void D3DDevice_SetCommandBufferPredication_hook(u32 device, u32 tile_predication,
                                                u32 run_predication) {
  native::SetCommandBufferPredication(native::DeviceOf(device), tile_predication,
                                      run_predication);
}

// void D3DDevice_SetShaderGPRAllocation(D3DDevice*, DWORD Flags,
//     DWORD VertexShaderCount, DWORD PixelShaderCount) [0x821EFD38]
void D3DDevice_SetShaderGPRAllocation_hook(u32 device, u32 flags, u32 vertex_count,
                                           u32 pixel_count) {
  native::SetShaderGPRAllocation(native::DeviceOf(device), flags, vertex_count, pixel_count);
}

// void D3D::CleanupGprAllocationSetup(CDevice*) [0x82637208]
void D3D_CleanupGprAllocationSetup_hook(u32 device) {
  native::CleanupGprAllocationSetup(native::DeviceOf(device));
}

// void D3DDevice_SetScreenExtentQueryMode(D3DDevice*, D3DSCREENEXTENTQUERYMODE)
// [0x826414C0]
void D3DDevice_SetScreenExtentQueryMode_hook(u32 device, u32 mode) {
  native::SetScreenExtentQueryMode(native::DeviceOf(device), mode);
}

// void D3DDevice_UnsetAll(D3DDevice*) [0x82634C10]
void D3DDevice_UnsetAll_hook(u32 device) {
  native::UnsetAll(native::DeviceOf(device));
}

// void D3D::ResetAllState(CDevice*, BOOL) [0x82255C98]
void D3D_ResetAllState_hook(u32 device, u32 /*skip_packets*/) {
  native::ResetAllState(native::DeviceOf(device));
}

// void D3D::InvalidateConstants(D3DDevice*) [0x82634B90]
void D3D_InvalidateConstants_hook(u32 device) {
  native::InvalidateConstants(native::DeviceOf(device));
}

// void D3DDevice_BlockUntilIdle(D3DDevice*) [0x82640010] (IDA: the second
// D3D::InvalidateConstants): waits for the device's current fence (N&B calls
// it before releasing a device).
void D3DDevice_BlockUntilIdle_hook(u32 device) {
  native::InvalidateConstantsAndWait(native::DeviceOf(device));
}

} // namespace

// blur-nx (2026-11-10/11, port 76; its key 213: blur_renut_occlusion_queries): D3DQuery_GetData's answer. Renut runs no
// GPU packets, so the counts an occlusion query waits for never come: under Renut, Issue(END) leaves the sample blocks
// as they were (zeros, then whatever the memory held) and GetData said "not ready" to every query for ever, so whatever
// a game hides by a query was never drawn (Blur's light glows, the tail lights' red glow). AnswerOcclusionQuery, called
// before the game's own GetData runs, writes into every block of an issued occlusion query what the reference's GPU
// writes at the ZPASS event (the SDK's command_processor.cpp, ExecutePacketType3_EVENT_WRITE_ZPD): the block zeroed,
// Total_A and ZPass_A = 1000 samples passed (little-endian, as the GPU writes them), and clears the issue's fence word,
// which GetData compares with the GPU's read pointer: the counts are in.
// The query object as XDK 2.0.11164's GetData reads it (blur-nx, sub_8224CD70; D3DQuery_Issue is sub_8224CAE8, the two
// functions holding the 0xFFFFFEED sentinel): type 9 (occlusion) at +4, issued (bit 0x40) in the byte at +20, the fence
// at +24, up to 30 sample-block pointers from +28 and their number at +148, 64-byte blocks (END counts at +0, BEGIN at
// +32). A game at another XDK checks its own GetData against this before it registers it.
// Port 2021: XDK 2.0.5632's object marks an issued query elsewhere (occlusion_count_rule.h QueryForm): a game of that XDK
// registers RENUT_D3DQUERY_GETDATA_HOOK_5632 instead (Juiced 2: sub_82394C98).
// Not hooked in the base: Beautiful Katamari's XDK 2.0.5632 image links no D3DQuery_Issue / GetData (no instruction or
// data word of it holds 0xFFFFFEED). A game whose image has GetData adds RENUT_D3DQUERY_GETDATA_HOOK(sub_<address>) to
// the hook list below (or calls AnswerOcclusionQuery from a GetData hook of its own), and runs post-codegen again
// (tools/post_codegen.py: direct_calls.py --redo) so GetData's callers go through the hooked entry.
namespace renut::gpu::native {
namespace {
constexpr u32 kQueryFakeSamples = 1000;  // the SDK's query_occlusion_fake_sample_count
u32 QueryBe(const u8 *p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]); }
void QueryLe(u8 *p, u32 v) {
  p[0] = u8(v);
  p[1] = u8(v >> 8);
  p[2] = u8(v >> 16);
  p[3] = u8(v >> 24);
}
}  // namespace

// blur-nx (2026-11-11, port 76; its key 213): a query block's physical address as the game's GetData forms it from a
// pointer at query +28: (p & 0x1FFFFFFF) + (((p >> 20) + 0x200) & 0x1000), read through the 0xC0000000 mapping. A
// pointer in the 0xE0000000 range (Blur's blocks: E6D8DFC0) is a page further on (the console's 4 KB offset of that
// range). Answers written at the pointer's own page were never read: GetData read the sentinel there and said not ready.
u32 QueryBlockPhysical(u32 p) { return (p & 0x1FFFFFFFu) + ((((p >> 20) + 0x200u) & 0x1000u)); }

// Port 395 (Gears-NX, StevensND/Gears-NX 1.0.0, 2026-11-20; renut_occlusion_real, off): real occlusion queries. A game
// that culls by occlusion queries (Gears' UE3 culls nearly everything it draws by them) read "1000 samples passed" for
// every one, so nothing behind a wall was ever culled. With this on (deko3d), the game's D3DQuery_Issue (a port's
// RENUT_D3DQUERY_ISSUE_HOOK) puts a samples-passed report of the GPU (DkCounter_SamplesPassed) into the render
// thread's stream at BEGIN and END, in order with the draws, into a ring of report pairs; AnswerOcclusionQuery (the
// port's RENUT_D3DQUERY_GETDATA_HOOK, blur_renut_occlusion_queries on) answers END minus BEGIN once the GPU has written
// both (each report's timestamp word, zeroed when its pair is handed out, no longer 0), and 1000 until then, as before:
// never a wait (UE3 spins on GetData until it is ready, so a query the GPU has not run yet reads visible instead of
// stalling the game on the GPU). Gears' console: 442,000 -> 317,000-335,000 draws a 10 s, GPU 28.5 -> 24.1 ms, render
// thread 23.2 -> 16.4 ms, 23 -> 26-27 fps; a picture change only in that culled primitives are not drawn, as on the 360.
// The query object's layout (the type at +4, the issued state, the fence, the blocks and their count) is the XDK's:
// this file's is Blur's XDK; Gears' 2.0.3529 had to change AnswerOcclusionQuery's offsets (its docs/gears-notes.md).
REXCVAR_DEFINE_BOOL(renut_occlusion_real, false, "Banjo/Renut",
                    "deko3d, with blur_renut_occlusion_queries and a port's D3DQuery_Issue and GetData hooks: occlusion "
                    "queries answered with the GPU's real count of samples passed when it is in by the time the game "
                    "asks (visible until then): primitives behind walls culled as on the 360 (Gears-NX: 23 -> 26-27 "
                    "fps). false: every query reads 1000 samples passed, as before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Port 1089 (clos2-nx's renut_occlusion_guest_samples in OcclusionSamples, BAO-NX's memo; 2026-12-26; reworked).
// (a) OcclusionSamples gave the host's samples where OcclusionLatest gave the guest's: with MSAA or a render scale the
// count was that many times too high, and a game that takes a ratio of it (a lens flare's strength) drew it wrong.
// (b) An answer read a pair's reports from CPU-uncached memory up to six times, and UE3 asks for each query about four
// times (115,000 answers for 28,071 pairs in one of BAO-NX's windows): a pair's answer is kept from its first, and a pair
// not in yet costs one read (its END report's timestamp).
REXCVAR_DEFINE_BOOL(renut_occlusion_guest_samples, true, "Renut",
                    "renut_occlusion_real: a query's count is given in the guest's samples (the host's divided by the "
                    "render scale squared and the extra MSAA samples), as on the 360 (clos2-nx). false: the host's, as "
                    "before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(renut_occlusion_memo, true, "Renut",
                    "renut_occlusion_real: a query's answer is kept once the GPU's count is in, instead of read again "
                    "from uncached memory each time the game asks (the same answer; BAO-NX). false: read every time")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
// Port 1090 (clos2-nx, 2026-12-26; its default there: on): a query whose count is not in yet is answered with the newest
// count of the same query object that is, not with "1000 samples passed": Castlevania's flares flashed through the walls
// for the frame or two the GPU is behind. OFF by default: it holds only where a query object always asks about the same
// thing. Unreal hands its query objects round a pool, so an older count there is another primitive's, and one seen now
// would stay culled for a frame.
REXCVAR_DEFINE_BOOL(renut_occlusion_last_known, false, "Renut",
                    "renut_occlusion_real: a query whose count is not in yet is answered with the last count the same "
                    "query object had, not as visible (clos2-nx: no light flashing through walls). Off by default: a "
                    "game that reuses its query objects for other things (Unreal's pool) would read another object's "
                    "count and hide something in view for a frame")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
// Port 1091 (Enslaved-NX, 2026-12-26; reworked): the console's GetData lets the game wait for the GPU's count. Here a
// count not in yet reads visible, and in Enslaved's heavy views the counts always came after the question, so nothing was
// culled just where it matters. With a bound on the wait, and kicks that let the GPU work beside the CPU
// (renut_kick_draws, backend/queued.cpp), 1,760 -> 948 draws and 22.9 -> 27.9 fps on its console. Off by default: it is
// timing, and only a game whose reports are submitted by the time it asks gains; the wait stops itself where they are not
// (gpu/occlusion_count_rule.h OcclusionWaitBudget).
REXCVAR_DEFINE_INT32(renut_occlusion_wait_us, 0, "Renut",
                     "renut_occlusion_real: how long all of a frame's occlusion answers together may wait for the GPU's "
                     "counts, in microseconds (Enslaved-NX: 60000, with renut_kick_draws 300); past it a query reads "
                     "visible. 0: never wait. Off by default: timing, per game")
    .range(0, 100000)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
constexpr u32 kOcclusionPairs = 4096;  // ~100 queries a frame: a pair is handed out again ~40 frames later
// Port 550 (fnxf_xiii-2, renut_edram_stencil): report pairs of the renderer's own draws inside an open query, after the
// query pairs in the same pool (OcclusionExcludeBeginLocked); a query pair keeps up to kExclusionsPerPair of them.
constexpr u32 kExcludePairs = 1024, kExclusionsPerPair = 4;  // (port 1988: up to four a query, for as long as its answer is out)
std::unique_ptr<plume::RenderQueryPool> g_occlusion_pool;           // render thread
std::atomic<const volatile uint64_t *> g_occlusion_words{nullptr};  // its memory (CPU uncached), 2 words a report
std::atomic<bool> g_occlusion_pool_asked{false};
std::mutex g_occlusion_mutex;
struct OcclusionPair {
  u32 pair = 0;
  bool ended = false;
  // pgr3-nx (2026-12-01, OcclusionLatest): the ended pairs this query object had before, newest first. A game that
  // issues the same query every frame and reads it before issuing it again (PGR3's sun glare) would never find its
  // newest pair in: under Renut the render thread and the GPU run a frame or two behind the game.
  u32 older[3] = {};
  u32 older_count = 0;
  uint64_t begun_ns = 0;  // pgr3-nx: when the newest pair's BEGIN was issued (steady clock), for OcclusionLatest
  u32 serial = 0;  // port 1089: this BEGIN's number
};
std::unordered_map<u32, OcclusionPair> g_occlusion_queries;  // by query object; g_occlusion_mutex
u32 g_occlusion_next = 0;
std::atomic<uint64_t> g_occlusion_counts[4];  // answered with a count above 0, with 0, not in yet, without a pair
// pgr3-nx (2026-12-01): host samples per guest sample of each pair's draws (the render thread's
// g_occlusion_draw_ratio at its END; 0: no draw between, taken as 1).
std::atomic<float> g_occlusion_ratio[kOcclusionPairs];
std::atomic<uint64_t> g_occlusion_memo[kOcclusionPairs];  // port 1089: OcclusionMemo of the pair's last answered BEGIN
// Port 550: each query pair's exclusions (the renderer's own draws while it was open: the numbers of their exclusion pairs);
// g_occlusion_mutex. Render thread: the open pair and the exclusion pairs' ring.
struct OcclusionExclusions {
  u32 number[kExclusionsPerPair] = {};
  u32 count = 0;
};
OcclusionExclusions g_occlusion_excl[kOcclusionPairs];
u32 g_occlusion_open_pair = UINT32_MAX;
OcclusionOwnPairs<kExcludePairs> g_occlusion_excl_pairs;
int64_t g_occlusion_excl_pending = -1;  // the number of the exclusion pair begun and not ended (-1: none)
}  // namespace
bool g_occlusion_query_open = false;  // render thread: between a BEGIN and its END (draw.cpp keeps such draws)
float g_occlusion_draw_ratio = 0.0f;  // render thread: render/draw.cpp's draws inside a query (pgr3-nx, port 1250)

bool RealOcclusionOn() {
#if defined(PLUME_DEKO3D)
  static std::atomic<int8_t> on_slot{0};  // port 1178
  const bool on = ::rex::LatchedFlag(on_slot, [] {
    return REXCVAR_GET(renut_occlusion_real) && IsDeko3D() && banjo::renut_gpu::OcclusionQueriesOn();
  });
  return on;
#else
  return false;
#endif
}

namespace {
void OcclusionReportLocked(u32 index) {
#if defined(PLUME_DEKO3D)
  VideoState &s = State();
  // Through the record wrapper: with the deko3d command stage (port 251) the list is the stage's proxy (plume's own call
  // on it aborted deko3d at the first query in Gears-NX).
  if (s.command_list && g_occlusion_pool)
    banjo::renut_gpu::record::ReportCounter(s.command_list, g_occlusion_pool.get(), index, 2);  // DkCounter_SamplesPassed
#else
  (void)index;
#endif
}
}  // namespace

// ac1-nx (2026-12-23, renut_occlusion_real): queries issued while a command buffer records. Assassin's Creed draws its
// depth pass on its job threads with a query around every object (about 1,000 a frame) and, recording the main pass,
// skips each object whose samples passed are at most 5 % of its total (sub_82136E80). The marks are recorded beside the
// buffer's ops (guest/command_buffers.cpp query_marks) and become reports when the buffer is replayed: here, on the
// render thread, a ring of reports of their own. Neighbouring objects share one (an END and the BEGIN right after it
// count the same), so a frame takes about one report an object.
// The console waits for the GPU and reads the same frame's count; here the answer is a frame or two old, the newest pair
// the GPU has written, none from more than kRecMaxAge frames ago (an object that was out of view starts visible). The
// query objects go round: the same one belongs to another object in the next frame (the first try kept the counts by
// query, and the ground took a hidden object's). So the counts are kept by the game's object, which sub_8282D4E0 (the
// lookup of an object's query, right before each Issue and GetData) names: tools/ac1_query_object.py. Only a count of 0 hides: the host counts no total, so an object
// with a few visible samples, which the console drops under 5 %, stays drawn. Never a wait.
namespace {
constexpr u32 kRecReports = 16384, kRecMaxAge = 4;
// ac1-nx (2026-12-26): the pairs of report serials (ring place: % kRecReports) by the game's object. ac1_query_table.h.
QueryTable<13, kRecMaxAge> g_rec_table;
uint32_t g_rec_no_place = 0;  // render thread: pairs that found no place in it
struct RecIssued {  // the census's: when a sampled query was issued last
  std::atomic<u32> object{0};
  std::atomic<uint64_t> ns{0};
};
RecIssued g_rec_issued[256];
RecIssued &RecIssuedOf(u32 query) { return g_rec_issued[(query >> 10 ^ query >> 18) & 255]; }
std::unique_ptr<plume::RenderQueryPool> g_rec_pool;           // render thread
std::atomic<const volatile uint64_t *> g_rec_words{nullptr};  // 2 words a report: the count, the timestamp
std::atomic<uint64_t> g_rec_serial{1}, g_rec_frame{0};
uint64_t g_rec_last = 0, g_rec_begin = 0;  // render thread: the last report; the open query's BEGIN report
u32 g_rec_open = 0;                        // render thread: the open query
// The census: hidden, visible, not in yet, never replayed or too old, nothing drawn in it; reports made and shared.
std::atomic<uint64_t> g_rec_counts[5], g_rec_made{0}, g_rec_shared{0}, g_rec_age_ns{0}, g_rec_age_n{0};
std::atomic<uint64_t> g_rec_diag_from{~uint64_t(0)};  // renut_occlusion_diag: from the scene's 200000th answer on
uint64_t RecNow() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch()).count());
}
bool RecSampled(u32 query) { return ((query >> 4) & 63) == 0; }

// ac1-nx (2026-12-27): the glows' counts (sub_827D4520 / sub_827D45A8 below).
REXCVAR_DEFINE_BOOL(ac1_real_glow_tests, true, "AC1/Enhancements",
                    "The glows of lamps and the sun ask the GPU how much of a small square at the light is not hidden and are drawn "
                    "that bright: they get the GPU's counts (needs renut_occlusion_real). false: always wholly visible (lamps shine "
                    "through walls)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(ac1_diag_nothing_hidden, false, "AC1/Enhancements",
                    "Diagnostic of ac1_real_glow_tests: every object of the game counts as visible (lamps behind walls with them)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// The object whose query this thread looked up last, and where the game keeps that query (its word, bit 0 a flag).
thread_local u32 t_query_object = 0, t_query_slot = 0;
u32 QueryObjectOf(u32 query) {  // 0: not a query of an object (the sun glare's)
  const auto *word = t_query_slot ? GuestPtr<const be_u32>(t_query_slot) : nullptr;
  return word && (u32(*word) & ~1u) == query ? t_query_object : 0;
}

void NoteRecordedIssue(u32 query) {  // the recording thread, a sample of the queries: for the census alone
  if (!RecSampled(query))
    return;
  RecIssued &issued = RecIssuedOf(query);
  issued.object.store(query, std::memory_order_relaxed);
  issued.ns.store(RecNow(), std::memory_order_relaxed);
}
}  // namespace

void NoteQueryObject(u32 object, u32 slot) {
  t_query_object = object;
  t_query_slot = slot;
}

// ac1-nx (2026-12-27): a glow (sub_827C1F18, the sun's: sub_827BB930 / sub_827BBC70) draws a small square twice a frame, each in a
// query: against everything (the total) and against the scene's depth, then its light with no depth test at all, as bright as
// last frame's second count over its first. Every answer was 1000, so each lamp behind a wall shone through it. A query
// comes out of a pool, but the place the glow keeps it in ('place': two for each count, used in turn) is its own: the counts
// are kept by that. sub_827D4520 takes a query out of the pool, puts its entry in the place and issues BEGIN; the END that
// follows on this thread finds the place by NoteQueryObject.
void NoteGlowBegin(u32 place) {
  const auto *kept = GuestPtr<const be_u32>(place);
  const u32 entry = kept ? u32(kept[0]) : 0;
  const auto *word = entry ? GuestPtr<const be_u32>(entry) : nullptr;
  if (!word || !RealOcclusionOn() || !REXCVAR_GET(ac1_real_glow_tests)) {
    NoteQueryObject(0, 0);
    return;
  }
  const u8 *q = GuestPtr<u8>(u32(word[0]) & ~1u);
  const u32 device_va = q ? QueryBe(q) : 0;
  if (!device_va || !IsRecordingCommandBuffer(device_va)) {
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 4)
      RGPU_WARN("[ac1] a glow's query outside a recorded buffer (device {:08X}): it stays wholly visible", device_va);
    NoteQueryObject(0, 0);
    return;
  }
  NoteQueryObject(place, entry);
  RecordQueryMark(device_va, place, true);
}

void CountGlowAnswer(u32 samples) {  // two answers a glow and frame; a line now and then
  static std::atomic<uint32_t> none{0}, some{0};
  (samples ? some : none).fetch_add(1, std::memory_order_relaxed);
  static std::atomic<uint32_t> calls{0};
  if ((calls.fetch_add(1, std::memory_order_relaxed) + 1) % 5000 == 0)
    RGPU_INFO("[ac1] the glows' counts, the last 5000: {} with samples, {} with none", some.exchange(0), none.exchange(0));
}

// Before sub_827D45A8 asks for the count of the query in 'place'.
void NoteGlowQuestion(u32 place) {
  const auto *kept = GuestPtr<const be_u32>(place);
  const u32 entry = kept ? u32(kept[0]) : 0;
  const bool on = entry && RealOcclusionOn() && REXCVAR_GET(ac1_real_glow_tests);
  NoteQueryObject(on ? place : 0, on ? entry : 0);
}

// renut_occlusion_diag's: what each report was for.
struct RecMeta {
  uint64_t serial = 0, frame = 0;
  u32 buffer = 0, op = 0, query = 0;
  bool begin = false;
};
RecMeta g_rec_meta[kRecReports];
REXCVAR_DEFINE_BOOL(renut_occlusion_diag, false, "Banjo/Renut",
                    "renut_occlusion_real: log the reports around a query that says hidden while the same object had many "
                    "samples a frame or two before (the first 60)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

void OcclusionReplayMarkLocked(u32 query, bool begin, bool drawn, u32 buffer, u32 op) {
#if defined(PLUME_DEKO3D)
  VideoState &s = State();
  if (!g_rec_pool) {
    static bool asked = false;
    if (asked || !s.device)
      return;
    asked = true;
    g_rec_pool = s.device->createQueryPool(kRecReports);
    if (g_rec_pool)
      g_rec_words.store(plume::Deko3DQueryPoolWords(g_rec_pool.get()), std::memory_order_release);
    RGPU_INFO("[renut] recorded occlusion queries: a ring of {} reports {} (renut_occlusion_real)", kRecReports,
              g_rec_pool ? "made" : "NOT made");
  }
  auto *words = const_cast<volatile uint64_t *>(g_rec_words.load(std::memory_order_relaxed));
  if (!words || !s.command_list)
    return;
  if (drawn || !g_rec_last) {
    const uint64_t serial = g_rec_serial.load(std::memory_order_relaxed);
    const u32 at = u32(serial % kRecReports);
    words[size_t(at) * 2] = 0;
    words[size_t(at) * 2 + 1] = 0;
    g_rec_serial.store(serial + 1, std::memory_order_release);
    banjo::renut_gpu::record::ReportCounter(s.command_list, g_rec_pool.get(), at, 2);  // DkCounter_SamplesPassed
    g_rec_last = serial;
    g_rec_meta[at] = {serial, TextureFrameLocked(), buffer, op, query, begin};
    g_rec_made.fetch_add(1, std::memory_order_relaxed);
  } else {
    g_rec_shared.fetch_add(1, std::memory_order_relaxed);
  }
  if (begin) {
    g_rec_open = query;
    g_rec_begin = g_rec_last;
    g_occlusion_query_open = true;
    return;
  }
  g_occlusion_query_open = false;
  if (g_rec_open != query)
    return;
  g_rec_open = 0;
  const uint64_t frame = TextureFrameLocked();
  g_rec_frame.store(frame, std::memory_order_relaxed);
  if (query && !g_rec_table.Add(query, u32(g_rec_begin), u32(g_rec_last), u32(frame)) && g_rec_no_place++ < 4)
    RGPU_WARN("[renut] recorded occlusion queries: no place for object {:08X} (it stays visible)", query);
#else
  (void)query, (void)begin, (void)drawn, (void)buffer, (void)op;
#endif
}

namespace {
// GetData's answer for a query issued while recording: 0 hidden, else visible.
u32 RecordedOcclusionSamples(u32 query, u32 visible) {
  const QueryPairs q = query ? g_rec_table.Find(query) : QueryPairs{};
  const volatile uint64_t *words = g_rec_words.load(std::memory_order_acquire);
  const u32 frame = u32(g_rec_frame.load(std::memory_order_relaxed));
  u32 samples = visible, why = 3;
  for (u32 i = 0; words && i < q.count; ++i) {
    const QueryPair &p = q.pairs[i];
    if (int32_t(frame - p.frame) > int32_t(kRecMaxAge) ||
        u32(g_rec_serial.load(std::memory_order_acquire)) - p.begin > kRecReports - 2048)
      break;
    if (p.begin == p.end) {
      why = 4;
      break;
    }
    const volatile uint64_t *a = words + size_t(p.begin % kRecReports) * 2, *b = words + size_t(p.end % kRecReports) * 2;
    if (!b[1] || !a[1]) {
      why = 2;
      continue;
    }
    const uint64_t from = a[0], to = b[0];
    samples = to < from ? visible : u32(std::min<uint64_t>(to - from, 0xFFFFFFFFull));
    why = samples ? 1 : 0;
    static const bool diag = REXCVAR_GET(renut_occlusion_diag);
    if (diag && !samples && i + 1 < q.count && frame > g_rec_diag_from.load(std::memory_order_relaxed)) [[unlikely]] {
      static std::atomic<uint32_t> logged{0};
      const QueryPair &w = q.pairs[i + 1];
      const uint64_t was = words[size_t(w.end % kRecReports) * 2] - words[size_t(w.begin % kRecReports) * 2];
      if (was > 20000 && was < 100000000 && logged.fetch_add(1) < 60) {
        std::string line;
        const auto around = [&](const QueryPair &r) {
          for (u32 k = r.begin - 3; k <= r.end + 3; ++k) {
            const RecMeta &m = g_rec_meta[k % kRecReports];
            const volatile uint64_t *v = words + size_t(k % kRecReports) * 2;
            line += fmt::format(" [{}{} f{} b{:08X} op{} q{:08X} {} v{} t{}]", k == r.begin || k == r.end ? "*" : "", m.serial,
                                m.frame, m.buffer, m.op, m.query, m.begin ? "B" : "E", uint64_t(v[0]), uint64_t(v[1]));
          }
        };
        around(p);
        line += " || before:";
        around(w);
        RGPU_INFO("[occl diag] query {:08X}: 0 now, {} before; now frame {}:{}", query, was, frame, line);
      }
    }
    break;
  }
  if (query && RecSampled(query))
    if (const RecIssued &issued = RecIssuedOf(query); issued.object.load(std::memory_order_relaxed) == query) {
      g_rec_age_ns.fetch_add(RecNow() - issued.ns.load(std::memory_order_relaxed), std::memory_order_relaxed);
      g_rec_age_n.fetch_add(1, std::memory_order_relaxed);
    }
  // The counts: each thread's own, added up now and then (five threads went for the same two lines at every answer).
  constexpr u32 kOwn = 250;
  static thread_local u32 t_counts[5], t_calls;
  ++t_counts[why];
  if (++t_calls < kOwn) [[likely]]
    return samples;
  t_calls = 0;
  for (u32 k = 0; k < 5; ++k)
    g_rec_counts[k].fetch_add(std::exchange(t_counts[k], 0), std::memory_order_relaxed);
  static std::atomic<uint32_t> calls{0};
  const uint32_t call = calls.fetch_add(kOwn, std::memory_order_relaxed) + kOwn;
  if (call == 200000)
    g_rec_diag_from.store(frame, std::memory_order_relaxed);
  if (call % 50000 == 0) {
    const uint64_t n = g_rec_age_n.exchange(0), ns = g_rec_age_ns.exchange(0);
    RGPU_INFO("[renut] recorded occlusion queries (renut_occlusion_real), the last 50000: {} hidden, {} visible, {} not in "
              "yet, {} without a recent one, {} with nothing drawn (all three visible); {} reports, {} shared; issued "
              "{:.1f} ms before they were read", g_rec_counts[0].exchange(0), g_rec_counts[1].exchange(0),
              g_rec_counts[2].exchange(0), g_rec_counts[3].exchange(0), g_rec_counts[4].exchange(0),
              g_rec_made.exchange(0), g_rec_shared.exchange(0), n ? double(ns) / double(n) / 1e6 : 0.0);
  }
  return samples;
}
}  // namespace

// D3DQuery_Issue(query, flags), on the game's thread, after the game's own: BEGIN (flags bit 2) hands the query a pair
// and queues its first report, END (bit 1) its second; the draws between went into the stream in between (the deferred
// Begin*Vertices ones are flushed first).
void NoteOcclusionIssue(u32 query, u32 flags) {
  if (!RealOcclusionOn())
    return;
  const u8 *q = GuestPtr<u8>(query);
  if (!q || QueryBe(q + 4) != 9 || !(flags & 3))
    return;
  const u32 device_va = QueryBe(q);
  if (IsRecordingCommandBuffer(device_va)) {
    if (const u32 object = QueryObjectOf(query)) {
      if (flags & 2)
        NoteRecordedIssue(object);
      RecordQueryMark(device_va, object, (flags & 2) != 0);
    }
    return;
  }
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words) {
    if (!g_occlusion_pool_asked.exchange(true)) {
      render_thread::Queue([] {
        VideoState &s = State();
        g_occlusion_pool = s.device ? s.device->createQueryPool((kOcclusionPairs + kExcludePairs) * 2) : nullptr;
#if defined(PLUME_DEKO3D)
        if (g_occlusion_pool)
          g_occlusion_words.store(plume::Deko3DQueryPoolWords(g_occlusion_pool.get()), std::memory_order_release);
#endif
        RGPU_INFO("[renut] occlusion queries: a ring of {} report pairs {} (renut_occlusion_real)", kOcclusionPairs,
                  g_occlusion_pool ? "made" : "NOT made");
      });
    }
    return;
  }
  FlushDeferredVertices(device_va);
  u32 index;
  {
    std::lock_guard lock(g_occlusion_mutex);
    if (flags & 2) {  // BEGIN
      const u32 serial = g_occlusion_next++;
      const u32 pair = serial % kOcclusionPairs;
      auto *w = const_cast<uint64_t *>(words) + size_t(pair) * 4;  // both reports' value and timestamp words
      w[0] = w[1] = w[2] = w[3] = 0;
      OcclusionPair next{pair, false};
      next.serial = serial;  // port 1089
      next.begun_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch()).count());
      // pgr3-nx (2026-12-01): the query's earlier pairs kept, newest first (OcclusionLatest); OcclusionSamples (Gears)
      // reads only the newest, as before.
      if (const auto it = g_occlusion_queries.find(query); it != g_occlusion_queries.end()) {
        const OcclusionPair &was = it->second;
        if (was.ended)
          next.older[next.older_count++] = was.pair;
        for (u32 i = 0; i < was.older_count && next.older_count < 3; ++i)
          next.older[next.older_count++] = was.older[i];
      }
      g_occlusion_queries[query] = next;
      g_occlusion_excl[pair].count = 0;  // port 550: the pair's exclusions start again
      index = pair * 2;
    } else {  // END
      const auto it = g_occlusion_queries.find(query);
      if (it == g_occlusion_queries.end() || it->second.ended)
        return;
      it->second.ended = true;
      index = it->second.pair * 2 + 1;
    }
  }
  const bool begin = (flags & 2) != 0;
  render_thread::Queue([index, begin] {
    OcclusionReportLocked(index);
    // pgr3-nx (2026-12-01): the units of the pair's count, from the targets its draws went to (draw.cpp).
    if (begin)
      g_occlusion_draw_ratio = 0.0f;
    else
      g_occlusion_ratio[index / 2].store(g_occlusion_draw_ratio, std::memory_order_release);
    g_occlusion_query_open = begin;
    SteadyOffLocked();  // port 1600
    g_occlusion_open_pair = begin ? index / 2 : UINT32_MAX;  // port 550: the pair the renderer's own draws are taken off
  });
}

// Port 550 (fnxf_xiii-2, renut_edram_stencil; gpu/occlusion_count_rule.h): the renderer's own samples inside a query
// pair (its exclusions' report pairs); false while any of them is not written yet, or for good when one has gone to a later draw.
bool PairOwnSamples(u32 pair, const volatile uint64_t *words, uint64_t &own) {
  own = 0;
  OcclusionExclusions excl;
  {
    std::lock_guard lock(g_occlusion_mutex);
    excl = g_occlusion_excl[pair % kOcclusionPairs];
  }
  for (u32 i = 0; i < excl.count && i < kExclusionsPerPair; ++i) {
    const volatile uint64_t *w = words + size_t(kOcclusionPairs + g_occlusion_excl_pairs.Place(excl.number[i])) * 4;
    if (!w[1] || !w[3])
      return false;
    std::atomic_thread_fence(std::memory_order_acquire);  // port 1089: the counts after the timestamps
    own += OcclusionOwnSamples(w[0], w[2]);
    if (!g_occlusion_excl_pairs.Held(excl.number[i])) [[unlikely]]
      return false;
  }
  return true;
}

// Port 550 (renut_edram_stencil, render/draw.cpp EdramStencilFromColourLocked): render thread, State().mutex held. The
// renderer's own draws between these two, while a game query is open, are kept out of its count: a pair of reports of
// their own around them, taken off the query's when it is answered. Nothing while no query is open.
void OcclusionExcludeBeginLocked() {
  g_occlusion_excl_pending = -1;
  if (!RealOcclusionOn() || !g_occlusion_query_open || g_occlusion_open_pair >= kOcclusionPairs)
    return;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words)
    return;
  const u32 number = g_occlusion_excl_pairs.Take(), e = g_occlusion_excl_pairs.Place(number);
  auto *w = const_cast<uint64_t *>(words) + size_t(kOcclusionPairs + e) * 4;
  w[0] = w[1] = w[2] = w[3] = 0;
  OcclusionReportLocked((kOcclusionPairs + e) * 2);
  g_occlusion_excl_pending = int64_t(number);
}

// Port 1988: the open query can have one more pair taken off it (or there is none that counts).
bool OcclusionExcludeRoomLocked() {
  if (!RealOcclusionOn() || !g_occlusion_query_open || g_occlusion_open_pair >= kOcclusionPairs)
    return true;
  std::lock_guard lock(g_occlusion_mutex);
  return g_occlusion_excl[g_occlusion_open_pair].count < kExclusionsPerPair;
}

void OcclusionExcludeEndLocked() {
  if (g_occlusion_excl_pending < 0)
    return;
  const u32 number = u32(g_occlusion_excl_pending);
  g_occlusion_excl_pending = -1;
  OcclusionReportLocked((kOcclusionPairs + g_occlusion_excl_pairs.Place(number)) * 2 + 1);
  if (g_occlusion_open_pair >= kOcclusionPairs)
    return;
  std::lock_guard lock(g_occlusion_mutex);
  OcclusionExclusions &x = g_occlusion_excl[g_occlusion_open_pair];
  if (x.count < kExclusionsPerPair) {
    x.number[x.count++] = number;
  } else {
    static std::atomic<bool> told{false};
    if (!told.exchange(true))
      RGPU_INFO("[renut] occlusion queries: more than {} renderer draws in one query: the rest counted as the game's "
                "(renut_edram_stencil)", kExclusionsPerPair);
  }
}

// pgr3-nx (2026-12-01, the user: "please fix the sun glare"; renut_occlusion_real): the newest of a query object's
// pairs (its last BEGIN / END, then up to three before it) that the GPU has written both reports of, its count in
// guest samples (divided by g_occlusion_ratio: the render scale squared and the host's samples per pixel over the
// guest's). Unlike OcclusionSamples (Gears: the newest pair or visible), a game reading a query each frame before it
// issues it again gets a count a frame or two old.
// The answer (d3d_native.h OcclusionAnswer): kOcclusionIn with the count; kOcclusionPending while the query was issued
// under a second ago and no pair is in (a GetData hook answers "not ready", S_FALSE, as the console's D3D does while its
// GPU has not written the counts); kOcclusionNever for a query never issued (the console's GetData then sums blocks
// holding no counts: S_OK, 0 samples; PGR3's glare issues a query only after a GetData that said S_OK, so answering
// S_FALSE there stopped every glare query for good: Ryujinx run ryuglare4); kOcclusionStale when it has been pending
// for a second (a GPU that writes no reports: the hook answers as without real queries); kOcclusionOff.
int OcclusionLatest(u32 query, u32 &samples) {
  if (!RealOcclusionOn())
    return kOcclusionOff;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  if (!words)
    return kOcclusionNever;  // the pool is being made: its first query is issued after this answer
  u32 pairs[4];
  u32 count = 0;
  bool known = false;
  uint64_t begun_ns = 0;
  {
    std::lock_guard lock(g_occlusion_mutex);
    const auto it = g_occlusion_queries.find(query);
    if (it != g_occlusion_queries.end()) {
      known = true;
      begun_ns = it->second.begun_ns;
      if (it->second.ended)
        pairs[count++] = it->second.pair;
      for (u32 i = 0; i < it->second.older_count; ++i)
        pairs[count++] = it->second.older[i];
    }
  }
  bool in = false;
  for (u32 i = 0; i < count && !in; ++i) {
    const volatile uint64_t *w = words + size_t(pairs[i]) * 4;
    if (!w[1] || !w[3])
      continue;
    const uint64_t a = w[0], b = w[2];
    if (b < a)
      continue;
    uint64_t own = 0;  // port 550: the renderer's own draws inside it
    if (!PairOwnSamples(pairs[i], words, own))
      continue;
    float ratio = g_occlusion_ratio[pairs[i]].load(std::memory_order_acquire);
    if (!(ratio > 0.0f))
      ratio = 1.0f;
    samples = u32(std::min(double(OcclusionGameSamples(a, b, own)) / double(ratio) + 0.5, double(0xFFFFFFFFu)));
    g_occlusion_counts[samples ? 0 : 1].fetch_add(1, std::memory_order_relaxed);
    in = true;
  }
  int answer = kOcclusionIn;
  if (!in) {
    const uint64_t now_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch()).count());
    answer = !known ? kOcclusionNever : now_ns - begun_ns < 1'000'000'000ull ? kOcclusionPending : kOcclusionStale;
    g_occlusion_counts[answer == kOcclusionPending ? 2 : 3].fetch_add(1, std::memory_order_relaxed);
  }
  static std::atomic<uint32_t> calls{0};
  const uint32_t n = calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n <= 4 || n % 2000 == 0)
    RGPU_INFO("[renut] occlusion queries (renut_occlusion_real, OcclusionLatest), so far: {} with the GPU's count ({} "
              "of them 0 samples), {} not in yet, {} never issued or stale; this one {:08X}: {}",
              g_occlusion_counts[0].load() + g_occlusion_counts[1].load(), g_occlusion_counts[1].load(),
              g_occlusion_counts[2].load(), g_occlusion_counts[3].load(), query,
              in ? fmt::format("{} samples", samples)
                 : std::string(answer == kOcclusionPending ? "not in yet"
                               : answer == kOcclusionNever ? "never issued" : "stale"));
  return answer;
}

// Port 1089: the count of a pair whose reports are both in (the renderer's own draws off, in the guest's samples); false
// while they are not, or when the counter went back. The END report's timestamp is read first: the reports lie in memory
// the CPU reads uncached, and most questions asked too early end there. The fence keeps the counts from being read ahead
// of the timestamps that say they are written.
bool OcclusionPairCount(const volatile uint64_t *words, u32 pair, u32 &samples, bool &in) {
  static const bool guest = REXCVAR_GET(renut_occlusion_guest_samples);
  const volatile uint64_t *w = words + size_t(pair) * 4;
  uint64_t own = 0;  // port 550: the renderer's own draws inside it
  in = w[3] && w[1] && PairOwnSamples(pair, words, own);
  if (!in)
    return false;
  std::atomic_thread_fence(std::memory_order_acquire);
  const uint64_t a = w[0], b = w[2];
  if (b < a)
    return false;
  samples = OcclusionGuestCount(OcclusionGameSamples(a, b, own),
                                guest ? g_occlusion_ratio[pair].load(std::memory_order_acquire) : 1.0f);
  return true;
}

// Port 1091 (renut_occlusion_wait_us): waits for a pair's two reports within the burst's budget. The game's thread that asks. The burst's first wait asks for a kick, as the reports may still sit in the open list.
void OcclusionWaitIn(const volatile uint64_t *w, u32 device_va) {
  static const int64_t budget_us = REXCVAR_GET(renut_occlusion_wait_us);
  if (!budget_us || (w[3] && w[1]))
    return;
  const auto now = [] {
    return int64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now().time_since_epoch()).count());
  };
  thread_local OcclusionWaitBudget budget;
  thread_local uint64_t bursts = 0, waited_us = 0, late = 0;
  budget.budget_us = budget_us;
  const int64_t start = now();
  bool first = false;
  const int64_t may = budget.Ask(start, first);
  if (first && ++bursts % 600 == 0)
    RGPU_INFO("[renut] renut_occlusion_wait_us: {} bursts of answers so far, {:.2f} ms waited in each, {} waits in vain",
              bursts, double(waited_us) / 1000.0 / double(bursts), late);
  if (!may)
    return;
  if (first) {
    FlushDeferredVertices(device_va);
    banjo::renut_gpu::checks::QueueKickFlush();
  }
  bool in = false;
  int64_t us = 0;
  while (us < may) {
    std::this_thread::sleep_for(std::chrono::microseconds(50));
    us = now() - start;
    if (w[3] && w[1]) {
      in = true;
      break;
    }
  }
  budget.Waited(start + us, us, in);
  waited_us += uint64_t(us);
  late += in ? 0 : 1;
}

// The samples GetData reads for an issued query: the GPU's count once both reports are in, else the fallback.
u32 OcclusionSamples(u32 query, u32 fallback) {
  if (!RealOcclusionOn())
    return fallback;
  const volatile uint64_t *words = g_occlusion_words.load(std::memory_order_acquire);
  static const bool memo_on = REXCVAR_GET(renut_occlusion_memo);              // port 1089
  static const bool last_known = REXCVAR_GET(renut_occlusion_last_known);    // port 1090
  OcclusionPair q;
  bool have = false;
  {
    std::lock_guard lock(g_occlusion_mutex);
    const auto it = g_occlusion_queries.find(query);
    if (it != g_occlusion_queries.end() && it->second.ended) {
      q = it->second;
      have = true;
    }
  }
  u32 samples = fallback;
  if (!have || !words) {
    g_occlusion_counts[3].fetch_add(1, std::memory_order_relaxed);
  } else if (u32 kept = 0; memo_on && OcclusionMemoOf(g_occlusion_memo[q.pair].load(std::memory_order_relaxed), q.serial, kept)) {
    samples = kept;  // port 1089: answered before
    g_occlusion_counts[samples ? 0 : 1].fetch_add(1, std::memory_order_relaxed);
  } else {
    OcclusionWaitIn(words + size_t(q.pair) * 4, QueryBe(GuestPtr<const u8>(query)));  // port 1091 (0: no wait)
    bool in = false;
    if (OcclusionPairCount(words, q.pair, samples, in) && memo_on)
      g_occlusion_memo[q.pair].store(OcclusionMemo(q.serial, samples), std::memory_order_relaxed);
    if (in) {
      g_occlusion_counts[samples ? 0 : 1].fetch_add(1, std::memory_order_relaxed);
    } else {
      g_occlusion_counts[2].fetch_add(1, std::memory_order_relaxed);
      for (u32 i = 0; last_known && !in && i < q.older_count; ++i)  // port 1090: the newest that is in
        OcclusionPairCount(words, q.older[i], samples, in);
    }
  }
  static std::atomic<uint32_t> calls{0};
  if ((calls.fetch_add(1, std::memory_order_relaxed) + 1) % 5000 == 0)
    RGPU_INFO("[renut] occlusion queries (renut_occlusion_real), so far: {} answered with the GPU's count ({} of them 0 "
              "samples: culled), {} not in yet (visible), {} without a pair (visible)",
              g_occlusion_counts[0].load() + g_occlusion_counts[1].load(), g_occlusion_counts[1].load(),
              g_occlusion_counts[2].load(), g_occlusion_counts[3].load());
  return samples;
}

bool AnswerOcclusionQuery(u32 query, u32 size, QueryForm form) {
  if (!banjo::renut_gpu::OcclusionQueriesOn())
    return false;
  u8 *q = GuestPtr<u8>(query);
  if (!q || QueryBe(q + 4) != 9 || !QueryIssued(q, form))
    return false;
  const u32 blocks = std::min<u32>(QueryBe(q + 148), 30);
  // Port 395 (Gears-NX): the GPU's count in the first block and 0 in the rest with renut_occlusion_real; off, 1000 in
  // every block, as before.
  const bool real = RealOcclusionOn();
  // ac1-nx (2026-12-23): the 16-byte form (sub_827D4650) is the main pass's test of an object's own query. The 4-byte form
  // (sub_827D45A8) is the glows', whose queries are pooled. 2026-12-27: counted by the glow's place (NoteGlowQuestion); 0, no
  // light, while there is no count yet, as the game takes a glow's first frame (nothing in the place).
  const u32 object = real ? QueryObjectOf(query) : 0;
  u32 samples = !real ? kQueryFakeSamples
                : size == 16 ? RecordedOcclusionSamples(object, kQueryFakeSamples)
                : object     ? RecordedOcclusionSamples(object, g_rec_words.load(std::memory_order_relaxed) ? 0 : kQueryFakeSamples)
                             : kQueryFakeSamples;
  if (object && size == 4)
    CountGlowAnswer(samples);
  bool answered = false;
  for (u32 i = 0; i < blocks; ++i) {
    const u32 pointer = QueryBe(q + 28 + 4 * i);
    if (!pointer)
      continue;
    // Every issued query, not only blocks holding the sentinel (under Renut they hold zeros or leftover memory): the
    // reference's answer for every query is 1000 passed.
    u8 *block = GuestPhysicalPtr<u8>(QueryBlockPhysical(pointer));
    std::memset(block, 0, 64);
    QueryLe(block + 0, samples);   // Total_A
    QueryLe(block + 16, samples);  // ZPass_A
    if (real)
      samples = 0;  // port 395: the later blocks add nothing (the count is the first block's)
    answered = true;
  }
  if (answered) {
    std::memset(q + 24, 0, 4);
    static uint32_t logged = 0;
    if (logged++ < 4)
      RGPU_INFO("[renut] occlusion query {:08X}: {} block(s) answered with {} samples passed, as the reference's GPU "
                "does (blur_renut_occlusion_queries)", query, blocks, kQueryFakeSamples);
  }
  return answered;
}

// ac1-nx (2026-12-22): the game's own GetData adds the blocks up and then, on a device without hardware (Flags1 bit 2,
// as Renut's is), puts 1 over the samples passed. "Not 0" was enough for the earlier games; this one divides the samples
// passed by the total and hides what is under 5 %, so nothing of its main pass was drawn. The blocks' sum goes back.
void KeepOcclusionAnswer(u32 query, u32 data) {
  const u8 *q = GuestPtr<const u8>(query);
  auto *out = GuestPtr<be_u32>(data);
  if (!q || !out)
    return;
  u32 passed = 0;
  for (u32 i = 0, blocks = std::min<u32>(QueryBe(q + 148), 30); i < blocks; ++i) {
    if (const u32 pointer = QueryBe(q + 28 + 4 * i)) {
      const u8 *block = GuestPhysicalPtr<const u8>(QueryBlockPhysical(pointer));
      u32 zpass_a;
      std::memcpy(&zpass_a, block + 16, 4);  // little endian, as QueryLe wrote it
      passed += zpass_a;
    }
  }
  out[0] = passed;
}

// ac1-nx (2026-12-26, ac1_query_direct): both of the above and the game's GetData (0x82152188) between them in one: an ended query of an
// object, asked for its four words (sub_827D4650), whose blocks are the answer and zeros. What the game's function leaves then: the
// samples at + 0 and + 12, zeros between; the query's fence word 0, bit 7 at + 20; and it returns 0. The blocks are not written:
// nothing else reads them, and every question that comes this other way writes them first.
bool AnswerOcclusionQueryNow(u32 query, u32 data, u32 size) {
  if (size != 16 || !RealOcclusionOn())
    return false;
  u8 *q = GuestPtr<u8>(query);
  auto *out = GuestPtr<be_u32>(data);
  if (!q || !out || QueryBe(q + 4) != 9 || q[16] != 1)
    return false;
  const u32 blocks = QueryBe(q + 148);
  if (blocks - 1 >= 30)
    return false;
  for (u32 i = 0; i < blocks; ++i)
    if (!QueryBe(q + 28 + 4 * i))
      return false;
  u32 samples = RecordedOcclusionSamples(QueryObjectOf(query), kQueryFakeSamples);
  if (!samples && REXCVAR_GET(ac1_diag_nothing_hidden)) [[unlikely]]
    samples = kQueryFakeSamples;
  out[1] = out[2] = 0;
  out[0] = out[3] = samples;
  std::memset(q + 24, 0, 4);
  q[20] |= 0x80;
  return true;
}

// Port 1092 (Street12-NX, 2026-12-26; hardened): the XDK's occlusion query batches (resource type 12,
// D3DDevice_CreateOcclusionQueryBatch). The object keeps the number of queries at +24, the records of a query at +28, their
// bytes together at +32 (32 a record), the records issued at +36 and the data at +40, which it fills with 0xFFFFFEED; the
// batch's GetData locks the data and waits until the last issued record no longer holds that, which only the GPU's ZPASS
// events write: under Renut it waited for ever, and FIFA Street's loading of a match hung with it. As
// AnswerOcclusionQuery, called before the game's own GetData: each issued record that still holds the sentinel is zeroed
// and gets Total_A (+0) and ZPass_A (+16), little-endian, as the reference's GPU answers one (1000 samples each). A game
// takes the difference of two records, so every query then reads 0 samples; renut_occlusion_query_batches = 2 counts up by
// 1000 a record instead (every query seen) for a game that hides what a batch says is covered. Guarded: the type, the
// stride a whole number of records and at most 64 KB, at most 65,536 records, the data all in guest memory.
REXCVAR_DEFINE_INT32(renut_occlusion_query_batches, 1, "Renut",
                     "Answers to the XDK's occlusion query batches in a port that hooks their GetData "
                     "(RENUT_D3D_OCCLUSION_BATCH_GETDATA; without them it waits for ever, Street12-NX): 1 the "
                     "reference GPU's (1000 samples in each record), 2 a count rising by 1000 a record (every query "
                     "seen). 0: none, as before")
    .range(0, 2)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
[[maybe_unused]] void AnswerOcclusionQueryBatch(u32 batch) {
  static const int mode = REXCVAR_GET(renut_occlusion_query_batches);
  const u8 *b = mode ? GuestPtr<const u8>(batch) : nullptr;
  if (!b || (QueryBe(b) & 0xF) != 12)
    return;
  const u32 stride = QueryBe(b + 32), issued = QueryBe(b + 36), data_va = QueryBe(b + 40);
  if (!data_va || !stride || stride % kOcclusionRecordBytes || stride > 0x10000 || !issued || issued > 0x10000)
    return;
  const uint64_t bytes = uint64_t(stride) * issued;
  u8 *data = GuestPtr<u8>(data_va);
  if (!data || bytes > 0x10000000u || uint64_t(data_va) + bytes > 0xFFFFFFFFull)
    return;
  const u32 answered = AnswerOcclusionRecords(data, u32(bytes / kOcclusionRecordBytes), kQueryFakeSamples, mode == 2);
  static uint32_t logged = 0;
  if (answered && logged++ < 4)
    RGPU_INFO("[renut] occlusion query batch {:08X}: {} record(s) answered (renut_occlusion_query_batches = {})", batch,
              answered, mode);
}
}  // namespace renut::gpu::native

REXCVAR_DEFINE_INT32(ac1_query_direct, 1, "AC1/Enhancements",
                     "The game's question what the GPU counted of an object (renut_occlusion_real) is answered at once, without its own "
                     "function between two halves of ours; the same answer. 0: as before. 2: both ways at every question, compared and "
                     "logged (a diagnostic)")
    .range(0, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REX_EXTERN(__imp__sub_82152188);
REX_EXTERN(__imp__sub_82151F00);
REX_EXTERN(__imp__sub_827D4520);
REX_EXTERN(__imp__sub_827D45A8);
namespace {
void Ac1QueryGetData(PPCContext &ctx, u8 *base) {
  const u32 query = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
  const int32_t direct = REXCVAR_GET(ac1_query_direct);
  if (direct == 1 && ::renut::gpu::native::AnswerOcclusionQueryNow(query, data, size)) {
    ctx.r3.u64 = 0;
    return;
  }
  u8 now[16], fence[8];
  const bool compare = direct == 2 && ::renut::gpu::native::AnswerOcclusionQueryNow(query, data, size);
  if (compare) {
    std::memcpy(now, GuestPtr<u8>(data), 16);
    std::memcpy(fence, GuestPtr<u8>(query + 20), 8);
  }
  const bool answered = ::renut::gpu::native::AnswerOcclusionQuery(query, size, ::renut::gpu::QueryForm::kByteAt16);  // (XDK 2.0.6274: 1 ended, 2 begun)
  __imp__sub_82152188(ctx, base);
  if (answered && ctx.r3.u32 == 0)
    ::renut::gpu::native::KeepOcclusionAnswer(query, data);
  if (compare) {
    // (A pair of the GPU's may have come in between the two: other samples alone are no fault.)
    static std::atomic<u32> asked{0}, samples{0}, wrong{0};
    const u8 *was = GuestPtr<u8>(data);
    const bool same = ctx.r3.u32 == 0 && std::memcmp(now + 4, was + 4, 8) == 0 && std::memcmp(was, was + 12, 4) == 0 &&
                      std::memcmp(now, now + 12, 4) == 0 && std::memcmp(fence, GuestPtr<u8>(query + 20), 8) == 0;
    wrong += !same;
    samples += std::memcmp(now, was, 4) != 0;
    if (const u32 n = ++asked; n % 50000 == 0 || (!same && wrong < 8))
      RGPU_INFO("[ac1] questions answered both ways: {}, {} with other samples, {} different otherwise", n, samples.load(), wrong.load());
  }
}
}  // namespace

// Port 1092: the batch's GetData at the game's own address (FIFA Street: 82703DA0 in its module, XDK 2.0.20764): the
// records answered, then the game's own. The batch comes first; the other registers go through as they are. The base
// registers none; two lines here, the second written out in full (the post-codegen tools find hooks by their text):
//   RENUT_D3D_OCCLUSION_BATCH_GETDATA(sub_XXXXXXXX)
//   BANJO_RENUT_HOOK(sub_XXXXXXXX, renut_batch_get_data_sub_XXXXXXXX);
#define RENUT_D3D_OCCLUSION_BATCH_GETDATA(subroutine)                                                             \
  REX_IMPORT(__imp__##subroutine, renut_batch_get_data_original_##subroutine, u32(u32, u32, u32, u32, u32, u32)); \
  static u32 renut_batch_get_data_##subroutine(u32 batch, u32 a, u32 b, u32 c, u32 d, u32 e) {                    \
    ::renut::gpu::native::AnswerOcclusionQueryBatch(batch);                                                       \
    return renut_batch_get_data_original_##subroutine(batch, a, b, c, d, e);                                      \
  }

// blur-nx (2026-11-10/11, port 76; its key 213): D3DQuery_GetData(query, data, size, flags) at the game's own address:
// the answer above, then the game's GetData (its __imp__), whose result the game gets. Under the emulated renderer the
// game's GetData alone (BANJO_RENUT_HOOK). One line in the hook list: RENUT_D3DQUERY_GETDATA_HOOK(sub_8224CD70);
// (blur-nx's address; the base registers none, see AnswerOcclusionQuery). Port 2021: _5632 for a game of XDK 2.0.5632, whose
// query object marks an issued query in another byte.
#define RENUT_D3DQUERY_GETDATA_FORM(subroutine, form)                                                             \
  REX_IMPORT(__imp__##subroutine, renut_query_get_data_original_##subroutine, u32(u32, u32, u32, u32));          \
  static u32 renut_query_get_data_##subroutine(u32 query, u32 data, u32 size, u32 flags) {                        \
    const bool answered = ::renut::gpu::native::AnswerOcclusionQuery(query, size, ::renut::gpu::QueryForm::form); \
    const u32 result = renut_query_get_data_original_##subroutine(query, data, size, flags);                      \
    if (answered && !result)                                                                                      \
      ::renut::gpu::native::KeepOcclusionAnswer(query, data);                                                     \
    return result;                                                                                                \
  }                                                                                                               \
  BANJO_RENUT_HOOK(subroutine, renut_query_get_data_##subroutine)
#define RENUT_D3DQUERY_GETDATA_HOOK(subroutine) RENUT_D3DQUERY_GETDATA_FORM(subroutine, kBitAt20)
#define RENUT_D3DQUERY_GETDATA_HOOK_5632(subroutine) RENUT_D3DQUERY_GETDATA_FORM(subroutine, kByteAt16)

// Port 395 (Gears-NX; renut_occlusion_real): a port's D3DQuery_Issue (the device at query +0, flags bit 2 BEGIN, bit 1
// END), the game's own first, then the query's report into the render thread's stream. One line in the hook list:
// RENUT_D3DQUERY_ISSUE_HOOK(sub_82242AC0); (Gears' address; the base registers none).
#define RENUT_D3DQUERY_ISSUE_HOOK(subroutine)                                                                     \
  REX_IMPORT(__imp__##subroutine, renut_query_issue_original_##subroutine, void(u32, u32));                       \
  static void renut_query_issue_##subroutine(u32 query, u32 flags) {                                              \
    renut_query_issue_original_##subroutine(query, flags);                                                        \
    ::renut::gpu::native::NoteOcclusionIssue(query, flags);                                                       \
  }                                                                                                               \
  BANJO_RENUT_HOOK(subroutine, renut_query_issue_##subroutine)

// Port 629 (nier-nx dc28b744, 2026-12-08; LoLrD/nier-nx): the XDK's D3DDevice_GpuLoadShaderConstantF4Pointer(device,
// pixel, start, count, constant buffer, offset in vectors) loads a shader's float constants from a constant buffer by a
// LOAD_ALU_CONSTANT packet the game's own code writes into its ring, past every SetShaderConstantF: Renut never saw them
// (NieR's sky, many of its materials and every effect pass drew with the constants before). At the game's own address the
// constants are copied from the buffer (its data address at +24, as a vertex buffer's) into the device's m_Constants and
// their groups marked in m_Pending, as SetVertexShaderConstantF / SetPixelShaderConstantF do. Hardened: at most 256
// registers, the device, the buffer and its data checked. renut_gpu_load_shader_constants = false: the game's own
// function, as before. One line in the hook list: RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK(sub_8260C7D0); (NieR's address;
// the base registers none: Katamari does not call it).
REXCVAR_DEFINE_BOOL(renut_gpu_load_shader_constants, true, "Renut",
                    "A port's D3DDevice_GpuLoadShaderConstantF4Pointer (RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK) copies "
                    "the constants into the device as SetShaderConstantF does (nier-nx). false: the game's own "
                    "function, whose ring packet Renut does not read")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace renut::gpu::native {
bool GpuLoadShaderConstantsOn() {
  static std::atomic<int8_t> on_slot{0};  // port 1178
  const bool on = ::rex::LatchedFlag(on_slot, [] { return bool(REXCVAR_GET(renut_gpu_load_shader_constants)); });
  return on;
}
void GpuLoadShaderConstantF4Pointer(u32 device_va, u32 pixel, u32 start, u32 count, u32 buffer_va, u32 offset) {
  auto *device = GuestPtr<d3d::Device>(device_va);
  const auto *buffer = GuestPtr<const be_u32>(buffer_va);
  if (!device || !buffer || !count || start >= 256)
    return;
  count = std::min(count, 256u - start);
  const u32 data_va = u32(buffer[6]) + offset * 16;
  const auto *data = GuestPtr<const u8>(data_va);
  if (!data)
    return;
  auto *registers = pixel ? device->m_Constants.PixelShaderF : device->m_Constants.VertexShaderF;
  std::memcpy(registers[start], data, size_t(count) * 16);
  const uint64_t mask = d3d::FloatConstantGroups(start, count);
  device->m_Pending[pixel ? 1 : 0] = uint64_t(device->m_Pending[pixel ? 1 : 0]) | mask;
  static uint32_t logged = 0;
  if (logged++ < 4)
    RGPU_INFO("[renut] GpuLoadShaderConstantF4Pointer: {} constants {}-{} from {:08X} (renut_gpu_load_shader_constants)",
              pixel ? "pixel" : "vertex", start, start + count - 1, data_va);
}
}  // namespace renut::gpu::native
#define RENUT_GPU_LOAD_SHADER_CONSTANTS_HOOK(subroutine)                                                           \
  REX_IMPORT(__imp__##subroutine, renut_gpu_load_constants_original_##subroutine,                                 \
             void(u32, u32, u32, u32, u32, u32));                                                                \
  static void renut_gpu_load_constants_##subroutine(u32 device, u32 pixel, u32 start, u32 count, u32 buffer,        \
                                                    u32 offset) {                                                   \
    if (::renut::gpu::native::GpuLoadShaderConstantsOn()) {                                                         \
      ::renut::gpu::native::GpuLoadShaderConstantF4Pointer(device, pixel, start, count, buffer, offset);            \
      return;                                                                                                       \
    }                                                                                                               \
    renut_gpu_load_constants_original_##subroutine(device, pixel, start, count, buffer, offset);                    \
  }                                                                                                                 \
  BANJO_RENUT_HOOK(subroutine, renut_gpu_load_constants_##subroutine)

// ac1-nx (2026-12-22): shader constants this game loads with LOAD_ALU_CONSTANT packets, which nothing under Renut runs.
// GpuLoadShaderConstantF4Pointer (sub_8214F328) is D3D9LTCG's form for its one call: pixel constants 96-99 from the
// constant buffer r7 at vector r8. Skinned meshes put their bones into a ring of the game's own (sub_827E1F08 through
// sub_827E1A18 / sub_827E1960): the packet is written to the device's command ring first, then the bones to the memory
// it names, all inside sub_827E1F08, or an earlier draw's bones are named again. So after the game's function the packet
// it left last is read (header, physical address, first dword, dwords) and its constants stored in the device.
//
// 2026-12-26: and in the game's own notes of the constants it set (its device object + 16; why: ac1_bones.cpp).
namespace renut::gpu::native {
bool LoadAluConstantPacket(u32 device_va, const be_u32 *packet, u32 notes_va) {
  auto *device = GuestPtr<d3d::Device>(device_va);
  if (!device || (u32(packet[0]) & 0xFFFFFF00u) != 0xC0022F00u)
    return false;
  const u32 index = u32(packet[2]) & 0x7FFu, dwords = u32(packet[3]) & 0xFFFu;
  if ((u32(packet[2]) >> 16) || (index & 3) || !dwords || (dwords & 3) || index % 1024 + dwords > 1024)
    return false;
  const auto *data = GuestPhysicalPtr<const u8>(u32(packet[1]) & 0x1FFFFFFFu);
  if (!data)
    return false;
  const u32 pixel = index >> 10, start = (index & 1023) >> 2, count = dwords >> 2;
  auto *registers = pixel ? device->m_Constants.PixelShaderF : device->m_Constants.VertexShaderF;
  std::memcpy(registers[start], data, size_t(count) * 16);
  if (notes_va && ::ac1::bones::NoteOn())
    std::memcpy(GuestPtr<u8>(notes_va + 16 + (pixel * 256 + start) * 16), data, size_t(count) * 16);
  uint64_t mask = 0;
  for (u32 group = start >> 2; group <= (start + count - 1) >> 2; ++group)
    mask |= uint64_t(1) << (63 - group);
  device->m_Pending[pixel] = uint64_t(device->m_Pending[pixel]) | mask;
  return true;
}
}  // namespace renut::gpu::native
// 2026-12-27: its one caller, sub_828288D8, does this once a tile of the predicated tiling, under that tile's predication:
// c96 is the tile's corner, which the soft sprites (fog, dust, the lamps' glow: ps EC43BA98CBEC0AE2 and five more) add to the pixel
// position to look the scene's depth up. The host draws all tiles in one go into one target from line 0, so the first tile's
// values are the right ones everywhere. The last tile's (0, 384) stayed: the upper half was tested against the depth 384
// lines further down (lamps shone through walls, Altair's outline stood in the fog above him).
REXCVAR_DEFINE_BOOL(ac1_first_tile_constants, true, "AC1/Enhancements",
                    "The pixel constants the game loads once a tile (c96-c99, the tile's corner in the picture) are the first "
                    "tile's, as every tile is drawn into one target. false: the last tile's stay (lamps shine through walls)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
BANJO_RENUT_HOOK_RAW(sub_8214F328) {
  if (ctx.r8.u32 >= 4 && REXCVAR_GET(ac1_first_tile_constants))  // r8: 4 vectors a tile
    return;
  ::renut::gpu::native::GpuLoadShaderConstantF4Pointer(ctx.r3.u32, 1, 96, 4, ctx.r7.u32, ctx.r8.u32);
}
BANJO_RENUT_HOOK_RAW(sub_827E1F08) {
  namespace off = ::renut::gpu::native::off;
  // r4 + 4: the game's device object, whose + 4 is the D3DDevice (sub_827E1A18: lwz r6,4(r4); lwz r30,4(r29))
  const auto *context = GuestPtr<const be_u32>(ctx.r4.u32);
  const auto *owner = context ? GuestPtr<const be_u32>(u32(context[1])) : nullptr;
  const u32 device_va = owner ? u32(owner[1]) : 0;
  auto d = ::renut::gpu::native::DeviceAt(device_va);
  if (!d) {
    __imp__sub_827E1F08(ctx, base);
    return;
  }
  // Every device's ring is the one sink (RewindRing), and this game records on several threads at once: another thread's
  // packets landed over this one before it was read (about one in some ten thousand calls). So the packet goes to this
  // call's own piece of the guest stack, and the ring stays as it was.
  const u32 ring = d.W(off::Ring), guarantee = d.W(off::RingGuarantee);
  const u32 r1 = ctx.r1.u32, scratch = r1 - 0x40;  // the first dword is written at + 4
  // ac1-nx (2026-12-26): the object's record of its bones (sub_827E1F08: r26 + 4): another thread may be writing them (ac1_bones.cpp).
  const auto *mesh = GuestPtr<const be_u32>(ctx.r6.u32);
  const auto *part = GuestPtr<const u8>(ctx.r3.u32);
  const u32 record = mesh && part ? u32(mesh[0]) + part[12] * 268u + 4u : 0;
  const u32 object = ctx.r5.u32;
  const int mark = ::ac1::bones::Enter(record);
  ctx.r1.u64 = r1 - 0x80;
  d.SetW(off::Ring, scratch);
  d.SetW(off::RingGuarantee, scratch + 0x30);  // never a KickOff
  if (!::ac1::bones::Native(ctx, base, mark))  // ac1_bones_native
    __imp__sub_827E1F08(ctx, base);
  const u32 end = d.W(off::Ring);
  ctx.r1.u64 = r1;
  d.SetW(off::Ring, ring);
  d.SetW(off::RingGuarantee, guarantee);
  const auto *packet = GuestPtr<const be_u32>(end - 12);
  ::ac1::bones::Leave(mark, record, end == scratch + 16 ? GuestPhysicalPtr<const u8>(u32(packet[1]) & 0x1FFFFFFFu) : nullptr,
                      end == scratch + 16 ? (u32(packet[3]) & 0xFFFu) * 4 : 0, &ctx, base, object);
  if (end == scratch)  // no packet: the game's bone buffer is full (sub_827E1A18 gave 0)
    return;
  static uint32_t logged = 0;
  if ((end != scratch + 16 || !::renut::gpu::native::LoadAluConstantPacket(device_va, packet, u32(context[1]))) && logged < 8) {
    ++logged;
    RGPU_WARN("[ac1] sub_827E1F08's constant packet not taken ({} bytes, device {:08X}): {:08X} {:08X} {:08X} {:08X}",
              end - scratch, device_va, u32(packet[0]), u32(packet[1]), u32(packet[2]), u32(packet[3]));
  }
}
// ac1-nx (2026-12-23): called by the generated code after each lookup of an object's query (tools/ac1_query_object.py).
void ac1_note_query_object(uint32_t object, uint32_t slot) { ::renut::gpu::native::NoteQueryObject(object, slot); }
BANJO_RENUT_HOOK_RAW(sub_82152188) { Ac1QueryGetData(ctx, base); }  // ac1-nx: D3DQuery_GetData
BANJO_RENUT_HOOK_RAW(sub_82151F00) {  // ac1-nx: D3DQuery_Issue, the game's own with the caller's context (RENUT_D3DQUERY_ISSUE_HOOK clears one of 3 KB)
  const u32 query = ctx.r3.u32, flags = ctx.r4.u32;
  __imp__sub_82151F00(ctx, base);
  ::renut::gpu::native::NoteOcclusionIssue(query, flags);
}
BANJO_RENUT_HOOK_RAW(sub_827D4520) {  // ac1-nx (2026-12-27): a glow's query begun (NoteGlowBegin)
  const u32 place = ctx.r3.u32;
  ::renut::gpu::native::NoteQueryObject(0, 0);
  __imp__sub_827D4520(ctx, base);
  ::renut::gpu::native::NoteGlowBegin(place);
}
BANJO_RENUT_HOOK_RAW(sub_827D45A8) {  // ac1-nx (2026-12-27): its count asked for
  ::renut::gpu::native::NoteGlowQuestion(ctx.r3.u32);
  __imp__sub_827D45A8(ctx, base);
}

// Port 2022 (juiced2-nx, EN07Z, 2026-12-28): the XDK's D3DDevice_GpuBeginShaderConstantF4(device, pixel, start, count) opens a
// packet of 'count' float constants in the ring and hands the game a pointer into it: the constants the game then writes there
// reach the GPU alone, past every SetShaderConstantF, and Renut drew with the ones before (all of Juiced 2's vertex and pixel
// constants go this way). At the game's own address the pointer is to the registers in the device's m_Constants instead, and their
// groups are marked in m_Pending; the next draw reads them there, after the game's writes. A call that names no registers of the
// 256 goes to the game's own function (the peer handed the game a null pointer to write through). One line in the hook list:
// RENUT_GPU_BEGIN_SHADER_CONSTANTS_HOOK(sub_82397038); (Juiced 2's address, XDK 2.0.5632; the base registers none: Katamari does
// not call it).
REXCVAR_DEFINE_BOOL(renut_gpu_begin_shader_constants, true, "Renut",
                    "A port's D3DDevice_GpuBeginShaderConstantF4 (RENUT_GPU_BEGIN_SHADER_CONSTANTS_HOOK) hands the game the "
                    "device's own constants to write (juiced2-nx). false: the game's own function, whose ring packet Renut does "
                    "not read")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
namespace renut::gpu::native {
// Where the game writes the constants; 0: the game's own function is to answer.
u32 GpuBeginShaderConstantF4(u32 device_va, u32 pixel, u32 start, u32 count) {
  static std::atomic<int8_t> on_slot{0};
  if (!::rex::LatchedFlag(on_slot, [] { return bool(REXCVAR_GET(renut_gpu_begin_shader_constants)); }))
    return 0;
  auto *device = GuestPtr<d3d::Device>(device_va);
  if (!device || !d3d::GpuConstantsInRange(pixel, start, count)) [[unlikely]] {
    static uint32_t logged = 0;
    if (logged++ < 4)
      RGPU_WARN("[renut] GpuBeginShaderConstantF4: device {:08X}, stage {}, {} constants from {}: left to the game's own function",
                device_va, pixel, count, start);
    return 0;
  }
  const uint64_t mask = d3d::FloatConstantGroups(start, count), pending = device->m_Pending[pixel];
  if (mask & ~pending)
    device->m_Pending[pixel] = pending | mask;
  constexpr u32 kFirst[2] = {u32(offsetof(d3d::Device, m_Constants) + offsetof(d3d::Constants, VertexShaderF)),
                             u32(offsetof(d3d::Device, m_Constants) + offsetof(d3d::Constants, PixelShaderF))};
  return device_va + kFirst[pixel] + start * 16;
}
}  // namespace renut::gpu::native
#define RENUT_GPU_BEGIN_SHADER_CONSTANTS_HOOK(subroutine)                                                          \
  REX_IMPORT(__imp__##subroutine, renut_gpu_begin_constants_original_##subroutine, u32(u32, u32, u32, u32));       \
  static u32 renut_gpu_begin_constants_##subroutine(u32 device, u32 pixel, u32 start, u32 count) {                 \
    const u32 at = ::renut::gpu::native::GpuBeginShaderConstantF4(device, pixel, start, count);                    \
    return at ? at : renut_gpu_begin_constants_original_##subroutine(device, pixel, start, count);                 \
  }                                                                                                                 \
  BANJO_RENUT_HOOK(subroutine, renut_gpu_begin_constants_##subroutine)

// Port 1402-1404 (host code round, 2026-12-27): the hooks' short way (QuickHook, banjo_renut_select.h): a call for the drawing
// device while SetterHot::plain names it (d3d_native.h) is done here, in the hook itself, with the setter's own body for
// that device (d3d_native_setters.h): one test for everything the general way asks, then the words compared and, when one
// differs, written and marked. The arguments are read as HostToGuestFunction reads them for the hook's function (r3 on; a
// float from f1 on). Any other device, or any switch off its default: false, and the hook's function runs as before.
namespace banjo::renut_gpu {
namespace {
namespace setters = ::renut::gpu::native::setters;
}  // namespace
#define RENUT_QUICK_STATE(state)                                                                         \
  RENUT_QUICK_HOOK(SetRenderStateHook<state>,                                                            \
                   setters::kRenderStateFns<setters::PlainDevice>[state](d, ctx.r4.u32); return true;)
#define RENUT_QUICK_SAMPLER(state)                                                                       \
  RENUT_QUICK_HOOK(SetSamplerStateHook<state>,                                                           \
                   if (ctx.r4.u32 >= setters::kTextureSamplers) [[unlikely]] return false;               \
                   setters::kSamplerStateFns<setters::PlainDevice>[state](d, ctx.r4.u32, ctx.r5.u32);    \
                   return true;)
// The states games set draw by draw; the others are set seldom and stay on the general way alone.
RENUT_QUICK_STATE(10) RENUT_QUICK_STATE(11) RENUT_QUICK_STATE(12) RENUT_QUICK_STATE(13) RENUT_QUICK_STATE(14)
RENUT_QUICK_STATE(15) RENUT_QUICK_STATE(16) RENUT_QUICK_STATE(18) RENUT_QUICK_STATE(19) RENUT_QUICK_STATE(20)
RENUT_QUICK_STATE(21) RENUT_QUICK_STATE(22) RENUT_QUICK_STATE(23) RENUT_QUICK_STATE(24) RENUT_QUICK_STATE(25)
RENUT_QUICK_STATE(26) RENUT_QUICK_STATE(27) RENUT_QUICK_STATE(28) RENUT_QUICK_STATE(29) RENUT_QUICK_STATE(30)
RENUT_QUICK_STATE(31) RENUT_QUICK_STATE(32) RENUT_QUICK_STATE(33) RENUT_QUICK_STATE(34) RENUT_QUICK_STATE(35)
RENUT_QUICK_STATE(50) RENUT_QUICK_STATE(51) RENUT_QUICK_STATE(52) RENUT_QUICK_STATE(53) RENUT_QUICK_STATE(76)
RENUT_QUICK_STATE(96) RENUT_QUICK_STATE(97)
RENUT_QUICK_SAMPLER(0) RENUT_QUICK_SAMPLER(1) RENUT_QUICK_SAMPLER(2) RENUT_QUICK_SAMPLER(4) RENUT_QUICK_SAMPLER(5)
RENUT_QUICK_SAMPLER(6) RENUT_QUICK_SAMPLER(7) RENUT_QUICK_SAMPLER(8) RENUT_QUICK_SAMPLER(9) RENUT_QUICK_SAMPLER(13)
RENUT_QUICK_HOOK(D3DDevice_SetTexture_hook, return setters::PlainSetTexture(d, ctx.r4.u32, ctx.r5.u32);)
RENUT_QUICK_HOOK(D3DDevice_SetStreamSource_hook,
                 return setters::PlainSetStreamSource(d, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);)
RENUT_QUICK_HOOK(D3DDevice_SetIndices_hook, return setters::PlainSetIndices(d, ctx.r4.u32);)
RENUT_QUICK_HOOK(D3DDevice_SetVertexDeclaration_hook,
                 if (d.ChangeW(setters::kVertexDeclaration, ctx.r4.u32) && setters::AsksForRecords())  // port 1831
                   ::renut::gpu::ask_ahead::Declaration(ctx.r4.u32);
                 return true;)
RENUT_QUICK_HOOK(D3DDevice_SetPredication_hook, setters::SetPredication(d.id, d.base, ctx.r4.u32); return true;)
RENUT_QUICK_HOOK(D3DDevice_SetViewport_hook, if (!ctx.r4.u32) [[unlikely]] return false;
                 setters::SetViewportWords(d.id, d.base, d.Guest(ctx.r4.u32)); return true;)
RENUT_QUICK_HOOK(D3DDevice_SetScissorRect_hook, if (!ctx.r4.u32) [[unlikely]] return false;
                 const be_u32 *const r = d.Guest(ctx.r4.u32);
                 setters::SetScissorRect(d, i32(u32(r[0])), i32(u32(r[1])), i32(u32(r[2])), i32(u32(r[3]))); return true;)
RENUT_QUICK_HOOK(D3DDevice_SetRenderTarget_hook, NoteSurfaceHeader(ctx.r5.u32);
                 setters::SetRenderTarget(d.id, d.base, ctx.r4.u32, ctx.r5.u32); return true;)
RENUT_QUICK_HOOK(D3DDevice_SetDepthStencilSurface_hook, NoteSurfaceHeader(ctx.r4.u32);
                 setters::SetDepthStencilSurface(d.id, d.base, ctx.r4.u32); return true;)
RENUT_QUICK_HOOK(D3D_SetSurfaceInfo_hook, setters::SetSurfaceInfo(d.id, d.base, ctx.r4.u32); return true;)
}  // namespace banjo::renut_gpu

// Render states, by their index in N&B's table (off_82E506F0).
BANJO_RENUT_HOOK(sub_8214AD68, SetRenderStateHook<10>);  // D3DDevice_SetRenderState_ZEnable  // katamari-nx: N&B sub_82635740, render state 10 setter (state tables, this game index 10)  // ac1-nx: Katamari sub_824DC2F8, Kane & Lynch sub_82588190
BANJO_RENUT_HOOK(sub_8214ADD8, SetRenderStateHook<11>);  // D3DDevice_SetRenderState_ZFunc  // katamari-nx: N&B sub_821CB040, render state 11 setter (state tables, this game index 11)  // ac1-nx: Katamari sub_824DC368, Kane & Lynch sub_82588200
BANJO_RENUT_HOOK(sub_8214ADA8, SetRenderStateHook<12>);  // D3DDevice_SetRenderState_ZWriteEnable  // katamari-nx: N&B sub_82635780, render state 12 setter (state tables, this game index 12)  // ac1-nx: Katamari sub_824DC338, Kane & Lynch sub_825881D0
BANJO_RENUT_HOOK(sub_8214AA90, SetRenderStateHook<13>);  // D3DDevice_SetRenderState_FillMode  // katamari-nx: N&B sub_8225D148, render state 13 setter (state tables, this game index 13)  // ac1-nx: Katamari sub_824DBBD8, Kane & Lynch sub_82587A70
BANJO_RENUT_HOOK(sub_8214AA60, SetRenderStateHook<14>);  // D3DDevice_SetRenderState_CullMode  // katamari-nx: N&B sub_8225D168, render state 14 setter (state tables, this game index 14)  // ac1-nx: Katamari sub_824DBBA8, Kane & Lynch sub_82587A40
BANJO_RENUT_HOOK(sub_82134260, SetRenderStateHook<15>);  // D3DDevice_SetRenderState_AlphaBlendEnable  // katamari-nx: N&B sub_821F9748, render state 15 setter (state tables, this game index 15)  // ac1-nx: Katamari sub_824DBC40, Kane & Lynch sub_82587AD8
BANJO_RENUT_HOOK(sub_82134760, SetRenderStateHook<16>);  // D3DDevice_SetRenderState_SeparateAlphaBlendEnable  // katamari-nx: N&B sub_821F96C0, render state 16 setter (state tables, this game index 16)  // ac1-nx: Katamari sub_824DBFD0, Kane & Lynch sub_82587E68
BANJO_RENUT_HOOK(sub_82134628, SetRenderStateHook<17>);  // D3DDevice_SetRenderState_BlendFactor  // katamari-nx: N&B sub_8223D118, render state 17 setter (state tables, this game index 17)  // ac1-nx: Katamari sub_824DC100, Kane & Lynch sub_82587F98
BANJO_RENUT_HOOK(sub_82134160, SetRenderStateHook<18>);  // D3DDevice_SetRenderState_SrcBlend  // katamari-nx: N&B sub_821FF1D0, render state 18 setter (state tables, this game index 18)  // ac1-nx: Katamari sub_824DBD60, Kane & Lynch sub_82587BF8
BANJO_RENUT_HOOK(sub_821341E0, SetRenderStateHook<19>);  // D3DDevice_SetRenderState_DestBlend  // katamari-nx: N&B sub_821FF8D8, render state 19 setter (state tables, this game index 19)  // ac1-nx: Katamari sub_824DBDF0, Kane & Lynch sub_82587C88
BANJO_RENUT_HOOK(sub_82134400, SetRenderStateHook<20>);  // D3DDevice_SetRenderState_BlendOp  // katamari-nx: N&B sub_821F54F0, render state 20 setter (state tables, this game index 20)  // ac1-nx: Katamari sub_824DBCD0, Kane & Lynch sub_82587B68
BANJO_RENUT_HOOK(sub_821347E8, SetRenderStateHook<21>);  // D3DDevice_SetRenderState_SrcBlendAlpha  // katamari-nx: N&B sub_82235CD8, render state 21 setter (state tables, this game index 21)  // ac1-nx: Katamari sub_824DBEF0, Kane & Lynch sub_82587D88
BANJO_RENUT_HOOK(sub_82134848, SetRenderStateHook<22>);  // D3DDevice_SetRenderState_DestBlendAlpha  // katamari-nx: N&B sub_821EFB00, render state 22 setter (state tables, this game index 22)  // ac1-nx: Katamari sub_824DBF60, Kane & Lynch sub_82587DF8
BANJO_RENUT_HOOK(sub_821348A8, SetRenderStateHook<23>);  // D3DDevice_SetRenderState_BlendOpAlpha  // katamari-nx: N&B sub_821EE830, render state 23 setter (state tables, this game index 23)  // ac1-nx: Katamari sub_824DBE80, Kane & Lynch sub_82587D18
BANJO_RENUT_HOOK(sub_8214AAC0, SetRenderStateHook<24>);  // D3DDevice_SetRenderState_AlphaTestEnable  // katamari-nx: N&B sub_82635498, render state 24 setter (state tables, this game index 24)  // ac1-nx: Katamari sub_824DBC08, Kane & Lynch sub_82587AA0
BANJO_RENUT_HOOK(sub_8214AB78, SetRenderStateHook<25>);  // D3DDevice_SetRenderState_AlphaRef  // katamari-nx: N&B sub_82635550, render state 25 setter (state tables, this game index 25)  // ac1-nx: Katamari sub_824DC068, Kane & Lynch sub_82587F00
BANJO_RENUT_HOOK(sub_8214ABE0, SetRenderStateHook<26>);  // D3DDevice_SetRenderState_AlphaFunc  // katamari-nx: N&B sub_826355B8, render state 26 setter (state tables, this game index 26)  // ac1-nx: Katamari sub_824DC0D0, Kane & Lynch sub_82587F68
BANJO_RENUT_HOOK(sub_8214AE10, SetRenderStateHook<27>);  // D3DDevice_SetRenderState_StencilEnable  // katamari-nx: N&B sub_826357C0, render state 27 setter (state tables, this game index 27)  // ac1-nx: Katamari sub_824DC3A0, Kane & Lynch sub_82588238
BANJO_RENUT_HOOK(sub_8214AE50, SetRenderStateHook<28>);  // D3DDevice_SetRenderState_TwoSidedStencilMode  // katamari-nx: N&B sub_82635800, render state 28 setter (state tables, this game index 28)  // ac1-nx: Katamari sub_824DC3E0, Kane & Lynch sub_82588278
BANJO_RENUT_HOOK(sub_8214AEB8, SetRenderStateHook<29>);  // D3DDevice_SetRenderState_StencilFail  // katamari-nx: N&B sub_82635868, render state 29 setter (state tables, this game index 29)  // ac1-nx: Katamari sub_824DC448, Kane & Lynch sub_825882E0
BANJO_RENUT_HOOK(sub_8214AEF0, SetRenderStateHook<30>);  // D3DDevice_SetRenderState_StencilZFail  // katamari-nx: N&B sub_826358A0, render state 30 setter (state tables, this game index 30)  // ac1-nx: Katamari sub_824DC480, Kane & Lynch sub_82588318
BANJO_RENUT_HOOK(sub_8214AF28, SetRenderStateHook<31>);  // D3DDevice_SetRenderState_StencilPass  // katamari-nx: N&B sub_826358D8, render state 31 setter (state tables, this game index 31)  // ac1-nx: Katamari sub_824DC4B8, Kane & Lynch sub_82588350
BANJO_RENUT_HOOK(sub_8214AE88, SetRenderStateHook<32>);  // D3DDevice_SetRenderState_StencilFunc  // katamari-nx: N&B sub_82635838, render state 32 setter (state tables, this game index 32)  // ac1-nx: Katamari sub_824DC418, Kane & Lynch sub_825882B0
BANJO_RENUT_HOOK(sub_8214B028, SetRenderStateHook<33>);  // D3DDevice_SetRenderState_StencilRef  // katamari-nx: N&B sub_826359D8, render state 33 setter (state tables, this game index 33)  // ac1-nx: Katamari sub_824DC5B8, Kane & Lynch sub_82588450
BANJO_RENUT_HOOK(sub_8214B048, SetRenderStateHook<34>);  // D3DDevice_SetRenderState_StencilMask  // katamari-nx: N&B sub_826359F8, render state 34 setter (state tables, this game index 34)  // ac1-nx: Katamari sub_824DC5D8, Kane & Lynch sub_82588470
BANJO_RENUT_HOOK(sub_8214B068, SetRenderStateHook<35>);  // D3DDevice_SetRenderState_StencilWriteMask  // katamari-nx: N&B sub_82635A18, render state 35 setter (state tables, this game index 35)  // ac1-nx: Katamari sub_824DC5F8, Kane & Lynch sub_82588490
BANJO_RENUT_HOOK(sub_8214AF88, SetRenderStateHook<36>);  // D3DDevice_SetRenderState_CCWStencilFail  // katamari-nx: N&B sub_82635938, render state 36 setter (state tables, this game index 36)  // ac1-nx: Katamari sub_824DC518, Kane & Lynch sub_825883B0
BANJO_RENUT_HOOK(sub_8214AFC0, SetRenderStateHook<37>);  // D3DDevice_SetRenderState_CCWStencilZFail  // katamari-nx: N&B sub_82635970, render state 37 setter (state tables, this game index 37)  // ac1-nx: Katamari sub_824DC550, Kane & Lynch sub_825883E8
BANJO_RENUT_HOOK(sub_8214AFF8, SetRenderStateHook<38>);  // D3DDevice_SetRenderState_CCWStencilPass  // katamari-nx: N&B sub_826359A8, render state 38 setter (state tables, this game index 38)  // ac1-nx: Katamari sub_824DC588, Kane & Lynch sub_82588420
BANJO_RENUT_HOOK(sub_8214AF58, SetRenderStateHook<39>);  // D3DDevice_SetRenderState_CCWStencilFunc  // katamari-nx: N&B sub_82635908, render state 39 setter (state tables, this game index 39)  // ac1-nx: Katamari sub_824DC4E8, Kane & Lynch sub_82588380
BANJO_RENUT_HOOK(sub_8214B088, SetRenderStateHook<40>);  // D3DDevice_SetRenderState_CCWStencilRef  // katamari-nx: N&B sub_82635A38, render state 40 setter (state tables, this game index 40)  // ac1-nx: Katamari sub_824DC618, Kane & Lynch sub_825884B0
BANJO_RENUT_HOOK(sub_8214B0A8, SetRenderStateHook<41>);  // D3DDevice_SetRenderState_CCWStencilMask  // katamari-nx: N&B sub_82635A58, render state 41 setter (state tables, this game index 41)  // ac1-nx: Katamari sub_824DC638, Kane & Lynch sub_825884D0
BANJO_RENUT_HOOK(sub_8214B0C8, SetRenderStateHook<42>);  // D3DDevice_SetRenderState_CCWStencilWriteMask  // katamari-nx: N&B sub_82635A78, render state 42 setter (state tables, this game index 42)  // ac1-nx: Katamari sub_824DC658, Kane & Lynch sub_825884F0
BANJO_RENUT_HOOK(sub_821342E0, SetRenderStateHook<43>);  // D3DDevice_SetRenderState_ClipPlaneEnable  // katamari-nx: N&B sub_8225D188, render state 43 setter (state tables, this game index 43)  // ac1-nx: Katamari sub_824DC678, Kane & Lynch sub_82588510
BANJO_RENUT_HOOK(sub_82134320, SetRenderStateHook<44>);  // D3DDevice_SetRenderState_PointSize  // katamari-nx: N&B sub_82635CC0, render state 44 setter (state tables, this game index 44)  // ac1-nx: Katamari sub_824DC9A0, Kane & Lynch sub_82588848
BANJO_RENUT_HOOK(sub_82134370, SetRenderStateHook<45>);  // D3DDevice_SetRenderState_PointSizeMin  // katamari-nx: N&B sub_82635D20, render state 45 setter (state tables, this game index 45)  // ac1-nx: Katamari sub_824DCA00, Kane & Lynch sub_825888A8
BANJO_RENUT_HOOK(sub_8214B290, SetRenderStateHook<46>);  // D3DDevice_SetRenderState_PointSpriteEnable  // katamari-nx: N&B sub_82635CB0, render state 46 setter (state tables, this game index 46)  // ac1-nx: Katamari sub_824DC990, Kane & Lynch sub_82588838
BANJO_RENUT_HOOK(sub_821343B8, SetRenderStateHook<47>);  // D3DDevice_SetRenderState_PointSizeMax  // katamari-nx: N&B sub_822371C0, render state 47 setter (state tables, this game index 47)  // ac1-nx: Katamari sub_824DCA58, Kane & Lynch sub_82588900
BANJO_RENUT_HOOK(sub_8214B140, SetRenderStateHook<48>);  // D3DDevice_SetRenderState_MultiSampleAntiAlias  // katamari-nx: N&B sub_82635B98, render state 48 setter (state tables, this game index 48)  // ac1-nx: Katamari sub_824DC840, Kane & Lynch sub_825886E8
BANJO_RENUT_HOOK(sub_8214B170, SetRenderStateHook<49>);  // D3DDevice_SetRenderState_MultiSampleMask  // katamari-nx: N&B sub_82635BC8, render state 49 setter (state tables, this game index 49)  // ac1-nx: Katamari sub_824DC870, Kane & Lynch sub_82588718
BANJO_RENUT_HOOK(sub_8214B0F8, SetRenderStateHook<50>);  // D3DDevice_SetRenderState_ScissorTestEnable  // katamari-nx: N&B sub_82635AA8, render state 50 setter (state tables, this game index 50)  // ac1-nx: Katamari sub_824DE720, Kane & Lynch sub_82588560
BANJO_RENUT_HOOK(sub_82134580, SetRenderStateHook<51>);  // D3DDevice_SetRenderState_SlopeScaleDepthBias  // katamari-nx: N&B sub_82635AC0, render state 51 setter (state tables, this game index 51)  // ac1-nx: Katamari sub_824DC6D0, Kane & Lynch sub_82588578
BANJO_RENUT_HOOK(sub_821346C8, SetRenderStateHook<52>);  // D3DDevice_SetRenderState_DepthBias  // katamari-nx: N&B sub_821CAFA8, render state 52 setter (state tables, this game index 52)  // ac1-nx: Katamari sub_824DC798, Kane & Lynch sub_82588640
BANJO_RENUT_HOOK(sub_8214B190, SetRenderStateHook<53>);  // D3DDevice_SetRenderState_ColorWriteEnable  // katamari-nx: N&B sub_821CAF70, render state 53 setter (state tables, this game index 53)  // ac1-nx: Katamari sub_824DC890, Kane & Lynch sub_82588738
BANJO_RENUT_HOOK(sub_8214B1D0, SetRenderStateHook<54>);  // D3DDevice_SetRenderState_ColorWriteEnable1  // katamari-nx: N&B sub_82635BF0, render state 54 setter (state tables, this game index 54)  // ac1-nx: Katamari sub_824DC8D0, Kane & Lynch sub_82588778
BANJO_RENUT_HOOK(sub_8214B210, SetRenderStateHook<55>);  // D3DDevice_SetRenderState_ColorWriteEnable2  // katamari-nx: N&B sub_82635C30, render state 55 setter (state tables, this game index 55)  // ac1-nx: Katamari sub_824DC910, Kane & Lynch sub_825887B8
BANJO_RENUT_HOOK(sub_8214B250, SetRenderStateHook<56>);  // D3DDevice_SetRenderState_ColorWriteEnable3  // katamari-nx: N&B sub_82635C70, render state 56 setter (state tables, this game index 56)  // ac1-nx: Katamari sub_824DC950, Kane & Lynch sub_825887F8
BANJO_RENUT_HOOK(sub_8214B6D0, SetRenderStateHook<57>);  // D3DDevice_SetRenderState_TessellationMode  // katamari-nx: N&B sub_826363C8, render state 57 setter (state tables, this game index 57)  // ac1-nx: Katamari sub_824DD190, Kane & Lynch sub_82589038
BANJO_RENUT_HOOK(sub_8214B660, SetRenderStateHook<58>);  // D3DDevice_SetRenderState_MinTessellationLevel  // katamari-nx: N&B sub_82636358, render state 58 setter (state tables, this game index 58)  // ac1-nx: Katamari sub_824DD120, Kane & Lynch sub_82588FC8
BANJO_RENUT_HOOK(sub_8214B698, SetRenderStateHook<59>);  // D3DDevice_SetRenderState_MaxTessellationLevel  // katamari-nx: N&B sub_82636390, render state 59 setter (state tables, this game index 59)  // ac1-nx: Katamari sub_824DD158, Kane & Lynch sub_82589000
BANJO_RENUT_HOOK(sub_8214B2D0, SetRenderStateHook<60>);  // D3DDevice_SetRenderState_Wrap0  // katamari-nx: N&B sub_82635D88, render state 60 setter (state tables, this game index 60)  // ac1-nx: Katamari sub_824DCAB0, Kane & Lynch sub_82588958
BANJO_RENUT_HOOK(sub_8214B2F0, SetRenderStateHook<61>);  // D3DDevice_SetRenderState_Wrap1  // katamari-nx: N&B sub_82635DA8, render state 61 setter (state tables, this game index 61)  // ac1-nx: Katamari sub_824DCAD0, Kane & Lynch sub_82588978
BANJO_RENUT_HOOK(sub_8214B318, SetRenderStateHook<62>);  // D3DDevice_SetRenderState_Wrap2  // katamari-nx: N&B sub_82635DD0, render state 62 setter (state tables, this game index 62)  // ac1-nx: Katamari sub_824DCAF8, Kane & Lynch sub_825889A0
BANJO_RENUT_HOOK(sub_8214B340, SetRenderStateHook<63>);  // D3DDevice_SetRenderState_Wrap3  // katamari-nx: N&B sub_82635DF8, render state 63 setter (state tables, this game index 63)  // ac1-nx: Katamari sub_824DCB20, Kane & Lynch sub_825889C8
BANJO_RENUT_HOOK(sub_8214B368, SetRenderStateHook<64>);  // D3DDevice_SetRenderState_Wrap4  // katamari-nx: N&B sub_82635E20, render state 64 setter (state tables, this game index 64)  // ac1-nx: Katamari sub_824DCB48, Kane & Lynch sub_825889F0
BANJO_RENUT_HOOK(sub_8214B390, SetRenderStateHook<65>);  // D3DDevice_SetRenderState_Wrap5  // katamari-nx: N&B sub_82635E48, render state 65 setter (state tables, this game index 65)  // ac1-nx: Katamari sub_824DCB70, Kane & Lynch sub_82588A18
BANJO_RENUT_HOOK(sub_8214B3B8, SetRenderStateHook<66>);  // D3DDevice_SetRenderState_Wrap6  // katamari-nx: N&B sub_82635E70, render state 66 setter (state tables, this game index 66)  // ac1-nx: Katamari sub_824DCB98, Kane & Lynch sub_82588A40
BANJO_RENUT_HOOK(sub_8214B3E0, SetRenderStateHook<67>);  // D3DDevice_SetRenderState_Wrap7  // katamari-nx: N&B sub_82635E98, render state 67 setter (state tables, this game index 67)  // ac1-nx: Katamari sub_824DCBC0, Kane & Lynch sub_82588A68
BANJO_RENUT_HOOK(sub_8214B400, SetRenderStateHook<68>);  // D3DDevice_SetRenderState_Wrap8  // katamari-nx: N&B sub_82635EB8, render state 68 setter (state tables, this game index 68)  // ac1-nx: Katamari sub_824DCBE0, Kane & Lynch sub_82588A88
BANJO_RENUT_HOOK(sub_8214B420, SetRenderStateHook<69>);  // D3DDevice_SetRenderState_Wrap9  // katamari-nx: N&B sub_82635ED8, render state 69 setter (state tables, this game index 69)  // ac1-nx: Katamari sub_824DCC00, Kane & Lynch sub_82588AA8
BANJO_RENUT_HOOK(sub_8214B448, SetRenderStateHook<70>);  // D3DDevice_SetRenderState_Wrap10  // katamari-nx: N&B sub_82635F00, render state 70 setter (state tables, this game index 70)  // ac1-nx: Katamari sub_824DCC28, Kane & Lynch sub_82588AD0
BANJO_RENUT_HOOK(sub_8214B470, SetRenderStateHook<71>);  // D3DDevice_SetRenderState_Wrap11  // katamari-nx: N&B sub_82635F28, render state 71 setter (state tables, this game index 71)  // ac1-nx: Katamari sub_824DCC50, Kane & Lynch sub_82588AF8
BANJO_RENUT_HOOK(sub_8214B498, SetRenderStateHook<72>);  // D3DDevice_SetRenderState_Wrap12  // katamari-nx: N&B sub_82635F50, render state 72 setter (state tables, this game index 72)  // ac1-nx: Katamari sub_824DCC78, Kane & Lynch sub_82588B20
BANJO_RENUT_HOOK(sub_8214B4C0, SetRenderStateHook<73>);  // D3DDevice_SetRenderState_Wrap13  // katamari-nx: N&B sub_82635F78, render state 73 setter (state tables, this game index 73)  // ac1-nx: Katamari sub_824DCCA0, Kane & Lynch sub_82588B48
BANJO_RENUT_HOOK(sub_8214B4E8, SetRenderStateHook<74>);  // D3DDevice_SetRenderState_Wrap14  // katamari-nx: N&B sub_82635FA0, render state 74 setter (state tables, this game index 74)  // ac1-nx: Katamari sub_824DCCC8, Kane & Lynch sub_82588B70
BANJO_RENUT_HOOK(sub_8214B510, SetRenderStateHook<75>);  // D3DDevice_SetRenderState_Wrap15  // katamari-nx: N&B sub_82635FC8, render state 75 setter (state tables, this game index 75)  // ac1-nx: Katamari sub_824DCCF0, Kane & Lynch sub_82588B98
BANJO_RENUT_HOOK(sub_82134908, SetRenderStateHook<76>);  // D3DDevice_SetRenderState_ViewportEnable  // katamari-nx: N&B sub_821D53E8, render state 76 setter (state tables, this game index 76)  // ac1-nx: Katamari sub_824DCE10, Kane & Lynch sub_82588CB8
BANJO_RENUT_HOOK(sub_82134948, SetRenderStateHook<77>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable  // katamari-nx: N&B sub_826360F8, render state 77 setter (state tables, this game index 77)  // ac1-nx: Katamari sub_824DCE60, Kane & Lynch sub_82588D08
BANJO_RENUT_HOOK(sub_821349F0, SetRenderStateHook<78>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable1  // katamari-nx: N&B sub_82636190, render state 78 setter (state tables, this game index 78)  // ac1-nx: Katamari sub_824DCF10, Kane & Lynch sub_82588DB8
BANJO_RENUT_HOOK(sub_82134A98, SetRenderStateHook<79>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable2  // katamari-nx: N&B sub_82636228, render state 79 setter (state tables, this game index 79)  // ac1-nx: Katamari sub_824DCFC0, Kane & Lynch sub_82588E68
BANJO_RENUT_HOOK(sub_82134B40, SetRenderStateHook<80>);  // D3DDevice_SetRenderState_HighPrecisionBlendEnable3  // katamari-nx: N&B sub_826362C0, render state 80 setter (state tables, this game index 80)  // ac1-nx: Katamari sub_824DD070, Kane & Lynch sub_82588F18
BANJO_RENUT_HOOK(sub_8214B708, SetRenderStateHook<81>);  // D3DDevice_SetRenderState_HalfPixelOffset  // katamari-nx: N&B sub_82636400, render state 81 setter (state tables, this game index 81)  // ac1-nx: Katamari sub_824DD1C8, Kane & Lynch sub_82589070
BANJO_RENUT_HOOK(sub_8214B740, SetRenderStateHook<82>);  // D3DDevice_SetRenderState_PrimitiveResetEnable  // katamari-nx: N&B sub_82636438, render state 82 setter (state tables, this game index 82)  // ac1-nx: Katamari sub_824DD200, Kane & Lynch sub_825890A8
BANJO_RENUT_HOOK(sub_8214B770, SetRenderStateHook<83>);  // D3DDevice_SetRenderState_PrimitiveResetIndex  // katamari-nx: N&B sub_82636468, render state 83 setter (state tables, this game index 83)  // ac1-nx: Katamari sub_824DD230, Kane & Lynch sub_825890D8
BANJO_RENUT_HOOK(sub_8214B798, SetRenderStateHook<84>);  // D3DDevice_SetRenderState_AlphaToMaskEnable  // katamari-nx: N&B sub_82636490, render state 84 setter (state tables, this game index 84)  // ac1-nx: Katamari sub_824DD258, Kane & Lynch sub_82589100
BANJO_RENUT_HOOK(sub_8214B7C8, SetRenderStateHook<85>);  // D3DDevice_SetRenderState_AlphaToMaskOffsets  // katamari-nx: N&B sub_826364C0, render state 85 setter (state tables, this game index 85)  // ac1-nx: Katamari sub_824DD288, Kane & Lynch sub_82589130
BANJO_RENUT_HOOK(sub_8214B800, SetRenderStateHook<86>);  // D3DDevice_SetRenderState_GuardBand_X  // katamari-nx: N&B sub_826364E8, render state 86 setter (state tables, this game index 86)  // ac1-nx: Katamari sub_824DD2C0, Kane & Lynch sub_82589168
BANJO_RENUT_HOOK(sub_8214B830, SetRenderStateHook<87>);  // D3DDevice_SetRenderState_GuardBand_Y  // katamari-nx: N&B sub_82636518, render state 87 setter (state tables, this game index 87)  // ac1-nx: Katamari sub_824DD2F0, Kane & Lynch sub_82589198
BANJO_RENUT_HOOK(sub_8214B860, SetRenderStateHook<88>);  // D3DDevice_SetRenderState_DiscardBand_X  // katamari-nx: N&B sub_82636548, render state 88 setter (state tables, this game index 88)  // ac1-nx: Katamari sub_824DD320, Kane & Lynch sub_825891C8
BANJO_RENUT_HOOK(sub_8214B888, SetRenderStateHook<89>);  // D3DDevice_SetRenderState_DiscardBand_Y  // katamari-nx: N&B sub_82636570, render state 89 setter (state tables, this game index 89)  // ac1-nx: Katamari sub_824DD348, Kane & Lynch sub_825891F0
BANJO_RENUT_HOOK(sub_8214B950, SetRenderStateHook<90>);  // D3DDevice_SetRenderState_HiStencilEnable  // katamari-nx: N&B sub_826365E0, render state 90 setter (state tables, this game index 90)  // ac1-nx: Katamari sub_824DD410, Kane & Lynch sub_825892B8
BANJO_RENUT_HOOK(sub_8214B980, SetRenderStateHook<91>);  // D3DDevice_SetRenderState_HiStencilWriteEnable  // katamari-nx: N&B sub_82636610, render state 91 setter (state tables, this game index 91)  // ac1-nx: Katamari sub_824DD440, Kane & Lynch sub_825892E8
BANJO_RENUT_HOOK(sub_8214B9B0, SetRenderStateHook<92>);  // D3DDevice_SetRenderState_HiStencilFunc  // katamari-nx: N&B sub_82636640, render state 92 setter (state tables, this game index 92)  // ac1-nx: Katamari sub_824DD470, Kane & Lynch sub_82589318
BANJO_RENUT_HOOK(sub_8214B9E0, SetRenderStateHook<93>);  // D3DDevice_SetRenderState_HiStencilRef  // katamari-nx: N&B sub_82636670, render state 93 setter (state tables, this game index 93)  // ac1-nx: Katamari sub_824DD4A0, Kane & Lynch sub_82589348
BANJO_RENUT_HOOK(sub_8214BA00, SetRenderStateHook<94>);  // D3DDevice_SetRenderState_PresentInterval  // katamari-nx: N&B sub_82636690, render state 94 setter (state tables, this game index 94)  // ac1-nx: Katamari sub_824DD4C0, Kane & Lynch sub_82589368
BANJO_RENUT_HOOK(sub_8214BA10, SetRenderStateHook<95>);  // D3DDevice_SetRenderState_PresentImmediateThreshold  // katamari-nx: N&B sub_826366A0, render state 95 setter (state tables, this game index 95)  // ac1-nx: Katamari sub_824DD4D0, Kane & Lynch sub_82589378
BANJO_RENUT_HOOK(sub_8214B8B8, SetRenderStateHook<96>);  // D3DDevice_SetRenderState_HiZEnable  // katamari-nx: N&B sub_826365A0, render state 96 setter (state tables, this game index 96)  // ac1-nx: Katamari sub_824DD378, Kane & Lynch sub_82589220
BANJO_RENUT_HOOK(sub_8214B8E8, SetRenderStateHook<97>);  // D3DDevice_SetRenderState_HiZWriteEnable  // katamari-nx: N&B sub_82257938, render state 97 setter (state tables, this game index 97)  // ac1-nx: Katamari sub_824DD3A8, Kane & Lynch sub_82589250
BANJO_RENUT_HOOK(sub_8214AC90, SetRenderStateHook<98>);  // D3DDevice_SetRenderState_LastPixel  // katamari-nx: N&B sub_82635660, render state 98 setter (state tables, this game index 98)  // ac1-nx: Katamari sub_824DC220, Kane & Lynch sub_825880B8
BANJO_RENUT_HOOK(sub_8214ACC8, SetRenderStateHook<99>);  // D3DDevice_SetRenderState_LineWidth  // katamari-nx: N&B sub_82635698, render state 99 setter (state tables, this game index 99)  // ac1-nx: Katamari sub_824DC258, Kane & Lynch sub_825880F0
BANJO_RENUT_HOOK(sub_8214AD38, SetRenderStateHook<100>);  // D3DDevice_SetRenderState_Buffer2Frames  // katamari-nx: N&B sub_82635710, render state 100 setter (state tables, this game index 100)  // ac1-nx: Katamari sub_824DC2C8, Kane & Lynch sub_82588160

// Sampler states, by their index in N&B's table (off_82E50BD0).
BANJO_RENUT_HOOK(sub_82137268, SetSamplerStateHook<0>);  // D3DDevice_SetSamplerState_AddressU  // katamari-nx: N&B sub_8224B2C0, sampler state 0 setter (state tables, this game index 0)  // ac1-nx: Katamari sub_824DDC30, Kane & Lynch sub_82589AD8
BANJO_RENUT_HOOK(sub_821372A0, SetSamplerStateHook<1>);  // D3DDevice_SetSamplerState_AddressV  // katamari-nx: N&B sub_821DB8C8, sampler state 1 setter (state tables, this game index 1)  // ac1-nx: Katamari sub_824DDC80, Kane & Lynch sub_82589B28
BANJO_RENUT_HOOK(sub_821372D8, SetSamplerStateHook<2>);  // D3DDevice_SetSamplerState_AddressW  // katamari-nx: N&B sub_82636C30, sampler state 2 setter (state tables, this game index 2)  // ac1-nx: Katamari sub_824DDCD0, Kane & Lynch sub_82589B78
BANJO_RENUT_HOOK(sub_8214BBA0, SetSamplerStateHook<3>);  // D3DDevice_SetSamplerState_BorderColor  // katamari-nx: N&B sub_82636B90, sampler state 3 setter (state tables, this game index 3)  // ac1-nx: Katamari sub_824DDBC0, Kane & Lynch sub_82589A68
BANJO_RENUT_HOOK(sub_82134BE8, SetSamplerStateHook<4>);  // D3DDevice_SetSamplerState_MagFilter  // katamari-nx: N&B sub_821FE308, sampler state 4 setter (state tables, this game index 4)  // ac1-nx: Katamari sub_824DD680, Kane & Lynch sub_82589528
BANJO_RENUT_HOOK(sub_82134CA8, SetSamplerStateHook<5>);  // D3DDevice_SetSamplerState_MinFilter  // katamari-nx: N&B sub_821FE3D0, sampler state 5 setter (state tables, this game index 5)  // ac1-nx: Katamari sub_824DD4F0, Kane & Lynch sub_82589398
BANJO_RENUT_HOOK(sub_82137310, SetSamplerStateHook<6>);  // D3DDevice_SetSamplerState_MipFilter  // katamari-nx: N&B sub_8225D108, sampler state 6 setter (state tables, this game index 6)  // ac1-nx: Katamari sub_824DD810, Kane & Lynch sub_825896B8
BANJO_RENUT_HOOK(sub_82134D68, SetSamplerStateHook<7>);  // D3DDevice_SetSamplerState_MipMapLodBias  // katamari-nx: N&B sub_82636A58, sampler state 7 setter (state tables, this game index 7)  // ac1-nx: Katamari sub_824DDA20, Kane & Lynch sub_825898C8
BANJO_RENUT_HOOK(sub_82134DC8, SetSamplerStateHook<8>);  // D3DDevice_SetSamplerState_MaxMipLevel  // katamari-nx: N&B sub_821FE6D8, sampler state 8 setter (state tables, this game index 8)  // ac1-nx: Katamari sub_824DDAC0, Kane & Lynch sub_82589968
BANJO_RENUT_HOOK(sub_82134E38, SetSamplerStateHook<9>);  // D3DDevice_SetSamplerState_MaxAnisotropy  // katamari-nx: N&B sub_82636938, sampler state 9 setter (state tables, this game index 9)  // ac1-nx: Katamari sub_824DD900, Kane & Lynch sub_825897A8
BANJO_RENUT_HOOK(sub_82134EA0, SetSamplerStateHook<10>);  // D3DDevice_SetSamplerState_MagFilterZ  // katamari-nx: N&B sub_826367D8, sampler state 10 setter (state tables, this game index 10)  // ac1-nx: Katamari sub_824DD778, Kane & Lynch sub_82589620
BANJO_RENUT_HOOK(sub_82134F28, SetSamplerStateHook<11>);  // D3DDevice_SetSamplerState_MinFilterZ  // katamari-nx: N&B sub_826366F8, sampler state 11 setter (state tables, this game index 11)  // ac1-nx: Katamari sub_824DD5E8, Kane & Lynch sub_82589490
BANJO_RENUT_HOOK(sub_82134FB0, SetSamplerStateHook<12>);  // D3DDevice_SetSamplerState_SeparateZFilterEnable  // katamari-nx: N&B sub_82636890, sampler state 12 setter (state tables, this game index 12)  // ac1-nx: Katamari sub_824DD868, Kane & Lynch sub_82589710
BANJO_RENUT_HOOK(sub_82135038, SetSamplerStateHook<13>);  // D3DDevice_SetSamplerState_MinMipLevel  // katamari-nx: N&B sub_82636B10, sampler state 13 setter (state tables, this game index 13)  // ac1-nx: Katamari sub_824DDB40, Kane & Lynch sub_825899E8
BANJO_RENUT_HOOK(sub_8214BC58, SetSamplerStateHook<14>);  // D3DDevice_SetSamplerState_TrilinearThreshold  // katamari-nx: N&B sub_82636C80, sampler state 14 setter (state tables, this game index 14)  // ac1-nx: Katamari sub_824DDD20, Kane & Lynch sub_82589BC8
BANJO_RENUT_HOOK(sub_821350A8, SetSamplerStateHook<15>);  // D3DDevice_SetSamplerState_AnisotropyBias  // katamari-nx: N&B sub_826369B0, sampler state 15 setter (state tables, this game index 15)  // ac1-nx: Katamari sub_824DD978, Kane & Lynch sub_82589820
BANJO_RENUT_HOOK(sub_8214BCB0, SetSamplerStateHook<16>);  // D3DDevice_SetSamplerState_HGradientExpBias  // katamari-nx: N&B sub_82636CD8, sampler state 16 setter (state tables, this game index 16)  // ac1-nx: Katamari sub_824DDD78, Kane & Lynch sub_82589C20
BANJO_RENUT_HOOK(sub_8214BD08, SetSamplerStateHook<17>);  // D3DDevice_SetSamplerState_VGradientExpBias  // katamari-nx: N&B sub_82636D30, sampler state 17 setter (state tables, this game index 17)  // ac1-nx: Katamari sub_824DDDD0, Kane & Lynch sub_82589C78
BANJO_RENUT_HOOK(sub_8214BD60, SetSamplerStateHook<18>);  // D3DDevice_SetSamplerState_WhiteBorderColorW  // katamari-nx: N&B sub_82636D88, sampler state 18 setter (state tables, this game index 18)  // ac1-nx: Katamari sub_824DDE28, Kane & Lynch sub_82589CD0
BANJO_RENUT_HOOK(sub_8214BDB8, SetSamplerStateHook<19>);  // D3DDevice_SetSamplerState_PointBorderEnable  // katamari-nx: N&B sub_82636DE0, sampler state 19 setter (state tables, this game index 19)  // ac1-nx: Katamari sub_824DDE80, Kane & Lynch sub_82589D28

BANJO_RENUT_HOOK(sub_82135108, D3DDevice_SetTexture_hook);  // D3DDevice_SetTexture  // katamari-nx: N&B sub_821FE558, signature 0.82 (next 0.39)  // ac1-nx: Katamari sub_824D2640, Kane & Lynch sub_825935B8
BANJO_RENUT_UNHOOKED_HOOK(sub_824A3D40, D3DDevice_SetTexture_hook);  // D3DDevice_SetTexture_Inline  // katamari-nx: N&B sub_82BF2578, signature 1.00 (next 0.71)  // ac1-nx: not in this game
// ac1-nx: D3D9LTCG made OffsetInBytes (r6) 0 a constant here (every call passes it, but the function does not read it).
BANJO_RENUT_HOOK_RAW(sub_821375D8) {  // D3DDevice_SetStreamSource
  // (Port 1402's short way, RENUT_QUICK_HOOK's lines with the offset 0.)
  if (const u64 plain = ::renut::gpu::native::g_setter_hot.plain; u32(plain) == ctx.r3.u32) [[likely]] {
    const ::renut::gpu::native::setters::PlainDevice d(plain, base);
    if (::renut::gpu::native::setters::PlainSetStreamSource(d, ctx.r4.u32, ctx.r5.u32, 0, ctx.r7.u32)) [[likely]]
      return;
  }
  D3DDevice_SetStreamSource_hook(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 0, ctx.r7.u32);
}
BANJO_RENUT_HOOK(sub_82138858, D3DDevice_SetIndices_hook);  // D3DDevice_SetIndices  // katamari-nx: N&B sub_821DE438, signature 0.76 (next 0.34)  // ac1-nx: Katamari sub_824DE188, Kane & Lynch sub_8258A100
BANJO_RENUT_UNHOOKED_HOOK(sub_824D4B48, D3DDevice_SetVertexDeclaration_hook);  // D3DDevice_SetVertexDeclaration  // katamari-nx: N&B sub_821D5060, D3DDevice_SetVertexDeclaration: 5 instructions, VertexDeclaration +11812 (N&B +11824); sig 0.67/0.43  // ac1-nx: not in this game
BANJO_RENUT_HOOK(sub_82136298, D3DDevice_SetViewport_hook);  // D3DDevice_SetViewport  // katamari-nx: N&B sub_821F2090, D3DDevice_SetViewport: sig 0.63/0.30  // ac1-nx: Katamari sub_824DE730, Kane & Lynch sub_82589E88
BANJO_RENUT_HOOK(sub_82136030, D3D_SetViewport_hook);  // D3D_SetViewport  // katamari-nx: N&B sub_821F2110, D3D_SetViewport: sig 0.64/0.27  // ac1-nx: Katamari sub_824DE4B8, Kane & Lynch sub_825877D8
BANJO_RENUT_HOOK(sub_82134480, D3DDevice_SetScissorRect_hook);  // D3DDevice_SetScissorRect  // katamari-nx: N&B sub_821F2368, D3DDevice_SetScissorRect: Present's tail calls it; sig 0.49/0.24  // ac1-nx: Katamari sub_824DDEE0, Kane & Lynch sub_82589D88
BANJO_RENUT_HOOK(sub_82130128, D3D_SetSurfaceClip_hook);  // D3D_SetSurfaceClip  // katamari-nx: N&B sub_821F2460, signature 0.83 (next 0.37)  // ac1-nx: Katamari sub_824DB8C8, Kane & Lynch sub_825874F8
BANJO_RENUT_HOOK(sub_82135958, D3DDevice_SetRenderTarget_hook);  // D3DDevice_SetRenderTarget  // katamari-nx: N&B sub_82248BD0, D3DDevice_SetRenderTarget: InitializePresentationParameters calls it after CreateSurface, as N&B's; sig 0.62/0.31  // ac1-nx: Katamari sub_824DE868, Kane & Lynch sub_8258A190
BANJO_RENUT_HOOK(sub_82135CC0, D3DDevice_SetDepthStencilSurface_hook);  // D3DDevice_SetDepthStencilSurface  // katamari-nx: N&B sub_82248FB0, D3DDevice_SetDepthStencilSurface: likewise after the depth surface; sig 0.71/0.30  // ac1-nx: Katamari sub_824DEBD0, Kane & Lynch sub_8258A4F8
BANJO_RENUT_HOOK(sub_82135F98, D3D_SetSurfaceInfo_hook);  // D3D_SetSurfaceInfo  // katamari-nx: N&B sub_82248F20, D3D_SetSurfaceInfo: sig 0.57/0.19; full viewport 0x820FAEB4  // ac1-nx: Katamari sub_824DE7D0, Kane & Lynch sub_82587460
BANJO_RENUT_HOOK(sub_8215D1A8, D3DDevice_SetPredication_hook);  // D3DDevice_SetPredication  // katamari-nx: N&B sub_821F9A48, D3DDevice_SetPredication: sig 0.69 (SetCommandBufferPredication's best is the same function at 0.63: XDK 2.0.5632 has one)  // ac1-nx: Katamari sub_824EFA58, Kane & Lynch sub_8259C358
// ac1-nx: D3D9LTCG made RunPredication (r5) 0 a constant here (every call passes it, but the function does not read it).
BANJO_RENUT_HOOK_RAW(sub_82154580) {  // D3DDevice_SetCommandBufferPredication
  D3DDevice_SetCommandBufferPredication_hook(ctx.r3.u32, ctx.r4.u32, 0);
}
// ac1-nx: D3D9LTCG made Flags (r4) 0 a constant here (every call passes it, but the function does not read it).
BANJO_RENUT_HOOK_RAW(sub_8214E610) {  // D3DDevice_SetShaderGPRAllocation
  D3DDevice_SetShaderGPRAllocation_hook(ctx.r3.u32, 0, ctx.r5.u32, ctx.r6.u32);
}
BANJO_RENUT_HOOK(sub_8214DF78, D3D_CleanupGprAllocationSetup_hook);  // D3D_CleanupGprAllocationSetup  // katamari-nx: N&B sub_82637208, signature 0.98 (next 0.13)  // ac1-nx: Katamari sub_824D3FE0, Kane & Lynch sub_8258AB30
BANJO_RENUT_HOOK(sub_821525D8, D3DDevice_SetScreenExtentQueryMode_hook);  // D3DDevice_SetScreenExtentQueryMode  // katamari-nx: N&B sub_826414C0, signature 1.00 (next 0.75)  // ac1-nx: Katamari sub_824E67C8, Kane & Lynch sub_825947F0
BANJO_RENUT_UNHOOKED_HOOK(sub_824D0488, D3DDevice_UnsetAll_hook);  // D3DDevice_UnsetAll  // katamari-nx: N&B sub_82634C10, signature 0.81 (next 0.34)  // ac1-nx: not in this game
BANJO_RENUT_HOOK(sub_82130000, D3D_ResetAllState_hook);  // D3D_ResetAllState  // katamari-nx: N&B sub_82255C98, D3D_ResetAllState: sig 0.73/0.33; the device init sub_824E18D0 calls it last  // ac1-nx: Katamari sub_824DE3C0, Kane & Lynch sub_82587338
BANJO_RENUT_UNHOOKED_HOOK_SHARED(sub_82634B90, D3D_InvalidateConstants_hook);  // D3D_InvalidateConstants  // katamari-nx: not hooked (D3D_InvalidateConstants: ambiguous (0.65 / 0.61))
BANJO_RENUT_HOOK(sub_82151098, D3DDevice_BlockUntilIdle_hook);  // D3DDevice_BlockUntilIdle  // katamari-nx: N&B sub_82640010, signature 0.87 (next 0.63)  // ac1-nx: Katamari sub_824E0518, Kane & Lynch sub_8259AB00
// Through a thunk (j_D3DDevice_SetRenderTarget 0x82636EC8).
BANJO_RENUT_UNHOOKED_HOOK(sub_82636EC8, D3DDevice_SetRenderTarget_hook);  // D3DDevice_SetRenderTarget_Thunk  // katamari-nx: not hooked (signature too weak or ambiguous (sub_8257F318 1.00, next 1.00))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636ED0, D3DDevice_GetRenderTarget_hook);  // D3DDevice_GetRenderTarget  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824B12B8 0.63, next 0.63))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636F10, D3DDevice_GetDepthStencilSurface_hook);  // D3DDevice_GetDepthStencilSurface  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824B12B8 0.69, next 0.69))
BANJO_RENUT_UNHOOKED_HOOK(sub_82636E40, D3DDevice_GetStreamSource_hook);  // D3DDevice_GetStreamSource  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DE100 0.56, next 0.42))
BANJO_RENUT_UNHOOKED_HOOK(sub_82244B18, D3DDevice_GetViewport_hook);  // D3DDevice_GetViewport  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DC1A0 0.20, next 0.11))
BANJO_RENUT_UNHOOKED_HOOK(sub_826370E8, D3DDevice_SetClipPlane_hook);  // D3DDevice_SetClipPlane  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D5048 0.34, next 0.33))
BANJO_RENUT_UNHOOKED_HOOK(sub_82637138, D3DDevice_SetVertexFetchConstant_hook);  // D3DDevice_SetVertexFetchConstant  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824DE100 0.38, next 0.29))
BANJO_RENUT_HOOK(sub_82135758, D3DDevice_SetVertexShaderConstantB_hook);  // D3DDevice_SetVertexShaderConstantB  // katamari-nx: N&B sub_821F0B40, signature 0.84 (next 0.77)  // ac1-nx: Katamari sub_824D4470, Kane & Lynch sub_8258B4E8
BANJO_RENUT_HOOK(sub_821358F8, D3DDevice_SetPixelShaderConstantB_hook);  // D3DDevice_SetPixelShaderConstantB  // katamari-nx: N&B sub_82237208, signature 0.84 (next 0.77)  // ac1-nx: Katamari sub_824D44D0, Kane & Lynch sub_8258B548
BANJO_RENUT_UNHOOKED_HOOK(sub_826374B0, D3DDevice_SetVertexShaderConstantI_hook);  // D3DDevice_SetVertexShaderConstantI  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D4588 0.33, next 0.33))
BANJO_RENUT_UNHOOKED_HOOK(sub_82637500, D3DDevice_SetPixelShaderConstantI_hook);  // D3DDevice_SetPixelShaderConstantI  // katamari-nx: not hooked (signature too weak or ambiguous (sub_824D4588 0.33, next 0.33))
BANJO_RENUT_UNHOOKED_HOOK(sub_8263ED90, D3DDevice_EndIndexedVertices_hook);  // D3DDevice_EndIndexedVertices  // katamari-nx: not hooked (signature too weak or ambiguous (sub_8255A1E8 0.63, next 0.31))

// Render state getters, by their index in N&B's table (off_82E506F0, field 0).
BANJO_RENUT_HOOK(sub_8214ADA0, GetRenderStateHook<10>);  // D3DDevice_GetRenderState_ZEnable  // katamari-nx: N&B sub_82635778, render state 10 getter (state tables, this game index 10)  // ac1-nx: Katamari sub_824DC330, Kane & Lynch sub_825881C8
BANJO_RENUT_HOOK(sub_8214AE00, GetRenderStateHook<11>);  // D3DDevice_GetRenderState_ZFunc  // katamari-nx: N&B sub_826357B0, render state 11 getter (state tables, this game index 11)  // ac1-nx: Katamari sub_824DC390, Kane & Lynch sub_82588228
BANJO_RENUT_HOOK(sub_8214ADC8, GetRenderStateHook<12>);  // D3DDevice_GetRenderState_ZWriteEnable  // katamari-nx: N&B sub_826357A0, render state 12 getter (state tables, this game index 12)  // ac1-nx: Katamari sub_824DC358, Kane & Lynch sub_825881F0
BANJO_RENUT_HOOK(sub_8214AAB0, GetRenderStateHook<13>);  // D3DDevice_GetRenderState_FillMode  // katamari-nx: N&B sub_82635488, render state 13 getter (state tables, this game index 13)  // ac1-nx: Katamari sub_824DBBF8, Kane & Lynch sub_82587A90
BANJO_RENUT_HOOK(sub_8214AA80, GetRenderStateHook<14>);  // D3DDevice_GetRenderState_CullMode  // katamari-nx: N&B sub_82635478, render state 14 getter (state tables, this game index 14)  // ac1-nx: Katamari sub_824DBBC8, Kane & Lynch sub_82587A60
BANJO_RENUT_HOOK(sub_8214AAF8, GetRenderStateHook<15>);  // D3DDevice_GetRenderState_AlphaBlendEnable  // katamari-nx: N&B sub_826354D0, render state 15 getter (state tables, this game index 15)  // ac1-nx: Katamari sub_824DBCC0, Kane & Lynch sub_82587B58
BANJO_RENUT_HOOK(sub_8214AB68, GetRenderStateHook<16>);  // D3DDevice_GetRenderState_SeparateAlphaBlendEnable  // katamari-nx: N&B sub_82635540, render state 16 getter (state tables, this game index 16)  // ac1-nx: Katamari sub_824DC058, Kane & Lynch sub_82587EF0
BANJO_RENUT_HOOK(sub_8214AC10, GetRenderStateHook<17>);  // D3DDevice_GetRenderState_BlendFactor  // katamari-nx: N&B sub_826355E8, render state 17 getter (state tables, this game index 17)  // ac1-nx: Katamari sub_824DC1A0, Kane & Lynch sub_82588038
BANJO_RENUT_HOOK(sub_8214AB18, GetRenderStateHook<18>);  // D3DDevice_GetRenderState_SrcBlend  // katamari-nx: N&B sub_826354F0, render state 18 getter (state tables, this game index 18)  // ac1-nx: Katamari sub_824DBDE0, Kane & Lynch sub_82587C78
BANJO_RENUT_HOOK(sub_8214AB28, GetRenderStateHook<19>);  // D3DDevice_GetRenderState_DestBlend  // katamari-nx: N&B sub_82635500, render state 19 getter (state tables, this game index 19)  // ac1-nx: Katamari sub_824DBE70, Kane & Lynch sub_82587D08
BANJO_RENUT_HOOK(sub_8214AB08, GetRenderStateHook<20>);  // D3DDevice_GetRenderState_BlendOp  // katamari-nx: N&B sub_826354E0, render state 20 getter (state tables, this game index 20)  // ac1-nx: Katamari sub_824DBD50, Kane & Lynch sub_82587BE8
BANJO_RENUT_HOOK(sub_8214AB48, GetRenderStateHook<21>);  // D3DDevice_GetRenderState_SrcBlendAlpha  // katamari-nx: N&B sub_82635520, render state 21 getter (state tables, this game index 21)  // ac1-nx: Katamari sub_824DBF50, Kane & Lynch sub_82587DE8
BANJO_RENUT_HOOK(sub_8214AB58, GetRenderStateHook<22>);  // D3DDevice_GetRenderState_DestBlendAlpha  // katamari-nx: N&B sub_82635530, render state 22 getter (state tables, this game index 22)  // ac1-nx: Katamari sub_824DBFC0, Kane & Lynch sub_82587E58
BANJO_RENUT_HOOK(sub_8214AB38, GetRenderStateHook<23>);  // D3DDevice_GetRenderState_BlendOpAlpha  // katamari-nx: N&B sub_82635510, render state 23 getter (state tables, this game index 23)  // ac1-nx: Katamari sub_824DBEE0, Kane & Lynch sub_82587D78
BANJO_RENUT_HOOK(sub_8214AAE8, GetRenderStateHook<24>);  // D3DDevice_GetRenderState_AlphaTestEnable  // katamari-nx: N&B sub_826354C0, render state 24 getter (state tables, this game index 24)  // ac1-nx: Katamari sub_824DBC30, Kane & Lynch sub_82587AC8
BANJO_RENUT_HOOK(sub_8214ABB0, GetRenderStateHook<25>);  // D3DDevice_GetRenderState_AlphaRef  // katamari-nx: N&B sub_82635588, render state 25 getter (state tables, this game index 25)  // ac1-nx: Katamari sub_824DC0A0, Kane & Lynch sub_82587F38
BANJO_RENUT_HOOK(sub_8214AC00, GetRenderStateHook<26>);  // D3DDevice_GetRenderState_AlphaFunc  // katamari-nx: N&B sub_826355D8, render state 26 getter (state tables, this game index 26)  // ac1-nx: Katamari sub_824DC0F0, Kane & Lynch sub_82587F88
BANJO_RENUT_HOOK(sub_8214AE48, GetRenderStateHook<27>);  // D3DDevice_GetRenderState_StencilEnable  // katamari-nx: N&B sub_826357F8, render state 27 getter (state tables, this game index 27)  // ac1-nx: Katamari sub_824DC3D8, Kane & Lynch sub_82588270
BANJO_RENUT_HOOK(sub_8214AE78, GetRenderStateHook<28>);  // D3DDevice_GetRenderState_TwoSidedStencilMode  // katamari-nx: N&B sub_82635828, render state 28 getter (state tables, this game index 28)  // ac1-nx: Katamari sub_824DC408, Kane & Lynch sub_825882A0
BANJO_RENUT_HOOK(sub_8214AEE0, GetRenderStateHook<29>);  // D3DDevice_GetRenderState_StencilFail  // katamari-nx: N&B sub_82635890, render state 29 getter (state tables, this game index 29)  // ac1-nx: Katamari sub_824DC470, Kane & Lynch sub_82588308
BANJO_RENUT_HOOK(sub_8214AF18, GetRenderStateHook<30>);  // D3DDevice_GetRenderState_StencilZFail  // katamari-nx: N&B sub_826358C8, render state 30 getter (state tables, this game index 30)  // ac1-nx: Katamari sub_824DC4A8, Kane & Lynch sub_82588340
BANJO_RENUT_HOOK(sub_8214AF48, GetRenderStateHook<31>);  // D3DDevice_GetRenderState_StencilPass  // katamari-nx: N&B sub_826358F8, render state 31 getter (state tables, this game index 31)  // ac1-nx: Katamari sub_824DC4D8, Kane & Lynch sub_82588370
BANJO_RENUT_HOOK(sub_8214AEA8, GetRenderStateHook<32>);  // D3DDevice_GetRenderState_StencilFunc  // katamari-nx: N&B sub_82635858, render state 32 getter (state tables, this game index 32)  // ac1-nx: Katamari sub_824DC438, Kane & Lynch sub_825882D0
BANJO_RENUT_HOOK(sub_8214B040, GetRenderStateHook<33>);  // D3DDevice_GetRenderState_StencilRef  // katamari-nx: N&B sub_826359F0, render state 33 getter (state tables, this game index 33)  // ac1-nx: Katamari sub_824DC5D0, Kane & Lynch sub_82588468
BANJO_RENUT_HOOK(sub_8214B060, GetRenderStateHook<34>);  // D3DDevice_GetRenderState_StencilMask  // katamari-nx: N&B sub_82635A10, render state 34 getter (state tables, this game index 34)  // ac1-nx: Katamari sub_824DC5F0, Kane & Lynch sub_82588488
BANJO_RENUT_HOOK(sub_8214B080, GetRenderStateHook<35>);  // D3DDevice_GetRenderState_StencilWriteMask  // katamari-nx: N&B sub_82635A30, render state 35 getter (state tables, this game index 35)  // ac1-nx: Katamari sub_824DC610, Kane & Lynch sub_825884A8
BANJO_RENUT_HOOK(sub_8214AFB0, GetRenderStateHook<36>);  // D3DDevice_GetRenderState_CCWStencilFail  // katamari-nx: N&B sub_82635960, render state 36 getter (state tables, this game index 36)  // ac1-nx: Katamari sub_824DC540, Kane & Lynch sub_825883D8
BANJO_RENUT_HOOK(sub_8214AFE8, GetRenderStateHook<37>);  // D3DDevice_GetRenderState_CCWStencilZFail  // katamari-nx: N&B sub_82635998, render state 37 getter (state tables, this game index 37)  // ac1-nx: Katamari sub_824DC578, Kane & Lynch sub_82588410
BANJO_RENUT_HOOK(sub_8214B018, GetRenderStateHook<38>);  // D3DDevice_GetRenderState_CCWStencilPass  // katamari-nx: N&B sub_826359C8, render state 38 getter (state tables, this game index 38)  // ac1-nx: Katamari sub_824DC5A8, Kane & Lynch sub_82588440
BANJO_RENUT_HOOK(sub_8214AF78, GetRenderStateHook<39>);  // D3DDevice_GetRenderState_CCWStencilFunc  // katamari-nx: N&B sub_82635928, render state 39 getter (state tables, this game index 39)  // ac1-nx: Katamari sub_824DC508, Kane & Lynch sub_825883A0
BANJO_RENUT_HOOK(sub_8214B0A0, GetRenderStateHook<40>);  // D3DDevice_GetRenderState_CCWStencilRef  // katamari-nx: N&B sub_82635A50, render state 40 getter (state tables, this game index 40)  // ac1-nx: Katamari sub_824DC630, Kane & Lynch sub_825884C8
BANJO_RENUT_HOOK(sub_8214B0C0, GetRenderStateHook<41>);  // D3DDevice_GetRenderState_CCWStencilMask  // katamari-nx: N&B sub_82635A70, render state 41 getter (state tables, this game index 41)  // ac1-nx: Katamari sub_824DC650, Kane & Lynch sub_825884E8
BANJO_RENUT_HOOK(sub_8214B0E0, GetRenderStateHook<42>);  // D3DDevice_GetRenderState_CCWStencilWriteMask  // katamari-nx: N&B sub_82635A90, render state 42 getter (state tables, this game index 42)  // ac1-nx: Katamari sub_824DC670, Kane & Lynch sub_82588508
BANJO_RENUT_HOOK(sub_8214B0E8, GetRenderStateHook<43>);  // D3DDevice_GetRenderState_ClipPlaneEnable  // katamari-nx: N&B sub_82635A98, render state 43 getter (state tables, this game index 43)  // ac1-nx: Katamari sub_824DC6B8, Kane & Lynch sub_82588550
BANJO_RENUT_HOOK(sub_8214B2A0, GetRenderStateHook<44>);  // D3DDevice_GetRenderState_PointSize  // katamari-nx: N&B sub_82635D10, render state 44 getter (state tables, this game index 44)  // ac1-nx: Katamari sub_824DC9F0, Kane & Lynch sub_82588898
BANJO_RENUT_HOOK(sub_8214B2B0, GetRenderStateHook<45>);  // D3DDevice_GetRenderState_PointSizeMin  // katamari-nx: N&B sub_82635D68, render state 45 getter (state tables, this game index 45)  // ac1-nx: Katamari sub_824DCA48, Kane & Lynch sub_825888F0
BANJO_RENUT_HOOK(sub_8214B298, GetRenderStateHook<46>);  // D3DDevice_GetRenderState_PointSpriteEnable  // katamari-nx: N&B sub_82635CB8, render state 46 getter (state tables, this game index 46)  // ac1-nx: Katamari sub_824DC998, Kane & Lynch sub_82588840
BANJO_RENUT_HOOK(sub_8214B2C0, GetRenderStateHook<47>);  // D3DDevice_GetRenderState_PointSizeMax  // katamari-nx: N&B sub_82635D78, render state 47 getter (state tables, this game index 47)  // ac1-nx: Katamari sub_824DCAA0, Kane & Lynch sub_82588948
BANJO_RENUT_HOOK(sub_8214B160, GetRenderStateHook<48>);  // D3DDevice_GetRenderState_MultiSampleAntiAlias  // katamari-nx: N&B sub_82635BB8, render state 48 getter (state tables, this game index 48)  // ac1-nx: Katamari sub_824DC860, Kane & Lynch sub_82588708
BANJO_RENUT_HOOK(sub_8214B188, GetRenderStateHook<49>);  // D3DDevice_GetRenderState_MultiSampleMask  // katamari-nx: N&B sub_82635BE0, render state 49 getter (state tables, this game index 49)  // ac1-nx: Katamari sub_824DC888, Kane & Lynch sub_82588730
BANJO_RENUT_HOOK(sub_8214B108, GetRenderStateHook<50>);  // D3DDevice_GetRenderState_ScissorTestEnable  // katamari-nx: N&B sub_82635AB8, render state 50 getter (state tables, this game index 50)  // ac1-nx: Katamari sub_824DC6C8, Kane & Lynch sub_82588570
BANJO_RENUT_HOOK(sub_8214B110, GetRenderStateHook<51>);  // D3DDevice_GetRenderState_SlopeScaleDepthBias  // katamari-nx: N&B sub_82635B68, render state 51 getter (state tables, this game index 51)  // ac1-nx: Katamari sub_824DC778, Kane & Lynch sub_82588620
BANJO_RENUT_HOOK(sub_8214B130, GetRenderStateHook<52>);  // D3DDevice_GetRenderState_DepthBias  // katamari-nx: N&B sub_82635B88, render state 52 getter (state tables, this game index 52)  // ac1-nx: Katamari sub_824DC830, Kane & Lynch sub_825886D8
BANJO_RENUT_HOOK(sub_8214B1C8, GetRenderStateHook<53>);  // D3DDevice_GetRenderState_ColorWriteEnable  // katamari-nx: N&B sub_82635BE8, render state 53 getter (state tables, this game index 53)  // ac1-nx: Katamari sub_824DC8C8, Kane & Lynch sub_82588770
BANJO_RENUT_HOOK(sub_8214B208, GetRenderStateHook<54>);  // D3DDevice_GetRenderState_ColorWriteEnable1  // katamari-nx: N&B sub_82635C28, render state 54 getter (state tables, this game index 54)  // ac1-nx: Katamari sub_824DC908, Kane & Lynch sub_825887B0
BANJO_RENUT_HOOK(sub_8214B248, GetRenderStateHook<55>);  // D3DDevice_GetRenderState_ColorWriteEnable2  // katamari-nx: N&B sub_82635C68, render state 55 getter (state tables, this game index 55)  // ac1-nx: Katamari sub_824DC948, Kane & Lynch sub_825887F0
BANJO_RENUT_HOOK(sub_8214B288, GetRenderStateHook<56>);  // D3DDevice_GetRenderState_ColorWriteEnable3  // katamari-nx: N&B sub_82635CA8, render state 56 getter (state tables, this game index 56)  // ac1-nx: Katamari sub_824DC988, Kane & Lynch sub_82588830
BANJO_RENUT_HOOK(sub_8214B6F8, GetRenderStateHook<57>);  // D3DDevice_GetRenderState_TessellationMode  // katamari-nx: N&B sub_826363F0, render state 57 getter (state tables, this game index 57)  // ac1-nx: Katamari sub_824DD1B8, Kane & Lynch sub_82589060
BANJO_RENUT_HOOK(sub_8214B688, GetRenderStateHook<58>);  // D3DDevice_GetRenderState_MinTessellationLevel  // katamari-nx: N&B sub_82636380, render state 58 getter (state tables, this game index 58)  // ac1-nx: Katamari sub_824DD148, Kane & Lynch sub_82588FF0
BANJO_RENUT_HOOK(sub_8214B6C0, GetRenderStateHook<59>);  // D3DDevice_GetRenderState_MaxTessellationLevel  // katamari-nx: N&B sub_826363B8, render state 59 getter (state tables, this game index 59)  // ac1-nx: Katamari sub_824DD180, Kane & Lynch sub_82589028
BANJO_RENUT_HOOK(sub_8214B530, GetRenderStateHook<60>);  // D3DDevice_GetRenderState_Wrap0  // katamari-nx: N&B sub_82635FE8, render state 60 getter (state tables, this game index 60)  // ac1-nx: Katamari sub_824DCD10, Kane & Lynch sub_82588BB8
BANJO_RENUT_HOOK(sub_8214B540, GetRenderStateHook<61>);  // D3DDevice_GetRenderState_Wrap1  // katamari-nx: N&B sub_82635FF8, render state 61 getter (state tables, this game index 61)  // ac1-nx: Katamari sub_824DCD20, Kane & Lynch sub_82588BC8
BANJO_RENUT_HOOK(sub_8214B550, GetRenderStateHook<62>);  // D3DDevice_GetRenderState_Wrap2  // katamari-nx: N&B sub_82636008, render state 62 getter (state tables, this game index 62)  // ac1-nx: Katamari sub_824DCD30, Kane & Lynch sub_82588BD8
BANJO_RENUT_HOOK(sub_8214B560, GetRenderStateHook<63>);  // D3DDevice_GetRenderState_Wrap3  // katamari-nx: N&B sub_82636018, render state 63 getter (state tables, this game index 63)  // ac1-nx: Katamari sub_824DCD40, Kane & Lynch sub_82588BE8
BANJO_RENUT_HOOK(sub_8214B570, GetRenderStateHook<64>);  // D3DDevice_GetRenderState_Wrap4  // katamari-nx: N&B sub_82636028, render state 64 getter (state tables, this game index 64)  // ac1-nx: Katamari sub_824DCD50, Kane & Lynch sub_82588BF8
BANJO_RENUT_HOOK(sub_8214B580, GetRenderStateHook<65>);  // D3DDevice_GetRenderState_Wrap5  // katamari-nx: N&B sub_82636038, render state 65 getter (state tables, this game index 65)  // ac1-nx: Katamari sub_824DCD60, Kane & Lynch sub_82588C08
BANJO_RENUT_HOOK(sub_8214B590, GetRenderStateHook<66>);  // D3DDevice_GetRenderState_Wrap6  // katamari-nx: N&B sub_82636048, render state 66 getter (state tables, this game index 66)  // ac1-nx: Katamari sub_824DCD70, Kane & Lynch sub_82588C18
BANJO_RENUT_HOOK(sub_8214B5A0, GetRenderStateHook<67>);  // D3DDevice_GetRenderState_Wrap7  // katamari-nx: N&B sub_82636058, render state 67 getter (state tables, this game index 67)  // ac1-nx: Katamari sub_824DCD80, Kane & Lynch sub_82588C28
BANJO_RENUT_HOOK(sub_8214B5B0, GetRenderStateHook<68>);  // D3DDevice_GetRenderState_Wrap8  // katamari-nx: N&B sub_82636068, render state 68 getter (state tables, this game index 68)  // ac1-nx: Katamari sub_824DCD90, Kane & Lynch sub_82588C38
BANJO_RENUT_HOOK(sub_8214B5C0, GetRenderStateHook<69>);  // D3DDevice_GetRenderState_Wrap9  // katamari-nx: N&B sub_82636078, render state 69 getter (state tables, this game index 69)  // ac1-nx: Katamari sub_824DCDA0, Kane & Lynch sub_82588C48
BANJO_RENUT_HOOK(sub_8214B5D0, GetRenderStateHook<70>);  // D3DDevice_GetRenderState_Wrap10  // katamari-nx: N&B sub_82636088, render state 70 getter (state tables, this game index 70)  // ac1-nx: Katamari sub_824DCDB0, Kane & Lynch sub_82588C58
BANJO_RENUT_HOOK(sub_8214B5E0, GetRenderStateHook<71>);  // D3DDevice_GetRenderState_Wrap11  // katamari-nx: N&B sub_82636098, render state 71 getter (state tables, this game index 71)  // ac1-nx: Katamari sub_824DCDC0, Kane & Lynch sub_82588C68
BANJO_RENUT_HOOK(sub_8214B5F0, GetRenderStateHook<72>);  // D3DDevice_GetRenderState_Wrap12  // katamari-nx: N&B sub_826360A8, render state 72 getter (state tables, this game index 72)  // ac1-nx: Katamari sub_824DCDD0, Kane & Lynch sub_82588C78
BANJO_RENUT_HOOK(sub_8214B600, GetRenderStateHook<73>);  // D3DDevice_GetRenderState_Wrap13  // katamari-nx: N&B sub_826360B8, render state 73 getter (state tables, this game index 73)  // ac1-nx: Katamari sub_824DCDE0, Kane & Lynch sub_82588C88
BANJO_RENUT_HOOK(sub_8214B610, GetRenderStateHook<74>);  // D3DDevice_GetRenderState_Wrap14  // katamari-nx: N&B sub_826360C8, render state 74 getter (state tables, this game index 74)  // ac1-nx: Katamari sub_824DCDF0, Kane & Lynch sub_82588C98
BANJO_RENUT_HOOK(sub_8214B620, GetRenderStateHook<75>);  // D3DDevice_GetRenderState_Wrap15  // katamari-nx: N&B sub_826360D8, render state 75 getter (state tables, this game index 75)  // ac1-nx: Katamari sub_824DCE00, Kane & Lynch sub_82588CA8
BANJO_RENUT_HOOK(sub_8214B630, GetRenderStateHook<76>);  // D3DDevice_GetRenderState_ViewportEnable  // katamari-nx: N&B sub_826360E8, render state 76 getter (state tables, this game index 76)  // ac1-nx: Katamari sub_824DCE50, Kane & Lynch sub_82588CF8
BANJO_RENUT_HOOK(sub_8214B640, GetRenderStateHook<77>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable  // katamari-nx: N&B sub_82636188, render state 77 getter (state tables, this game index 77)  // ac1-nx: Katamari sub_824DCF08, Kane & Lynch sub_82588DB0
BANJO_RENUT_HOOK(sub_8214B648, GetRenderStateHook<78>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable1  // katamari-nx: N&B sub_82636220, render state 78 getter (state tables, this game index 78)  // ac1-nx: Katamari sub_824DCFB8, Kane & Lynch sub_82588E60
BANJO_RENUT_HOOK(sub_8214B650, GetRenderStateHook<79>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable2  // katamari-nx: N&B sub_826362B8, render state 79 getter (state tables, this game index 79)  // ac1-nx: Katamari sub_824DD068, Kane & Lynch sub_82588F10
BANJO_RENUT_HOOK(sub_8214B658, GetRenderStateHook<80>);  // D3DDevice_GetRenderState_HighPrecisionBlendEnable3  // katamari-nx: N&B sub_82636350, render state 80 getter (state tables, this game index 80)  // ac1-nx: Katamari sub_824DD118, Kane & Lynch sub_82588FC0
BANJO_RENUT_HOOK(sub_8214B730, GetRenderStateHook<81>);  // D3DDevice_GetRenderState_HalfPixelOffset  // katamari-nx: N&B sub_82636428, render state 81 getter (state tables, this game index 81)  // ac1-nx: Katamari sub_824DD1F0, Kane & Lynch sub_82589098
BANJO_RENUT_HOOK(sub_8214B760, GetRenderStateHook<82>);  // D3DDevice_GetRenderState_PrimitiveResetEnable  // katamari-nx: N&B sub_82636458, render state 82 getter (state tables, this game index 82)  // ac1-nx: Katamari sub_824DD220, Kane & Lynch sub_825890C8
BANJO_RENUT_HOOK(sub_8214B790, GetRenderStateHook<83>);  // D3DDevice_GetRenderState_PrimitiveResetIndex  // katamari-nx: N&B sub_82636488, render state 83 getter (state tables, this game index 83)  // ac1-nx: Katamari sub_824DD250, Kane & Lynch sub_825890F8
BANJO_RENUT_HOOK(sub_8214B7B8, GetRenderStateHook<84>);  // D3DDevice_GetRenderState_AlphaToMaskEnable  // katamari-nx: N&B sub_826364B0, render state 84 getter (state tables, this game index 84)  // ac1-nx: Katamari sub_824DD278, Kane & Lynch sub_82589120
BANJO_RENUT_HOOK(sub_8214B7E8, GetRenderStateHook<85>);  // D3DDevice_GetRenderState_AlphaToMaskOffsets  // katamari-nx: N&B sub_826364E0, render state 85 getter (state tables, this game index 85)  // ac1-nx: Katamari sub_824DD2A8, Kane & Lynch sub_82589150
BANJO_RENUT_HOOK(sub_8214B828, GetRenderStateHook<86>);  // D3DDevice_GetRenderState_GuardBand_X  // katamari-nx: N&B sub_82636510, render state 86 getter (state tables, this game index 86)  // ac1-nx: Katamari sub_824DD2E8, Kane & Lynch sub_82589190
BANJO_RENUT_HOOK(sub_8214B858, GetRenderStateHook<87>);  // D3DDevice_GetRenderState_GuardBand_Y  // katamari-nx: N&B sub_82636540, render state 87 getter (state tables, this game index 87)  // ac1-nx: Katamari sub_824DD318, Kane & Lynch sub_825891C0
BANJO_RENUT_HOOK(sub_8214B880, GetRenderStateHook<88>);  // D3DDevice_GetRenderState_DiscardBand_X  // katamari-nx: N&B sub_82636568, render state 88 getter (state tables, this game index 88)  // ac1-nx: Katamari sub_824DD340, Kane & Lynch sub_825891E8
BANJO_RENUT_HOOK(sub_8214B8B0, GetRenderStateHook<89>);  // D3DDevice_GetRenderState_DiscardBand_Y  // katamari-nx: N&B sub_82636598, render state 89 getter (state tables, this game index 89)  // ac1-nx: Katamari sub_824DD370, Kane & Lynch sub_82589218
BANJO_RENUT_HOOK(sub_8214B970, GetRenderStateHook<90>);  // D3DDevice_GetRenderState_HiStencilEnable  // katamari-nx: N&B sub_82636600, render state 90 getter (state tables, this game index 90)  // ac1-nx: Katamari sub_824DD430, Kane & Lynch sub_825892D8
BANJO_RENUT_HOOK(sub_8214B9A0, GetRenderStateHook<91>);  // D3DDevice_GetRenderState_HiStencilWriteEnable  // katamari-nx: N&B sub_82636630, render state 91 getter (state tables, this game index 91)  // ac1-nx: Katamari sub_824DD460, Kane & Lynch sub_82589308
BANJO_RENUT_HOOK(sub_8214B9D0, GetRenderStateHook<92>);  // D3DDevice_GetRenderState_HiStencilFunc  // katamari-nx: N&B sub_82636660, render state 92 getter (state tables, this game index 92)  // ac1-nx: Katamari sub_824DD490, Kane & Lynch sub_82589338
BANJO_RENUT_HOOK(sub_8214B9F8, GetRenderStateHook<93>);  // D3DDevice_GetRenderState_HiStencilRef  // katamari-nx: N&B sub_82636688, render state 93 getter (state tables, this game index 93)  // ac1-nx: Katamari sub_824DD4B8, Kane & Lynch sub_82589360
BANJO_RENUT_HOOK(sub_8214BA08, GetRenderStateHook<94>);  // D3DDevice_GetRenderState_PresentInterval  // katamari-nx: N&B sub_82636698, render state 94 getter (state tables, this game index 94)  // ac1-nx: Katamari sub_824DD4C8, Kane & Lynch sub_82589370
BANJO_RENUT_HOOK(sub_8214BA20, GetRenderStateHook<95>);  // D3DDevice_GetRenderState_PresentImmediateThreshold  // katamari-nx: N&B sub_826366B0, render state 95 getter (state tables, this game index 95)  // ac1-nx: Katamari sub_824DD4E0, Kane & Lynch sub_82589388
BANJO_RENUT_HOOK(sub_8214B8D8, GetRenderStateHook<96>);  // D3DDevice_GetRenderState_HiZEnable  // katamari-nx: N&B sub_826365C0, render state 96 getter (state tables, this game index 96)  // ac1-nx: Katamari sub_824DD398, Kane & Lynch sub_82589240
BANJO_RENUT_HOOK(sub_8214B940, GetRenderStateHook<97>);  // D3DDevice_GetRenderState_HiZWriteEnable  // katamari-nx: N&B sub_826365D0, render state 97 getter (state tables, this game index 97)  // ac1-nx: Katamari sub_824DD400, Kane & Lynch sub_825892A8
BANJO_RENUT_HOOK(sub_8214ACB8, GetRenderStateHook<98>);  // D3DDevice_GetRenderState_LastPixel  // katamari-nx: N&B sub_82635688, render state 98 getter (state tables, this game index 98)  // ac1-nx: Katamari sub_824DC248, Kane & Lynch sub_825880E0
BANJO_RENUT_HOOK(sub_8214AD08, GetRenderStateHook<99>);  // D3DDevice_GetRenderState_LineWidth  // katamari-nx: N&B sub_826356D8, render state 99 getter (state tables, this game index 99)  // ac1-nx: Katamari sub_824DC298, Kane & Lynch sub_82588130
BANJO_RENUT_HOOK(sub_8214AD58, GetRenderStateHook<100>);  // D3DDevice_GetRenderState_Buffer2Frames  // katamari-nx: N&B sub_82635730, render state 100 getter (state tables, this game index 100)  // ac1-nx: Katamari sub_824DC2E8, Kane & Lynch sub_82588180

// Sampler state getters (off_82E50BD0, field 0).
BANJO_RENUT_HOOK(sub_8214BC10, GetSamplerStateHook<0>);  // D3DDevice_GetSamplerState_AddressU  // katamari-nx: N&B sub_82636C00, sampler state 0 getter (state tables, this game index 0)  // ac1-nx: Katamari sub_824DDC68, Kane & Lynch sub_82589B10
BANJO_RENUT_HOOK(sub_8214BC28, GetSamplerStateHook<1>);  // D3DDevice_GetSamplerState_AddressV  // katamari-nx: N&B sub_82636C18, sampler state 1 getter (state tables, this game index 1)  // ac1-nx: Katamari sub_824DDCB8, Kane & Lynch sub_82589B60
BANJO_RENUT_HOOK(sub_8214BC40, GetSamplerStateHook<2>);  // D3DDevice_GetSamplerState_AddressW  // katamari-nx: N&B sub_82636C68, sampler state 2 getter (state tables, this game index 2)  // ac1-nx: Katamari sub_824DDD08, Kane & Lynch sub_82589BB0
BANJO_RENUT_HOOK(sub_8214BBF0, GetSamplerStateHook<3>);  // D3DDevice_GetSamplerState_BorderColor  // katamari-nx: N&B sub_82636BD8, sampler state 3 getter (state tables, this game index 3)  // ac1-nx: Katamari sub_824DDC10, Kane & Lynch sub_82589AB8
BANJO_RENUT_HOOK(sub_8214BA78, GetSamplerStateHook<4>);  // D3DDevice_GetSamplerState_MagFilter  // katamari-nx: N&B sub_826367A0, sampler state 4 getter (state tables, this game index 4)  // ac1-nx: Katamari sub_824DD740, Kane & Lynch sub_825895E8
BANJO_RENUT_HOOK(sub_8214BA30, GetSamplerStateHook<5>);  // D3DDevice_GetSamplerState_MinFilter  // katamari-nx: N&B sub_826366C0, sampler state 5 getter (state tables, this game index 5)  // ac1-nx: Katamari sub_824DD5B0, Kane & Lynch sub_82589458
BANJO_RENUT_HOOK(sub_8214BAC0, GetSamplerStateHook<6>);  // D3DDevice_GetSamplerState_MipFilter  // katamari-nx: N&B sub_82636878, sampler state 6 getter (state tables, this game index 6)  // ac1-nx: Katamari sub_824DD850, Kane & Lynch sub_825896F8
BANJO_RENUT_HOOK(sub_8214BB40, GetSamplerStateHook<7>);  // D3DDevice_GetSamplerState_MipMapLodBias  // katamari-nx: N&B sub_82636AB8, sampler state 7 getter (state tables, this game index 7)  // ac1-nx: Katamari sub_824DDA80, Kane & Lynch sub_82589928
BANJO_RENUT_HOOK(sub_8214BB80, GetSamplerStateHook<8>);  // D3DDevice_GetSamplerState_MaxMipLevel  // katamari-nx: N&B sub_82636B00, sampler state 8 getter (state tables, this game index 8)  // ac1-nx: Katamari sub_824DDB30, Kane & Lynch sub_825899D8
BANJO_RENUT_HOOK(sub_8214BAE8, GetSamplerStateHook<9>);  // D3DDevice_GetSamplerState_MaxAnisotropy  // katamari-nx: N&B sub_826369A0, sampler state 9 getter (state tables, this game index 9)  // ac1-nx: Katamari sub_824DD968, Kane & Lynch sub_82589810
BANJO_RENUT_HOOK(sub_8214BAB0, GetSamplerStateHook<10>);  // D3DDevice_GetSamplerState_MagFilterZ  // katamari-nx: N&B sub_82636868, sampler state 10 getter (state tables, this game index 10)  // ac1-nx: Katamari sub_824DD800, Kane & Lynch sub_825896A8
BANJO_RENUT_HOOK(sub_8214BA68, GetSamplerStateHook<11>);  // D3DDevice_GetSamplerState_MinFilterZ  // katamari-nx: N&B sub_82636790, sampler state 11 getter (state tables, this game index 11)  // ac1-nx: Katamari sub_824DD670, Kane & Lynch sub_82589518
BANJO_RENUT_HOOK(sub_8214BAD8, GetSamplerStateHook<12>);  // D3DDevice_GetSamplerState_SeparateZFilterEnable  // katamari-nx: N&B sub_82636928, sampler state 12 getter (state tables, this game index 12)  // ac1-nx: Katamari sub_824DD8F0, Kane & Lynch sub_82589798
BANJO_RENUT_HOOK(sub_8214BB90, GetSamplerStateHook<13>);  // D3DDevice_GetSamplerState_MinMipLevel  // katamari-nx: N&B sub_82636B80, sampler state 13 getter (state tables, this game index 13)  // ac1-nx: Katamari sub_824DDBB0, Kane & Lynch sub_82589A58
BANJO_RENUT_HOOK(sub_8214BC98, GetSamplerStateHook<14>);  // D3DDevice_GetSamplerState_TrilinearThreshold  // katamari-nx: N&B sub_82636CC0, sampler state 14 getter (state tables, this game index 14)  // ac1-nx: Katamari sub_824DDD60, Kane & Lynch sub_82589C08
BANJO_RENUT_HOOK(sub_8214BAF8, GetSamplerStateHook<15>);  // D3DDevice_GetSamplerState_AnisotropyBias  // katamari-nx: N&B sub_82636A10, sampler state 15 getter (state tables, this game index 15)  // ac1-nx: Katamari sub_824DD9D8, Kane & Lynch sub_82589880
BANJO_RENUT_HOOK(sub_8214BCF0, GetSamplerStateHook<16>);  // D3DDevice_GetSamplerState_HGradientExpBias  // katamari-nx: N&B sub_82636D18, sampler state 16 getter (state tables, this game index 16)  // ac1-nx: Katamari sub_824DDDB8, Kane & Lynch sub_82589C60
BANJO_RENUT_HOOK(sub_8214BD48, GetSamplerStateHook<17>);  // D3DDevice_GetSamplerState_VGradientExpBias  // katamari-nx: N&B sub_82636D70, sampler state 17 getter (state tables, this game index 17)  // ac1-nx: Katamari sub_824DDE10, Kane & Lynch sub_82589CB8
BANJO_RENUT_HOOK(sub_8214BDA0, GetSamplerStateHook<18>);  // D3DDevice_GetSamplerState_WhiteBorderColorW  // katamari-nx: N&B sub_82636DC8, sampler state 18 getter (state tables, this game index 18)  // ac1-nx: Katamari sub_824DDE68, Kane & Lynch sub_82589D10
BANJO_RENUT_HOOK(sub_8214BE00, GetSamplerStateHook<19>);  // D3DDevice_GetSamplerState_PointBorderEnable  // katamari-nx: N&B sub_82636E28, sampler state 19 getter (state tables, this game index 19)  // ac1-nx: Katamari sub_824DDEC8, Kane & Lynch sub_82589D70
