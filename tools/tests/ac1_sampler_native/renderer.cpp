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
#include "renut_engine/gpu/host_batch.h"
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
void LatchSwitches() {}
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

using namespace renut::gpu;
REXCVAR_DEFINE_INT32(katamari_diag_viewport_log_s, 0, "", "");
#define RGPU_INFO(...) ((void)0)
[[noreturn]] static void NotReached() {
  std::puts("the game's own setter was called");
  std::exit(3);
}
[[maybe_unused]] static bool ViewportLogOn(bool) { return false; }
[[maybe_unused]] static void ViewportLogAfter(const char*, u32) {}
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
