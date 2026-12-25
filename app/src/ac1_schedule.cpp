// ac1-nx (2026-12-25): settings that change by themselves during a run (ac1_set_at, a diagnostic): one console run gives a row
// of comparisons at the same spot, and the player only stands still. The log has the frame times between two changes.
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
REXCVAR_DEFINE_STRING(ac1_set_at, "", "Assassin's Creed",
                      "Diagnostic: 'seconds:key=value;seconds:key=value', settings changed at so many seconds after the "
                      "start; the log has the frame times between two changes ('seconds:' alone: only those). Empty: off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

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

// Once a frame, on the thread of the renderer's stage.
void ScheduleFrame() {
  struct Change {
    double at;
    std::string key, value;
  };
  static const std::vector<Change> changes = [] {
    std::vector<Change> out;
    std::stringstream text(REXCVAR_GET(ac1_set_at));
    for (std::string item; std::getline(text, item, ';');) {
      const size_t colon = item.find(':'), equals = item.find('=');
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
    REXLOG_INFO("[ac1] schedule, {:.0f} s: {} = {}{}", t, c.key, c.value,
                rex::cvar::SetFlagByName(c.key, c.value) ? "" : ": NOT taken");
    if (c.key == "banjo_show_fps")  // read at start otherwise: here the sign for the player that the still part is over
      fpsManager.showFPS = REXCVAR_GET(banjo_show_fps);
  }
}

}  // namespace ac1
