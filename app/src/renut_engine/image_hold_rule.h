// ac1-nx (2026-12-26): ac1_even_images, at a frame cap of 30 on the 60 Hz display: which image the display shows at each refresh when
// every image stays for two refreshes at least (the window's swap interval 2), and when the wait that this brings can be taken back.
//
// Without it an image is shown at the first refresh after it is finished. In the town's walk (console test 6) an image is finished about
// 50 ms after its frame begins, right at a refresh: one in six comes a refresh late, and the one after it is in time again, so the
// two are shown for one and three refreshes. With two refreshes at least, the first late image moves all after it a refresh later,
// and there they have a whole refresh to spare: the steps are even, for up to 16.7 ms more from input to display.
//
// Where nothing has needed that refresh for a while, one image is let through after one (`CatchUp`): the wait is gone again. If it
// comes back soon, the next time takes twice as long. Two finished images in the queue (after a load's long frame) are never needed:
// then at once.
//
// Pure: display_sync.cpp calls it at each refresh (tools/tests/ac1_image_hold_rule_test.cpp).
#pragma once

#include <algorithm>
#include <cstdint>

namespace banjo::display_sync {

struct ImageHold {
  static constexpr uint32_t kAfter = 150, kAfterMost = 1800;  // images: 5 s, a minute
  static constexpr uint32_t kSettled = 4;                       // images until a catch-up has gone through the queue

  // A refresh. `ready`: images queued and finished, not shown yet; `next_hold`: the refreshes the oldest of them stays at least.
  // Whether the display takes the oldest one.
  bool Refresh(uint32_t ready, uint32_t next_hold) {
    if (since < 1000) ++since;
    if (!ready) {
      early = false;
      return false;
    }
    if (since < hold) {
      early = true;
      return false;
    }
    if (since_catch_up < 100000) ++since_catch_up;
    if (early) {
      ++waited;
      ++spare;
    } else {
      spare = 0;
      if (since > hold && hold > 1) {  // late: the ones after it wait again
        ++late;
        if (since_catch_up < 2 * after)
          after = std::min(after * 2, kAfterMost);
        else
          after = kAfter;
        since_catch_up = 100000;  // asked once a catch-up
      }
    }
    backlog = ready > 1;
    since = 0;
    hold = next_hold;
    early = false;
    return true;
  }

  // After an image was taken: every one for a while was ready a refresh before, or two were ready. The next image queued stays for
  // one refresh.
  bool CatchUp() {
    if (spare < after && !(backlog && since_catch_up >= kSettled)) return false;
    spare = 0;
    backlog = false;
    since_catch_up = 0;
    ++caught_up;
    return true;
  }

  uint32_t since = 0, hold = 1;                      // of the image shown: refreshes so far, refreshes at least
  bool early = false;                                // the next one was ready a refresh ago
  bool backlog = false;                              // two were ready when one was taken
  uint32_t spare = 0, after = kAfter;                // images in a row that were; how many it takes
  uint32_t since_catch_up = 100000;                  // images
  uint64_t waited = 0, late = 0, caught_up = 0;      // for the report
};

}  // namespace banjo::display_sync
