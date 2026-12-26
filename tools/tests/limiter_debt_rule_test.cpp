// ac1-nx (2026-12-26): limiter_debt_rule.h, ac1_limiter_keep_time.
//  - the rule: less than a refresh and less than a frame is made up, nothing after a long pause (static_asserts);
//  - the limiter's two paths as ac1_keys.cpp (its own timer) and display_sync.cpp (the display's refresh grid) run them, with made-up
//    frame times: one frame of 44 ms among frames of 25 ms at 30 fps, and the 30 frames around it still take a second; frames always
//    slower than the cap are released as before; a changed cap, a jump of hours, 60 fps and caps above it; never a burst.
//
// Build: clang++ -std=c++20 -O2 -I app/src tools/tests/limiter_debt_rule_test.cpp -o ldt && ./ldt  (exit 0: all pass)
#include "renut_engine/limiter_debt_rule.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace renut::limiter;

constexpr uint64_t P = 16'666'667;                     // a refresh at 60 Hz
constexpr uint64_t F60 = 16'666'666, F30 = 33'333'333;  // a frame as renutFrameLimit has it: 1 / cap, in whole nanoseconds
constexpr uint64_t MS = 1'000'000, HOUR = 3'600'000 * MS;

static_assert(DebtNs(0, F30, P) == 0);  // released on its time
static_assert(DebtNs(1, F30, P) == 1);
static_assert(DebtNs(10 * MS, F30, P) == 10 * MS);
static_assert(DebtNs(P - 1, F30, P) == P - 1);
static_assert(DebtNs(P, F30, P) == 0);  // a whole refresh: the display has shown the image before for it
static_assert(DebtNs(P + 5, F30, P) == 5);
static_assert(DebtNs(10 * MS, F60, P) == 10 * MS);
static_assert(DebtNs(10 * MS, 1'000'000'000 / 120, P) < 1'000'000'000 / 120);  // a cap above the refresh: less than its frame
static_assert(DebtNs(kLongPauseNs, F30, P) == kLongPauseNs % P);
static_assert(DebtNs(kLongPauseNs + 1, F30, P) == 0);
static_assert(DebtNs(5 * HOUR + 3 * MS, F30, P) == 0);
static_assert(DebtNs(~0ull, F30, P) == 0);
static_assert(DebtNs(10 * MS, 0, P) == 0 && DebtNs(10 * MS, F30, 0) == 0);  // no division by nothing
static_assert([] {
  for (uint64_t frame : {F30, F60, uint64_t(1'000'000'000 / 144), uint64_t(1'000'000'000 / 20)})
    for (uint64_t late = 0; late < 300 * MS; late += 777'777)
      if (const uint64_t debt = DebtNs(late, frame, P); debt >= P || debt >= frame || debt > late)
        return false;
  return true;
}());

namespace {

int failures = 0;
void Check(bool ok, const char *what) {
  std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
  failures += !ok;
}

// A frame that ends at 'now' is released at the answer.
struct Timer {  // renutFrameLimit's own timer
  bool keep;
  uint64_t next;
  uint64_t Release(uint64_t now, uint64_t frame) {
    next += frame;
    if (next > now)
      return next;
    next = now - (keep ? DebtNs(now - next, frame, P) : 0);
    return now;
  }
};
struct Grid {  // NextRelease with the display's refreshes at whole multiples of P (phase 0)
  bool keep;
  uint64_t previous;
  uint64_t Release(uint64_t now, uint64_t frame) {
    frame = (frame + P / 2) / P * P;
    if (now >= previous + frame) {
      previous = now - (keep ? DebtNs(now - (previous + frame), frame, P) : 0);
      return now;
    }
    const uint64_t earliest = std::max(now, previous + frame - P / 2);
    return previous = (earliest + P - 1) / P * P;
  }
};

struct Frame {
  uint64_t own;    // from its release to its end
  uint64_t frame;  // the cap's
};
constexpr uint64_t kStart = 600'000 * P;

template <typename Limiter>
std::vector<uint64_t> Releases(bool keep, const std::vector<Frame> &frames) {
  Limiter limiter{keep, kStart};
  std::vector<uint64_t> at{kStart};
  for (const Frame &f : frames)
    at.push_back(limiter.Release(at.back() + f.own, f.frame));
  return at;
}

double Ms(uint64_t ns) { return double(ns) / 1e6; }
template <typename Limiter>
double Total(bool keep, const std::vector<Frame> &frames) {
  return Ms(Releases<Limiter>(keep, frames).back() - kStart);
}

// What holds for any frames: no frame released before it ended, none held more than a frame of its cap (a refresh more on the grid),
// and none sooner after the one before than the cap less a refresh (a burst).
template <typename Limiter>
bool Sound(const std::vector<Frame> &frames, uint64_t slack) {
  const auto at = Releases<Limiter>(true, frames);
  for (size_t i = 0; i < frames.size(); ++i) {
    const uint64_t ended = at[i] + frames[i].own;
    if (at[i + 1] < ended || at[i + 1] - ended > frames[i].frame + slack || at[i + 1] - at[i] + P + slack < frames[i].frame)
      return false;
  }
  return true;
}

template <typename Limiter>
void Both(const char *name) {
  std::printf("%s\n", name);
  std::vector<Frame> walk(30, {25 * MS, F30});
  walk[10].own = 44 * MS;
  std::printf("      30 frames with one of 44 ms: %.2f ms, before %.2f ms\n", Total<Limiter>(true, walk), Total<Limiter>(false, walk));
  Check(std::abs(Total<Limiter>(true, walk) - 1000.0) < 0.01, "a frame of 44 ms among 25 ms: 30 frames take a second");
  Check(Total<Limiter>(false, walk) > 1010.0, "without the rule its delay is lost");
  const auto at = Releases<Limiter>(true, walk);
  Check(at[11] == at[10] + 44 * MS, "the late frame is released at once");
  walk[10].own = 74 * MS;
  Check(std::abs(Total<Limiter>(true, walk) - 1000.0 - 2 * Ms(P)) < 0.01, "74 ms: two refreshes are lost, the rest is made up");

  const std::vector<Frame> slow(200, {36'400'000, F30});
  Check(Releases<Limiter>(true, slow) == Releases<Limiter>(false, slow), "frames always slower than the cap: as before");
  const std::vector<Frame> slow60(200, {28 * MS, F60});
  Check(Releases<Limiter>(true, slow60) == Releases<Limiter>(false, slow60), "a cap of 60 in a scene of 36 fps: as before");
  const std::vector<Frame> fast(200, {12 * MS, F60});
  Check(Releases<Limiter>(true, fast) == Releases<Limiter>(false, fast), "frames always faster than the cap: as before");

  std::vector<Frame> turns;
  for (int i = 0; i < 300; ++i)
    turns.push_back({uint64_t(i & 1 ? 12 : 20) * MS, F60});
  std::printf("      60 fps, 20 and 12 ms in turn: %.2f ms a frame, before %.2f ms\n", Total<Limiter>(true, turns) / 300,
              Total<Limiter>(false, turns) / 300);
  Check(std::abs(Total<Limiter>(true, turns) / 300 - Ms(P)) < 0.02, "60 fps with frames of 20 and 12 ms in turn: 60 fps");

  std::vector<Frame> pause(20, {25 * MS, F30});
  pause[9].own = 5 * HOUR + 7 * MS;
  const auto slept = Releases<Limiter>(true, pause);
  Check(slept[11] - slept[10] >= F30 - P / 2 && slept[11] - slept[10] <= F30 + P, "after a sleep of hours: a frame of the cap");

  std::mt19937 r(7);
  bool sound = true, less = true;
  for (int run = 0; run < 400; ++run) {
    std::vector<Frame> any;
    uint64_t cap = F30;
    for (int i = 0; i < 400; ++i) {
      if (r() % 60 == 0) {  // the cap changed in the menu
        constexpr int kCaps[] = {20, 30, 30, 60, 60, 60};
        cap = 1'000'000'000 / uint64_t(kCaps[r() % 6]);
      }
      uint64_t own = r() % (cap + cap / 5);
      if (r() % 50 == 0)
        own += r() % (400 * MS);  // a hitch, a load
      any.push_back({own, cap});
    }
    sound &= Sound<Limiter>(any, P);
    less &= Releases<Limiter>(true, any).back() <= Releases<Limiter>(false, any).back() + P;
  }
  Check(sound, "any frames and changes of the cap: none before its end, no long hold, no burst");
  Check(less, "and never slower than before");
}

}  // namespace

int main() {
  Both<Timer>("the limiter's own timer");
  // A cap above the refresh rate, and caps between two refreshes: the timer's alone.
  bool sound = true;
  std::mt19937 r(11);
  for (uint64_t cap : {25, 40, 50, 90, 120, 144}) {
    std::vector<Frame> any;
    for (int i = 0; i < 4000; ++i)
      any.push_back({r() % (1'300'000'000 / cap), 1'000'000'000 / cap});
    sound &= Sound<Timer>(any, 0);
  }
  Check(sound, "caps of 25, 40, 50, 90, 120 and 144");
  Both<Grid>("the display's refresh grid");
  std::printf("limiter_debt_rule_test: %s\n", failures ? "FAILED" : "OK");
  return failures != 0;
}
