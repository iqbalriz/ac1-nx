// ac1-nx (2026-12-26): how ac1_crowd_auto (ac1_crowd.cpp) picks the crowd's size from the frame times. Pure functions, so that
// tools/tests/ac1_crowd_rule_test.cpp can send a console's log through them.
//
// What the game does with its limit (0x825230B0, 0x82395FF8): the regions add people while the crowd has fewer than 9/10 of
// it, and people out of sight are taken away until it has one less than the limit. In between nothing happens. So the crowd
// follows the limit, not the regions' targets (it is about twice their sum): a step down acts only if it puts the limit below
// the people who are there, a second one before they are down to it does nothing, and with a higher limit more people come
// only if they had nearly reached the 9/10.
#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ac1 {

// One window of about 4 s of frames.
struct CrowdWindow {
  float slow = 0;             // ms: 19 of 20 of its frames took no longer
  float goal = 0;             // ms: what a frame may take
  float seconds = 0;          // since the window before
  uint32_t members = 0;       // the crowd's people at its end
  uint32_t own = 0;           // the game's own limit
  float least = 0, most = 0;  // the sizes to choose from, percent of the game's own
};

struct CrowdByLimit {
  float too_much = 0, held_s = 0;                 // the size that proved too much, and how long that still counts
  float since_down_s = 1000.0f;                   // since the last step down
  bool over_before = false, room_before = false;  // what the window before said
};

// How far 'percent' may go up now.
inline float CrowdTop(const CrowdByLimit& s, float percent, float most) {
  return s.held_s > 0.0f ? std::clamp(s.too_much, percent, most) : most;
}

// The next size in percent; 'percent' is within w.least and w.most.
inline float CrowdStep(CrowdByLimit& s, float percent, const CrowdWindow& w) {
  const float over = w.slow - (w.goal - 1.0f);  // 1 ms in reserve
  const bool over_before = std::exchange(s.over_before, over > 0.0f);
  const bool room_before = std::exchange(s.room_before, over < -1.5f);
  s.since_down_s = std::min(s.since_down_s + w.seconds, 1000.0f);
  s.held_s = std::max(s.held_s - w.seconds, 0.0f);
  const float members = float(w.members), slack = float(1 + w.members / 20);
  const float limit = percent / 100.0f * float(w.own);
  if (over > 0.0f) {
    // The size whose limit is just these people. No more than the smallest size allows: the frames are long for another
    // reason.
    const float present = std::min(percent, 100.0f * members / float(w.own));
    // One window a little too slow can be anything (a fight, a load): the second in a row counts, or 5 ms. The last step
    // needs its time (103 -> 81 people in 5 s) and has to have arrived.
    if ((!over_before && over < 5.0f) || s.since_down_s < 8.0f || members > limit + slack || present <= w.least)
      return percent;
    s.too_much = present;
    s.held_s = 90.0f;
    s.since_down_s = 0.0f;
    return std::max(present * (1.0f - std::clamp(over * 0.02f, 0.01f, 0.1f)), w.least);
  }
  if (!s.room_before || !room_before || s.since_down_s < 20.0f || members + slack < 0.9f * limit)
    return percent;
  return std::min(percent + std::clamp(-1.5f - over, 0.5f, 3.0f), CrowdTop(s, percent, w.most));
}

// The rule of 2026-12-25 (ac1_crowd_auto_by_limit = false), by the regions' people and targets. People leave only while
// nobody looks, so a step down waits until they are as few as the last one asked for; but not for those who stay (at the
// start of Damascus 39 are there whatever the target says): after 12 s without one less it goes on.
struct CrowdByTargets {
  uint32_t before = 0, waited = 0;
};
inline float CrowdStep(CrowdByTargets& s, float percent, float slow, float goal, uint32_t people, uint32_t target,
                       float least, float most) {
  const float over = slow - (goal - 1.0f);  // 1 ms in reserve
  const uint32_t slack = 1 + target / 20;
  s.waited = people <= target + slack || people < s.before ? 0 : s.waited + 1;
  s.before = people;
  float step = 0.0f;
  if (over > 0.0f && (people <= target + slack || s.waited >= 3)) {
    step = -std::clamp(over * 2.0f, 1.0f, 10.0f);
    s.waited = 0;
  } else if (over < -1.5f && people + slack >= target)
    step = std::clamp(-1.5f - over, 0.5f, 3.0f);
  return std::clamp(percent + step, least, most);
}

}  // namespace ac1
