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
//
//    The order, A writing and C copying:  A: mark, store barrier, frame's number (0x827E1A18), bones, mark = 0 (release)
//                                         C: frame's number (0x827E1A18), load barrier, marks, load barrier, bones
//    C has read this frame's number, so behind its first barrier it finds A's mark in A's cell or what came there later: A's 0, or the mark
//    of a thread that found that 0 (acquire). Both came behind A's bones, so behind C's second barrier the bones are read. A thread that
//    got the place itself has nobody to wait for. One that marked the record and did not get it (two saw the last frame's number, the
//    lock let the other one through) looks like all the rest.
//
//    How long a wait can be: a mark cannot go before the last bone is stored. That is 1 to 3 us, but a writer that is put off its core (by the
//    render thread, or by another task thread for a time slice) leaves it standing until it is back: 400 to 1,600 waits a minute on the
//    console, 180 to 1,000 us on average, 5 to 12 ms the longest. So a writer notes in its mark whose bones it writes, and who has looked
//    200 times and waits for the same object's works them out too, into the same place, and goes on (ac1_bones_help). They are the same
//    bytes, whoever is first: the writer stores over them what is there, and before its job is done neither the frame ends nor is
//    the place given away again. Only the writer by hand notes the object (ac1_bones_native, ac1_bones_native.cpp): the game's own is waited for.
#include "ac1_bones.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iterator>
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
REXCVAR_DEFINE_BOOL(ac1_bones_native, true, "AC1",
                    "An object's bones are put together by hand-written code, the same bytes in less time. false: by the game's own function")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_help, true, "AC1",
                    "Bones that another thread does not get done with (it was put off its core) are worked out a second time, the same numbers, "
                    "instead of waited for (with ac1_bones_native). false: waited for, now and then some milliseconds")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_light, true, "AC1",
                    "The guard of the bones (ac1_bones_wait) with no more barriers than it needs and no count of all calls. false: full "
                    "barriers, the count, and a look by the thread that wrote them too: the same picture, slower")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_note, true, "AC1",
                    "Bones the game has the GPU load are put into the game's own copy of the constants too, so that what it sets "
                    "there next is passed on. false: as before, now and then plants with another object's bones")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ac1_bones_check, false, "AC1/Diagnostics",
                    "Diagnostic: how many of the bones waited for (ac1_bones_wait) were others than those read without the wait, and "
                    "whether those worked out twice (ac1_bones_help) are the same (that waits for the other thread after all)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ac1::bones {
