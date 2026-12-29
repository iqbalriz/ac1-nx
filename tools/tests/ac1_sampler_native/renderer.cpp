// ac1-nx (2026-12-26): the renderer's side of the test: the hooks at the setters (hooks.inc, cut out of the renderer's own files by
// extract.py), the game's calls through a pointer, and what d3d_native_state.cpp asks of the rest of the renderer and of the SDK.
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/latched_switch.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>

#include "renut_engine/gpu/banjo_renut_select.h"
#include "renut_engine/gpu/d3d/d3d_native.h"
#include "renut_engine/gpu/d3d/d3d_native_setters.h"
#include "renut_engine/gpu/guest/resources.h"
#include "renut_engine/gpu/host_batch.h"
#include "renut_engine/gpu/render/ask_ahead.h"
#include "renut_engine/gpu/render/pass_state.h"
#include "renut_engine/gpu/ssasr_host50.h"

namespace banjo::renut_gpu {
namespace detail {
int8_t g_active = 1;
bool LatchActive() { return g_active > 0; }
}  // namespace detail
std::atomic<int> g_ab_off{0};
int g_ab_off_plain = 0;
}  // namespace banjo::renut_gpu
namespace ssasr::host50 {
Switches g_switches;
std::atomic<bool> g_ready{true};
void LatchSwitches() {  // (a switch nobody set yet: the keys' defaults)
  for (auto& on : g_switches.on)
    if (!on.v) on = true;
  if (!g_switches.verify.v) g_switches.verify = false;
  if (!g_switches.census.v) g_switches.census = false;
  if (!g_switches.marks_checked.v) g_switches.marks_checked = false;
}
std::atomic<uint64_t> g_count[kCountCount];
uint64_t Ticks() { return 0; }
}  // namespace ssasr::host50
namespace renut::gpu::host_batch {
std::atomic<uint64_t> g_count[kCountCount];
#if !defined(RENUT_DIAG_CENSUS_OFF)
bool CensusOn() { return false; }
#endif
}  // namespace renut::gpu::host_batch
bool g_null_clears_fetch = false;  // asura_renut_set_texture_null_clears_fetch, the one setting asked for by name
namespace rex::cvar {
std::optional<size_t> RegisterFlag(FlagEntry) { return std::nullopt; }
void UnregisterFlag(std::string_view) {}
void FlagRegistrar::apply_(std::function<void(FlagEntry&)>) {}
template <>
bool Query<bool>(std::string_view) { return g_null_clears_fetch; }
}  // namespace rex::cvar

void renut::gpu::native::BlockOnFence(u32, u32) {}
// What the setters only ask the cache for lines with (render/ask_ahead.h, guest/command_buffers.h): empty tables, nothing depends on them.
namespace renut::gpu {
static void AskLastBinding(u32) {}
struct SurfaceMemoLines { alignas(64) char lines[256][64]; };  // (render/surfaces.cpp has its fields)
SurfaceMemoLines g_surface_memo_lines;
constinit PassState g_pass_state;
ShaderLookSpan g_shader_look;
static char g_no_memo[1 << 20];
ask_ahead::Asks ask_ahead::g_asks{g_no_memo};
}  // namespace renut::gpu
// A hook that does not run Renut's function runs the game's own: never here.
void banjo::renut_gpu::RunInactiveHook(PPCContext&, uint8_t*, PPCFunc*, PPCFunc*) {
  std::puts("a hook was not Renut's");
  std::exit(3);
}

using namespace renut::gpu;
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_s, 0, "", "");
#define RGPU_INFO(...) ((void)0)
[[noreturn]] static void NotReached() {
  std::puts("the game's own setter was called");
  std::exit(3);
}
[[maybe_unused]] static bool ViewportLogOn(bool) { return false; }
[[maybe_unused]] static void ViewportLogAfter(const char*, u32) {}
[[maybe_unused]] static int ViewportLogAt() { return 0; }
template <class... A>
[[maybe_unused]] static bool LoggedSetScissorRect(A...) { return false; }
template <class... A>
[[maybe_unused]] static bool LoggedSetViewport(A...) { return false; }
// The setters' own switches as their keys' defaults have them, and one of them off (the short way then is closed).
void SetterDefaults(bool usual) {
  native::SetterSwitches& s = native::setters::g_header_seq.is;
  s.prefetch = s.two = s.stream_prev = s.h72 = 1;
  s.texture_batch = usual ? 1 : 0;
}
struct Setter {
  uint32_t address;
  PPCFunc* function;
};
#include "hooks.inc"

// A table by address in front of the call, as RexCallTarget's.
static Setter g_targets[4096];
void TestCall(PPCContext& ctx, uint8_t* base, uint32_t target) {
  Setter& t = g_targets[(target >> 2) & 4095];
  if (t.address != target) [[unlikely]] {
    const Setter* const s = std::find_if(std::begin(kSetters), std::end(kSetters), [&](const Setter& k) { return k.address == target; });
    if (s == std::end(kSetters)) {
      std::printf("a call of %08X\n", target);
      std::exit(3);
    }
    t = *s;
  }
  t.function(ctx, base);
}
