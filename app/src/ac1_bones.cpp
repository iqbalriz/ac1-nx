// ac1-nx (2026-12-26): an object drawn with the bones of another one. Two causes, both from the constants being copied where the Xbox's
// GPU loads them.
//
// The game keeps the bones of a frame in a ring of its own (0x82CC2E38: the memory at + 0, the next free place at + 8, the frame's number
// at + 12) and has the GPU load them into the vertex constants 120 to 247 with a LOAD_ALU_CONSTANT packet at each draw
// (0x827E1F08). Nothing under Renut runs such a packet, so its hook (d3d/hooks/state.cpp) copies the constants into the device at the call.
// What came of it, for one frame at a time (PC, a standing scene: 2.4 % of 2,142 pictures; more on the move): a plant
// stood at the player's waist, a mesh ran across the picture in long dark splinters, a shadow fell from nothing.
//
// 1. The game's own notes (ac1_bones_note). Such a load changes the GPU's registers only; the device's copy keeps what
//    SetVertexShaderConstantF put there, and the game counts on it. Its setter (0x821368B0) keeps a copy of all constants (its device object
//    + 16) and passes on only those that differ from it. The drawing of repeated objects (0x8281CFC8: plants) marks the constants 120
//    to 247 as pending, so the device's copy goes to the GPU again, and sets its matrices there: when they are those of the last repeated object nothing
//    is passed on. Here the device's copy held the bones of whoever was drawn in between, and the plants were drawn with them. So the
//    bones are put into the game's notes too: whatever it sets there next differs from them and is passed on.
//
// 2. Bones that are not written yet (ac1_bones_wait). Several threads record the draws of a frame, and the same object is in
//    several of their lists (the test of what is hidden, the shadow maps, the picture), so its bones are put into the ring once:
//    0x827E1A18 takes a place under a lock, writes it and the frame's number into the object's record, leaves the lock, and only then does its
//    caller work out the matrices and store them. A second thread that finds the frame's number in the record names the same place in its own
//    packet and goes on. On the Xbox that is right: the GPU loads the constants when it comes to the draw, long after both. Copied at
//    the call, the second thread could get a place the first had not filled yet: bones of a frame earlier, some
//    other object's. 200 to 400 of 700,000 to 900,000 calls a minute. So a thread that may be about to write marks the record first, and
//    the marks are looked at before the constants are copied: with another thread's mark on the same record the copy waits until it is
//    gone. A thread takes its own mark away before it looks, so two never wait for each other.
#include "ac1_bones.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

#include "renut_engine/gpu/guest/guest_memory.h"

#if defined(__SWITCH__)
#include <switch.h>
#else
#include <immintrin.h>
#endif

REXCVAR_DEFINE_BOOL(ac1_bones_wait, true, "AC1",
                    "The bones of an object that another thread is still working out are waited for (the Xbox's GPU reads them "
                    "later). false: read as they are, now and then those of another object")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_note, true, "AC1",
                    "Bones the game has the GPU load are put into the game's own copy of the constants too, so that what it sets "
                    "there next is passed on. false: as before, now and then plants with another object's bones")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_check, false, "AC1/Diagnostics",
                    "Diagnostic: how many of the bones waited for (ac1_bones_wait) were others than those read without the wait")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ac1::bones {
namespace {

using ::renut::gpu::GuestPtr;
using Clock = std::chrono::steady_clock;

constexpr uint32_t kRing = 0x82CC2E38;
constexpr uint32_t kCells = 16;  // more than the threads that record; one cache line
alignas(64) std::atomic<uint32_t> g_writing[kCells];

alignas(64) std::atomic<uint32_t> g_calls{0}, g_waits{0}, g_wait_us{0}, g_longest_us{0}, g_others{0};
std::atomic<int64_t> g_next_report{0};

bool Written(uint32_t record) {  // no thread's mark is on it
  for (const auto &cell : g_writing)
    if (cell.load(std::memory_order_acquire) == record)
      return false;
  return true;
}

void Report() {
  const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();
  int64_t next = g_next_report.load(std::memory_order_relaxed);
  if (now < next || !g_next_report.compare_exchange_strong(next, now + 60, std::memory_order_relaxed) || !next)
    return;
  const uint32_t waits = g_waits.exchange(0), us = g_wait_us.exchange(0), others = g_others.exchange(0);
  REXGPU_INFO("[bones] in 60 s: {} calls, {} waited for another thread's bones ({} us on average, {} at most){}", g_calls.exchange(0), waits,
              waits ? us / waits : 0, g_longest_us.exchange(0),
              REXCVAR_GET(ac1_bones_check) ? fmt::format("; {} of these would have been another object's", others) : std::string());
}

}  // namespace

bool NoteOn() { return REXCVAR_GET(ac1_bones_note); }

int Enter(uint32_t record) {
  const auto *put = GuestPtr<const rex::be<uint32_t>>(record);
  const auto *ring = GuestPtr<const rex::be<uint32_t>>(kRing);
  if (!put || !ring || uint32_t(put[1]) == uint32_t(ring[3]))  // this frame's are there (or on the way): nothing to write
    return -1;
  for (uint32_t i = 0;; i = (i + 1) % kCells) {
    uint32_t free = 0;
    if (g_writing[i].load(std::memory_order_relaxed) == 0 && g_writing[i].compare_exchange_strong(free, record, std::memory_order_seq_cst)) {
      std::atomic_thread_fence(std::memory_order_seq_cst);  // the mark before the record's frame number, for every thread
      return int(i);
    }
  }
}

void Leave(int cell, uint32_t record, const uint8_t *data, uint32_t bytes) {
  if (cell >= 0)
    g_writing[cell].store(0, std::memory_order_release);
  std::atomic_thread_fence(std::memory_order_seq_cst);  // the record's frame number (read inside) before the marks
  if ((g_calls.fetch_add(1, std::memory_order_relaxed) & 1023) == 0)
    Report();
  if (Written(record) || !REXCVAR_GET(ac1_bones_wait)) [[likely]]
    return;
  uint8_t early[128 * 16];
  const bool check = REXCVAR_GET(ac1_bones_check) && data && bytes <= sizeof(early);
  if (check)
    std::memcpy(early, data, bytes);
  const Clock::time_point start = Clock::now();
  for (uint32_t turn = 0; !Written(record); ++turn) {
    if (turn < 200) {
#if defined(__aarch64__)
      __asm__ __volatile__("yield");
#else
      _mm_pause();
#endif
    } else if (turn < 220) {
#if defined(__SWITCH__)
      svcSleepThread(0);  // to a thread of the same core that has something to do: the writer, when it was put off
#else
      std::this_thread::yield();
#endif
    } else {
      std::this_thread::sleep_for(std::chrono::microseconds(20));
    }
  }
  const uint32_t us = uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count());
  g_waits.fetch_add(1, std::memory_order_relaxed);
  g_wait_us.fetch_add(us, std::memory_order_relaxed);
  uint32_t longest = g_longest_us.load(std::memory_order_relaxed);
  while (us > longest && !g_longest_us.compare_exchange_weak(longest, us, std::memory_order_relaxed)) {
  }
  if (check && std::memcmp(early, data, bytes) != 0)
    g_others.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace ac1::bones
