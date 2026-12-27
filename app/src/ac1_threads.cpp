// ac1-nx (2026-12-28): the frame's threads before the loading (ac1_tasks_first).
//
// All of the game's threads run at 0x3B on the cores 0-2, which Horizon shares out in slices of 10 ms. While the town streams in, the
// Loading thread takes 48 ms of processor in a late frame of 57 ms (console test 10, 289 of 379 late frames), and the frame's tasks
// stand ready without a core meanwhile. 0x3B is the lowest priority an application's thread may have there, so Loading cannot go down:
//   bit 0  the task threads and the game's unnamed ones (the sound mixer 828AFDF0 and the sound's workers) go up one step, to 0x3A.
//          Loading (and the file thread, the shader compiler and the other workers at 0x3B) then get what these leave free. Horizon does
//          not slice threads above 0x3B: each runs until it waits; the polling ones sleep (switch_yield_backoff).
//   bit 1  Loading may use the fourth core too and prefers it (mask 0xF, core 3), as TaskThread5 does.
// Read at every frame, so that a test schedule (ac1_set_at) can compare the values in one run; the threads are looked at again every
// 128 frames, for new ones.
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>

#include <cstdint>
#include <cstring>

#if REX_PLATFORM_SWITCH
#include <switch.h>
#endif

REXCVAR_DEFINE_INT32(ac1_tasks_first, 0, "Assassin's Creed",
                     "[Switch] Bit 0: the frame's threads and the sound's run before the Loading thread; bit 1: the Loading thread may "
                     "use the fourth core too. 0 = all alike, as before")
    .range(0, 3);

#if REX_PLATFORM_SWITCH
extern "C" size_t RexSwitchPerfThreads(uint32_t* handles, const char** names, size_t max);  // sdk/src/ui/switch_perf.cpp
extern "C" {
bool RexSwitchShareSystemCoreOf(unsigned handle, unsigned mask);  // sdk/src/core/threading_switch.cpp
unsigned RexSwitchProcessCoreMask(void);
}
#endif

namespace ac1 {

// From every Swap (renut_engine/perf/frame_stats.cpp).
void ThreadOrderFrame() {
#if REX_PLATFORM_SWITCH
  constexpr int kBase = 0x3B, kFirst = 0x3A;
  static int applied = 0;
  static uint32_t frame = 0;
  const int want = REXCVAR_GET(ac1_tasks_first);
  if (want == applied && (want == 0 || ++frame % 128 != 0))
    return;
  uint32_t handles[160];
  const char* names[160];
  const size_t n = RexSwitchPerfThreads(handles, names, 160);
  int raised = 0, lowered = 0, moved = 0, failed = 0;
  const u32 cores = RexSwitchProcessCoreMask();
  for (size_t i = 0; i < n; ++i) {
    if (std::strncmp(names[i], "TaskThread", 10) == 0 || std::strncmp(names[i], "XT@", 3) == 0) {
      s32 now = 0;
      const int to = want & 1 ? kFirst : kBase;
      if (R_FAILED(svcGetThreadPriority(&now, handles[i])) || now == to || (now != kBase && now != kFirst))
        continue;  // gone, right already, or placed by another setting
      if (R_SUCCEEDED(svcSetThreadPriority(handles[i], u32(to))))
        ++(to == kFirst ? raised : lowered);
      else
        ++failed;
    } else if (std::strncmp(names[i], "Loading", 7) == 0) {
      s32 preferred = 0;
      u64 mask = 0;
      if (R_FAILED(svcGetThreadCoreMask(&preferred, &mask, handles[i])))
        continue;
      const bool shares = (mask & 8) != 0, share = (want & 2) != 0 && (cores & 8) != 0;  // no fourth core: nothing to share
      if (shares == share)
        continue;
      if (share ? RexSwitchShareSystemCoreOf(handles[i], cores)
                : R_SUCCEEDED(svcSetThreadCoreMask(handles[i], -1, cores & 7)))
        ++moved;
      else
        ++failed;
    }
  }
  if (want != applied || raised || moved || failed)
    REXLOG_INFO("[ac1] thread order {}: {} threads to 0x3A, {} back to 0x3B, Loading's cores changed {} times (the program's cores {:#x}){}", want,
                raised, lowered, moved, cores, failed ? ", some calls FAILED" : "");
  applied = want;
#endif
}

}  // namespace ac1
