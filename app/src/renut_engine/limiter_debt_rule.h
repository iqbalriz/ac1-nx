// ac1-nx (2026-12-26): how much of a late frame's delay the frame limiter lets the next frames make up (ac1_limiter_keep_time).
// The rule alone, pure (tools/tests/limiter_debt_rule_test.cpp); ac1_keys.cpp uses it on the limiter's own timer, display_sync.cpp
// on the display's refresh grid.
//
// A frame that ends after its time is released at once. Its delay was then lost for good, because the next frame's time counted from
// that release: at a 30 fps cap, a frame of 44 ms among frames of 25 ms cost 10.7 ms. Now the next frame's time counts from up to
// a refresh before the release, so the frames after a late one wait less until the delay is made up.
#pragma once

#include <algorithm>
#include <cstdint>

namespace renut::limiter {

// Later than this is no slow frame but a load, the keyboard, a cap switched off and on or the console's sleep: from now.
constexpr uint64_t kLongPauseNs = 250'000'000;

// What the next frames make up of a release 'late_ns' after its time: what is over whole refreshes (those the display has shown
// already), so less than a refresh; less than a frame too, for a cap above the refresh rate. No burst follows, however long it was.
constexpr uint64_t DebtNs(uint64_t late_ns, uint64_t frame_ns, uint64_t refresh_ns) {
  const uint64_t most = std::min(frame_ns, refresh_ns);
  return most == 0 || late_ns > kLongPauseNs ? 0 : late_ns % most;
}

}  // namespace renut::limiter
