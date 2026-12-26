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
//   180:go=94.8,139.4,2.3,12   the player is put at this place of the running world and held there for so many seconds (12
//                        if left out): until the streets around it are loaded. The places: docs/ac1-notes.md, "The cities"
//   195:turn=12          the right stick pushed for so many seconds: the camera goes around the player once in about 11 s
#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <sstream>
#include <string>
#include <thread>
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

using Clock = std::chrono::steady_clock;

// The game's player: the pointer at 0x82CBAAC0 leads to a pointer to his entity (class 0x820862E8), whose matrix is at
// +0x10; its last row, at +0x40, is where he stands. 0: there is none now.
constexpr uint32_t kPlayer = 0x82CBAAC0, kPlayerClass = 0x820862E8, kPlace = 0x40;

uint32_t Load(const uint8_t* memory, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<const volatile uint32_t*>(memory + address));
}

uint32_t Player(const uint8_t* memory) {
  const auto in_ram = [](uint32_t a) { return (a >= 0x40000000 && a < 0x7F000000) || (a >= 0x82000000 && a < 0x90000000); };
  const uint32_t holder = Load(memory, kPlayer);
  const uint32_t entity = in_ram(holder) ? Load(memory, holder) : 0;
  return in_ram(entity) && Load(memory, entity) == kPlayerClass ? entity : 0;
}

// go: his place written again every 3 ms, against the game's own steps and falls, on a thread of its own.
void HoldPlayer(float x, float y, float z, float seconds) {
  auto* kernel = rex::system::kernel_state();
  if (!kernel || !kernel->memory())
    return;
  uint8_t* memory = kernel->memory()->virtual_membase();
  const float to[3] = {x, y, z};
  const auto start = Clock::now();
  uint32_t written = 0;
  while (std::chrono::duration<float>(Clock::now() - start).count() < seconds) {
    if (const uint32_t entity = Player(memory)) {
      for (int i = 0; i < 3; ++i) {
        uint32_t bits;
        std::memcpy(&bits, &to[i], 4);
        *reinterpret_cast<volatile uint32_t*>(memory + entity + kPlace + 4 * i) = __builtin_bswap32(bits);
      }
      ++written;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
  }
  std::this_thread::sleep_for(std::chrono::seconds(1));
  float at[3] = {};
  if (const uint32_t entity = Player(memory))
    for (int i = 0; i < 3; ++i) {
      const uint32_t bits = Load(memory, entity + kPlace + 4 * i);
      std::memcpy(&at[i], &bits, 4);
    }
  REXLOG_INFO("[ac1] schedule: the player put at {:.1f} {:.1f} {:.1f} ({} times); a second later he is at {:.1f} {:.1f} {:.1f}{}",
              x, y, z, written, at[0], at[1], at[2],
              std::fabs(at[0] - x) + std::fabs(at[1] - y) > 25.0f ? ": he did NOT stay" : "");
}

std::atomic<int64_t> g_turn_until{0};  // the steady clock's nanoseconds; the state filter pushes the right stick up to there

}  // namespace

namespace ac1 {

bool Crowded();                  // ac1_crowd.cpp
void SampleStacks(int seconds);  // ac1_stacks.cpp
bool StartThread(std::function<void()> work, bool first);

// Before the game runs (renut_app.h): the pad's filter for "turn", only when the schedule has one.
void StartSchedule() {
  if (std::string(REXCVAR_GET(ac1_set_at)).find(":turn=") == std::string::npos)
    return;
  rex::input::SetStateFilter([](uint32_t user, rex::input::X_INPUT_STATE* state) {
    static uint32_t moved = 0;  // a pad's packet number changes with its sticks
    if (user != 0 || Clock::now().time_since_epoch().count() >= g_turn_until.load(std::memory_order_relaxed))
      return;
    state->gamepad.thumb_rx = int16_t(14000);
    state->gamepad.thumb_ry = int16_t(0);
    state->packet_number = uint32_t(state->packet_number) + ++moved;
  });
}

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
    if (c.key == "go") {
      std::array<float, 4> v{0, 0, 0, 12};  // x, y, z, seconds
      size_t n = 0;
      std::stringstream numbers(c.value);
      for (std::string one; n < v.size() && std::getline(numbers, one, ','); ++n)
        v[n] = float(std::atof(one.c_str()));
      if (n < 3)
        REXLOG_WARN("[ac1] schedule: go={} is no place", c.value);
      else
        StartThread([v] { HoldPlayer(v[0], v[1], v[2], v[3]); }, true);
      continue;
    }
    if (c.key == "turn") {
      REXLOG_INFO("[ac1] schedule, {:.0f} s: the camera goes around for {} s", t, value);
      g_turn_until = (now + std::chrono::seconds(value)).time_since_epoch().count();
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
