// ac1-nx (2026-12-29): which faults may be tried again, and for how long. The exception handler's own steps end in a mapped page;
// the memory watch's handler may also answer "the page is as it should be, try again". Where that is not so the thread took the
// same fault for ever, without a word (console test 14: 125,000 faults a second, the game still). Now it ends in a crash report.
#pragma once

#include <atomic>
#include <cstdint>

namespace rex::switch_fault {

// An access to a crooked address (an exclusive's): no page's state changes that. The status in the ESR's low six bits.
constexpr bool IsAlignmentFault(uint32_t esr) { return (esr & 0x3Fu) == 0x21u; }

// One thread's access that is being tried again. The same instruction at the same address, each try within kGapNs of the last
// one: after kTries tries over kForNs it is not a page another thread is just changing.
class RetryGuard {
 public:
  static constexpr uint32_t kTries = 20000;
  static constexpr uint64_t kForNs = 2000000000ull, kGapNs = 100000000ull;

  // False: this access has been tried long enough.
  bool Again(uint64_t thread, uint64_t pc, uint64_t fault, uint64_t now_ns) {
    Entry& e = entries_[(thread >> 9 ^ thread >> 15) & 63];
    const bool same = e.thread.load(std::memory_order_relaxed) == thread && e.pc == pc && e.fault == fault && now_ns - e.last < kGapNs;
    if (!same) {
      e.thread.store(thread, std::memory_order_relaxed);
      e.pc = pc;
      e.fault = fault;
      e.first = now_ns;
      e.tries = 0;
    }
    e.last = now_ns;
    return !(++e.tries >= kTries && now_ns - e.first >= kForNs);
  }

 private:
  // (Two threads of one entry take it from each other: the count starts again, nothing worse.)
  struct Entry {
    std::atomic<uint64_t> thread{0};
    uint64_t pc = 0, fault = 0, first = 0, last = 0;
    uint32_t tries = 0;
  };
  Entry entries_[64];
};

}  // namespace rex::switch_fault
