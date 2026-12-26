// ac1-nx (2026-12-26): what the GPU's reports say about each object of the game (d3d/hooks/state.cpp, recorded occlusion queries):
// its last three pairs of reports, by the object's address. Was a mutex and an unordered_map in each of 32 shards: 0.8 ms of the
// task threads' time a frame, nearly all of it waiting for the memory (bucket, node, segment), 1,000 to 1,200 answers a frame.
//
// One writer, the render thread; any number of readers, who take no lock: a slot's sequence counter is odd while it is written, and
// who saw it move reads again. A slot is one cache line and an object's is one of eight in a row. It is given away when its
// newest pair is too old to answer anything (the answer without a slot is the same), so nothing is ever taken out. All eight in use
// by objects of the last frames: the object gets none, and is taken for visible as one that was never asked about.
//
// Pure, for tools/tests/ac1_query_table_test.cpp.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace renut::gpu::native {

struct QueryPair {
  uint32_t begin = 0, end = 0;  // the reports' serials, their low words (the ring has 16,384 places; an age is a difference)
  uint32_t frame = 0;
};
struct QueryPairs {
  QueryPair pairs[3];  // newest first
  uint32_t count = 0;
};

template <uint32_t kSlotsLog2, uint32_t kMaxAge>
class QueryTable {
 public:
  static constexpr uint32_t kSlots = 1u << kSlotsLog2, kProbes = 8;

  // The render thread: the newest pair of 'object' (not 0). False: no place.
  bool Add(uint32_t object, uint32_t begin, uint32_t end, uint32_t frame) {
    const uint32_t at = Place(object);
    Slot *slot = nullptr;
    for (uint32_t i = 0; i < kProbes; ++i) {
      Slot &s = slots_[(at + i) & (kSlots - 1)];
      const uint32_t of = s.object.load(std::memory_order_relaxed);
      if (of == object) {
        slot = &s;
        break;
      }
      if (!slot && (of == 0 || frame - s.word[2].load(std::memory_order_relaxed) > kMaxAge))
        slot = &s;
    }
    if (!slot)
      return false;
    Slot &s = *slot;
    const bool same = s.object.load(std::memory_order_relaxed) == object;
    const uint32_t count = same ? s.count.load(std::memory_order_relaxed) : 0;
    const uint32_t sequence = s.sequence.load(std::memory_order_relaxed);
    s.sequence.store(sequence + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);  // the odd number before the words
    for (uint32_t i = 9; i-- > 3;)
      s.word[i].store(s.word[i - 3].load(std::memory_order_relaxed), std::memory_order_relaxed);
    s.word[0].store(begin, std::memory_order_relaxed);
    s.word[1].store(end, std::memory_order_relaxed);
    s.word[2].store(frame, std::memory_order_relaxed);
    s.count.store(std::min(count + 1, 3u), std::memory_order_relaxed);
    s.object.store(object, std::memory_order_relaxed);
    s.sequence.store(sequence + 2, std::memory_order_release);
    return true;
  }

  // Any thread. count 0: nothing known.
  QueryPairs Find(uint32_t object) const {
    QueryPairs q;
    const uint32_t at = Place(object);
    for (uint32_t i = 0; i < kProbes; ++i) {
      const Slot &s = slots_[(at + i) & (kSlots - 1)];
      for (;;) {
        const uint32_t sequence = s.sequence.load(std::memory_order_acquire);
        const uint32_t of = s.object.load(std::memory_order_relaxed);
        if (of != object && !(sequence & 1))
          break;  // (another's; when it is this object's in the next moment, the pair came after the question)
        for (uint32_t k = 0; k < 3; ++k)
          q.pairs[k] = {s.word[3 * k].load(std::memory_order_relaxed), s.word[3 * k + 1].load(std::memory_order_relaxed),
                        s.word[3 * k + 2].load(std::memory_order_relaxed)};
        q.count = s.count.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);  // the words before the second look
        if (!(sequence & 1) && s.sequence.load(std::memory_order_relaxed) == sequence)
          return q;
      }
    }
    return {};
  }

  void Prefetch(uint32_t object) const { __builtin_prefetch(&slots_[Place(object)]); }

 private:
  struct alignas(64) Slot {
    std::atomic<uint32_t> sequence{0}, object{0}, count{0};
    std::atomic<uint32_t> word[9] = {};
  };
  static_assert(sizeof(Slot) == 64);
  static uint32_t Place(uint32_t object) { return (object * 0x9E3779B1u) >> (32 - kSlotsLog2); }

  Slot slots_[kSlots];
};

}  // namespace renut::gpu::native
