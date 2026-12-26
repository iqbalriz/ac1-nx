// ac1-nx (2026-12-26): app/src/renut_engine/image_hold_rule.h (ac1_even_images): what the rule promises, on made-up frames.
// Build: clang++ -std=c++20 -O2 -I app/src tools/tests/ac1_image_hold_rule_test.cpp -o ihrt && ./ihrt   (exit 0: all pass)
#include "renut_engine/image_hold_rule.h"

#include <cstdio>
#include <deque>
#include <functional>
#include <random>
#include <vector>

using banjo::display_sync::ImageHold;

namespace {
int failures = 0;
void Check(bool ok, const char* what) {
  if (ok) return;
  std::printf("FAIL: %s\n", what);
  ++failures;
}

struct Result {
  uint32_t gaps[5] = {};      // images shown 1, 2, 3, 4 or more refreshes
  double wait = 0;            // refreshes from finished to shown, mean
  uint32_t images = 0, caught_up = 0;
};
// Frames that begin every two refreshes; `finished(i)`: how many refreshes after its beginning image i is done. even: with the rule.
Result Play(uint32_t images, bool even, const std::function<double(uint32_t)>& finished) {
  ImageHold rule;
  struct Image {
    double done;
    uint32_t hold;
  };
  std::deque<Image> queue;
  Result r;
  uint32_t made = 0, shown = 0;
  long last = -1;
  bool catch_up = false;
  for (long refresh = 0; shown < images; ++refresh) {
    while (made < images && 2.0 * made <= double(refresh)) {  // queued at its beginning; finished later
      queue.push_back({2.0 * made + finished(made), even ? (catch_up ? 1u : 2u) : 1u});
      catch_up = false;
      ++made;
    }
    uint32_t ready = 0;
    while (ready < queue.size() && queue[ready].done <= double(refresh)) ++ready;
    if (!rule.Refresh(ready, ready ? queue[0].hold : 1)) continue;
    r.wait += double(refresh) - queue[0].done;
    queue.pop_front();
    ++shown;
    if (last >= 0) ++r.gaps[refresh - last > 4 ? 4 : refresh - last];
    last = refresh;
    if (even && rule.CatchUp()) catch_up = true, ++r.caught_up;
  }
  r.images = shown;
  r.wait /= shown;
  return r;
}
double Uneven(const Result& r) { return double(r.gaps[1] + r.gaps[3] + r.gaps[4]) / r.images; }
}  // namespace

int main() {
  // Always in time: nothing changes, no wait more.
  const auto easy = [](uint32_t) { return 2.5; };
  const Result a0 = Play(3000, false, easy), a1 = Play(3000, true, easy);
  Check(Uneven(a0) == 0 && Uneven(a1) == 0, "in time: even without and with it");
  Check(a0.wait == a1.wait && a1.caught_up == 0, "in time: no wait more");

  // As in the town: done about three refreshes after the beginning, a little before or after.
  std::mt19937 rng(1);
  std::normal_distribution<double> about(2.85, 0.15);
  std::vector<double> times(20000);
  for (double& t : times) t = about(rng);
  const auto town = [&](uint32_t i) { return times[i]; };
  const Result b0 = Play(20000, false, town), b1 = Play(20000, true, town);
  std::printf("town: 1 / 2 / 3 / 4+ refreshes %u / %u / %u / %u, wait %.2f; even: %u / %u / %u / %u, wait %.2f, %u caught up\n", b0.gaps[1], b0.gaps[2], b0.gaps[3],
              b0.gaps[4], b0.wait, b1.gaps[1], b1.gaps[2], b1.gaps[3], b1.gaps[4], b1.wait, b1.caught_up);
  Check(Uneven(b0) > 0.1, "town: uneven without it");
  Check(Uneven(b1) < 0.002, "town: even with it");
  Check(b1.wait - b0.wait < 1.01, "town: one refresh more at most");

  // One long frame (a load), then in time: the wait it leaves is taken back after a while, by one image.
  const auto load = [](uint32_t i) { return i == 500 ? 5.5 : 2.5; };
  const Result c1 = Play(3000, true, load);
  Check(c1.caught_up >= 1 && c1.caught_up <= 4, "load: caught up");
  Check(c1.gaps[1] <= 4 && c1.gaps[2] >= 2985, "load: nothing else changes");
  Check(c1.wait < 0.7, "load: the wait is gone afterwards");

  // Late ones too rare for the wait and too often to be rid of it: the tries become rare.
  const auto rare = [](uint32_t i) { return i % 200 == 199 ? 3.4 : 2.7; };
  const Result d1 = Play(54000, true, rare);  // half an hour
  std::printf("rare: 1 / 2 / 3 / 4+ refreshes %u / %u / %u / %u, %u caught up in half an hour\n", d1.gaps[1], d1.gaps[2], d1.gaps[3], d1.gaps[4], d1.caught_up);
  Check(d1.caught_up < 60, "rare: few tries");
  // Every image is shown, in its order, and none before it is done: Play would not end or go below 0.
  Check(a1.images == 3000 && b1.images == 20000 && b1.wait >= 0, "all shown");
  std::puts(failures ? "FAILED" : "all pass");
  return failures != 0;
}