namespace {

using ::renut::gpu::GuestPtr;
using Clock = std::chrono::steady_clock;

struct alignas(64) Marks {  // one cache line: it goes from core to core with every object
  // The record; in the upper half the object whose bones its thread writes, once it has the place. 0: free. As many as there are threads that
  // record (the game's five task threads, its main and its render thread): each has one at most.
  std::atomic<uint64_t> cell[7];
  std::atomic<uint32_t> count;  // marks made, for the report: of two at the same moment one may be lost
} g_marks;
static_assert(sizeof(Marks) == 64);

alignas(64) std::atomic<uint32_t> g_calls{0}, g_waits{0}, g_helps{0}, g_wait_us{0}, g_longest_us{0}, g_others{0}, g_wrong{0}, g_reported{0};
std::atomic<int64_t> g_next_report{0};

uint64_t MarkOf(uint32_t record) {  // 0: no thread's; the one with an object before the others
  uint64_t found = 0;
  for (const auto &cell : g_marks.cell) {
    const uint64_t mark = cell.load(std::memory_order_relaxed);
    if (uint32_t(mark) == record)
      found = std::max(found, mark);
  }
  return found;
}

void Report() {
  const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();
  int64_t next = g_next_report.load(std::memory_order_relaxed);
  if (now < next || !g_next_report.compare_exchange_strong(next, now + 60, std::memory_order_relaxed) || !next)
    return;
  const uint32_t count = g_marks.count.load(std::memory_order_relaxed), marks = count - g_reported.exchange(count);
  const uint32_t calls = g_calls.exchange(0), waits = g_waits.exchange(0), us = g_wait_us.exchange(0), others = g_others.exchange(0),
                 wrong = g_wrong.exchange(0);
  REXGPU_INFO("[bones] in 60 s: {}about {} marks, {} waited for another thread's bones ({} us on average, {} at most), {} of these worked them out too{}",
              calls ? fmt::format("{} calls, ", calls) : std::string(), marks, waits, waits ? us / waits : 0, g_longest_us.exchange(0),
              g_helps.exchange(0),
              REXCVAR_GET(ac1_bones_check) ? fmt::format("; {} would have been another object's, {} worked out twice were not the same", others, wrong)
                                           : std::string());
}

// Another thread's mark is on the record.
[[gnu::cold, gnu::noinline]] void Wait(uint32_t record, const uint8_t *data, uint32_t bytes, PPCContext *ctx, uint8_t *base, uint32_t object) {
  uint8_t early[128 * 16];
  const bool check = REXCVAR_GET(ac1_bones_check) && data && bytes <= sizeof(early);
  if (check)
    std::memcpy(early, data, bytes);
  const Clock::time_point start = Clock::now();
  bool helped = false;
  uint32_t turn = 0;
  while (const uint64_t mark = MarkOf(record)) {
    if (turn++ < 200) {
#if defined(__aarch64__)
      __asm__ __volatile__("yield");
#else
      _mm_pause();
#endif
    } else if (ctx && object && mark >> 32 == object && REXCVAR_GET(ac1_bones_help)) {
      const uint32_t ring = *GuestPtr<const rex::be<uint32_t>>(kRing), put = *GuestPtr<const rex::be<uint32_t>>(record);
      const bool flush = ctx->fpscr.flushModeIsOn();
      Write(*ctx, base, record - 4, object, ring + (put >> 4 & 0x0FFFFFF0u));  // where the game's 0x827E1960 finds them
      if (flush)
        ctx->fpscr.enableFlushMode();
      else
        ctx->fpscr.disableFlushMode();
      helped = true;
      break;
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
  g_helps.fetch_add(helped, std::memory_order_relaxed);
  g_wait_us.fetch_add(us, std::memory_order_relaxed);
  uint32_t longest = g_longest_us.load(std::memory_order_relaxed);
  while (us > longest && !g_longest_us.compare_exchange_weak(longest, us, std::memory_order_relaxed)) {
  }
  if (!check)
    return;
  std::atomic_thread_fence(std::memory_order_acquire);
  if (std::memcmp(early, data, bytes) != 0)
    g_others.fetch_add(1, std::memory_order_relaxed);
  if (!helped)
    return;
  std::memcpy(early, data, bytes);
  while (MarkOf(record))
    std::this_thread::sleep_for(std::chrono::microseconds(20));
  std::atomic_thread_fence(std::memory_order_acquire);
  if (std::memcmp(early, data, bytes) != 0)
    g_wrong.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace

bool NoteOn() { return REXCVAR_GET(ac1_bones_note); }

int Enter(uint32_t record) {
  const auto *put = GuestPtr<const rex::be<uint32_t>>(record);
  const auto *ring = GuestPtr<const rex::be<uint32_t>>(kRing);
  if (!put || !ring || uint32_t(put[1]) == uint32_t(ring[3]))  // this frame's are there (or on the way): nothing to write
    return -1;
  for (uint32_t i = 0;; i = i + 1 < std::size(g_marks.cell) ? i + 1 : 0) {
    uint64_t free = 0;
    if (g_marks.cell[i].load(std::memory_order_relaxed) == 0 &&
        g_marks.cell[i].compare_exchange_strong(free, record, std::memory_order_acquire, std::memory_order_relaxed)) {
      // The mark before the record's frame number, for every thread.
      if (!REXCVAR_GET(ac1_bones_light))
        std::atomic_thread_fence(std::memory_order_seq_cst);
      else
#if defined(__aarch64__)
        __asm__ __volatile__("dmb ishst" : : : "memory");  // stores behind stores (a release fence is a full barrier here)
#else
        std::atomic_thread_fence(std::memory_order_release);
#endif
      return int(i);
    }
  }
}

void Place(int mark, uint32_t record, uint32_t object) {
  if (mark >= 0)  // (who reads it has seen the frame's number, so the place in the record)
    g_marks.cell[mark].store(record | uint64_t(object) << 32, std::memory_order_relaxed);
}

void Leave(int mark, uint32_t record, const uint8_t *data, uint32_t bytes, PPCContext *ctx, uint8_t *base, uint32_t object) {
  if (mark >= 0) {
    const uint32_t count = g_marks.count.load(std::memory_order_relaxed) + 1;
    g_marks.count.store(count, std::memory_order_relaxed);
    g_marks.cell[mark].store(0, std::memory_order_release);  // behind the bones
    if (count % 1024 == 0) [[unlikely]]
      Report();
  }
  if (REXCVAR_GET(ac1_bones_light)) {
    if (ctx && ctx->r3.u32 != 0)  // the function got the place in the ring: they are this thread's own
      return;
    std::atomic_thread_fence(std::memory_order_acquire);  // the record's frame number (read inside) before the marks
  } else {
    std::atomic_thread_fence(std::memory_order_seq_cst);
    g_calls.fetch_add(1, std::memory_order_relaxed);
  }
  if (MarkOf(record) && REXCVAR_GET(ac1_bones_wait)) [[unlikely]]
    Wait(record, data, bytes, ctx, base, object);
  std::atomic_thread_fence(std::memory_order_acquire);  // the marks before the bones
}

}  // namespace ac1::bones
