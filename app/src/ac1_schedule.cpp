// ac1-nx (2026-12-25): settings that change by themselves during a run (ac1_set_at, a diagnostic): one console run gives a row
// of comparisons at the same spot, and the player only stands still. The log has the frame times between two changes.
//
//   town                 the seconds count from the first picture of a town (12 people of its crowd, and the camera away
//                        from the world's middle, where the game's loading room is), not from the first frame
//   57:                  the frame times up to here
//   57:key=value         and a setting changed (frame_cap=30: as the game menu's row does it)
//   137:sample=25        the SDK's function sampler for so many seconds (Switch, with switch_profile_stacks = true and
//                        switch_profile_stacks_for_s above 0, or it runs all the time)
//   163:stacks=15        the game threads' call chains for so many seconds (ac1_stacks.cpp)
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "renut_engine/Fps.h"
#include "renut_engine/hooks.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DECLARE(bool, banjo_show_fps);  // profiler/profiler.cpp
void BlurSetFrameCapLive(int fps);       // ac1_keys.cpp
REXCVAR_DEFINE_STRING(ac1_set_at, "", "Assassin's Creed",
                      "Diagnostic: 'seconds:key=value;seconds:key=value', settings changed at so many seconds after the "
                      "start ('town;' first: after a town is on the screen); the log has the frame times between two "
                      "changes ('seconds:' alone: only those). Empty: off. All of it: src/ac1_schedule.cpp")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#if REX_PLATFORM_SWITCH
extern "C" void RexSwitchPerfSampleFor(unsigned seconds);  // sdk/src/ui/switch_perf.cpp
#endif

namespace {

// The CPU time of all threads so far, in seconds (PC; the Switch's profiler has its own lines): 0 elsewhere.
double CpuSeconds() {
#if REX_PLATFORM_WIN32
  FILETIME made, ended, kernel, user;
  if (GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user))
    return (double(kernel.dwHighDateTime + user.dwHighDateTime) * 4294967296.0 + double(kernel.dwLowDateTime) +
            double(user.dwLowDateTime)) * 1e-7;
#endif
  return 0;
}

}  // namespace

namespace ac1 {

bool Crowded();                  // ac1_crowd.cpp
void SampleStacks(int seconds);  // ac1_stacks.cpp

// Once a frame, on the thread of the renderer's stage; eye: where the camera is.
void ScheduleFrame(const float (&eye)[3]) {
  struct Change {
    double at;
    std::string key, value;
  };
  static bool wait_for_town = false;
  static const std::vector<Change> changes = [] {
    std::vector<Change> out;
    std::stringstream text(REXCVAR_GET(ac1_set_at));
    for (std::string item; std::getline(text, item, ';');) {
      const size_t colon = item.find(':'), equals = item.find('=');
      if (item == "town")
        wait_for_town = true;
      if (colon == std::string::npos)
        continue;
      Change c{std::atof(item.c_str()), "", ""};
      if (equals != std::string::npos && equals > colon) {
        c.key = item.substr(colon + 1, equals - colon - 1);
        c.value = item.substr(equals + 1);
      }
      out.push_back(std::move(c));
    }
    std::stable_sort(out.begin(), out.end(), [](const Change& a, const Change& b) { return a.at < b.at; });
    return out;
  }();
  static size_t next = 0;
  if (next >= changes.size())
    return;
  using Clock = std::chrono::steady_clock;
  if (wait_for_town) {
    if (!Crowded() || eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2] < 400.0f)
      return;
    wait_for_town = false;
    REXLOG_INFO("[ac1] schedule: a town, the camera at {:.2f} {:.2f} {:.2f}; its seconds count from here", eye[0], eye[1],
                eye[2]);
  }
  static const auto start = Clock::now();
  static auto last = start;
  static double since = 0, cpu_since = 0;
  static std::vector<float> times;
  const auto now = Clock::now();
  const double t = std::chrono::duration<double>(now - start).count();
  times.push_back(std::chrono::duration<float, std::milli>(now - last).count());
  last = now;
  if (t < changes[next].at)
    return;
  const double seconds = t - since;
  std::sort(times.begin(), times.end());
  const auto within = [&](double share) { return times[std::min(times.size() - 1, size_t(share * double(times.size())))]; };
  const auto up_to = [&](float ms) {
    return 100.0 * double(std::upper_bound(times.begin(), times.end(), ms) - times.begin()) / double(times.size());
  };
  REXLOG_INFO("[ac1] schedule, {:.0f} to {:.0f} s: {} frames, {:.2f} fps; frame times: half within {:.1f} ms, 95 % within "
              "{:.1f}, longest {:.1f}; {:.0f} % of them up to 34 ms, {:.0f} % up to 51",
              since, t, times.size(), double(times.size()) / seconds, within(0.5), within(0.95), times.back(), up_to(34.0f),
              up_to(51.0f));
  if (const double cpu = CpuSeconds()) {
    REXLOG_INFO("[ac1] schedule: CPU {:.1f} ms a frame, all threads", (cpu - cpu_since) * 1000 / double(times.size()));
    cpu_since = cpu;
  }
  times.clear();
  since = t;
  for (; next < changes.size() && t >= changes[next].at; ++next) {
    const Change& c = changes[next];
    if (c.key.empty())
      continue;
    const int value = std::atoi(c.value.c_str());
    if (c.key == "stacks" || c.key == "sample") {
      REXLOG_INFO("[ac1] schedule, {:.0f} s: {} for {} s", t, c.key, value);
      if (c.key == "stacks")
        SampleStacks(value);
#if REX_PLATFORM_SWITCH
      else
        RexSwitchPerfSampleFor(unsigned(value));
#endif
      continue;
    }
    if (c.key == "frame_cap") {  // the setting itself is read at start; this is what the game menu does
      REXLOG_INFO("[ac1] schedule, {:.0f} s: at most {} frames a second", t, value);
      BlurSetFrameCapLive(value);
      continue;
    }
    REXLOG_INFO("[ac1] schedule, {:.0f} s: {} = {}{}", t, c.key, c.value,
                rex::cvar::SetFlagByName(c.key, c.value) ? "" : ": NOT taken");
    if (c.key == "banjo_show_fps")  // read at start otherwise: here the sign for the player that the still part is over
      fpsManager.showFPS = REXCVAR_GET(banjo_show_fps);
  }
}

}  // namespace ac1
