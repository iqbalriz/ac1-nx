// ac1-nx (2026-12-25): the game threads' call chains, sampled (ac1_stacks_from_s, ac1_stacks_s; a diagnostic, off).
//
// The profilers (sdk/src/ui/switch_perf.cpp, profiler/nfsmw_perfil_pc.cpp) name the function that runs; the game's time is
// spread over some 1,500 of them, so what is asked here is which of the game's systems they work for. Every millisecond
// (two on the Switch) each game thread's guest stack is walked as RexGuestCallChains (sdk/src/system/xthread.cpp) does
// it: r1, the back chain, each frame's saved lr, only inside the thread's own stack. No thread is stopped; a chain read
// while its thread moves is at worst cut short. The chains are counted and written once, at the end: logs/ac1_stacks.txt,
// "count thread lr lr ...", innermost first. Waiting threads are in it too (their chains end in the wait's functions).
//
// A second file, logs/ac1_stacks_idle.txt, has the same chains by how many of the five task threads had nothing to do in
// that moment: "n0 n1 n2 n3 n4 n5 thread lr lr ...", nK the samples with K of them idle. What runs while most of them are
// idle is work the others wait for: making it shorter shortens the frame twice. A task thread is idle in the task loop's
// wait for its own event (0x828705C8: take a task with 0x82131320, run it; none: the wait at 0x82870634).
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xthread.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>

REXCVAR_DEFINE_INT32(ac1_stacks_from_s, 0, "Assassin's Creed",
                     "Diagnostic: the game threads' call chains sampled from this second after the start (0 = never) for "
                     "ac1_stacks_s seconds, to logs/ac1_stacks.txt. Read at start")
    .range(0, 3600)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(ac1_stacks_s, 20, "Assassin's Creed", "Diagnostic: the seconds of ac1_stacks_from_s")
    .range(1, 300)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

constexpr int kFrames = 48;
#if REX_PLATFORM_SWITCH
constexpr int kEveryMs = 2;  // a game thread's stack is some 50 cold reads: half the rounds, half the disturbance
#else
constexpr int kEveryMs = 1;
#endif

constexpr uint32_t kIdleReturn = 0x82870638;  // where the task loop's wait returns to
constexpr uint32_t kTaskThreads = 5;
using Counts = std::array<uint32_t, kTaskThreads + 1>;  // by the number of idle task threads

struct Watched {
  rex::system::object_ref<rex::system::XThread> thread;
  uint32_t base = 0, limit = 0;
};

uint32_t Load(const uint8_t* memory, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<const volatile uint32_t*>(memory + address));
}

void Sample(int from_s, int seconds) {
  std::this_thread::sleep_for(std::chrono::seconds(from_s));
  auto* kernel = rex::system::kernel_state();
  if (!kernel || !kernel->object_table() || !kernel->memory())
    return;
  const uint8_t* memory = kernel->memory()->virtual_membase();
  std::map<std::vector<uint32_t>, Counts> chains;  // the thread's handle, then the return addresses
  std::vector<Counts*> round;                      // this round's (a map's elements stay where they are)
  Counts rounds_by_idle{};
  std::map<uint32_t, std::string> names;
  std::vector<Watched> threads;
  uint64_t rounds = 0;
  const auto start = std::chrono::steady_clock::now();
  auto listed = start - std::chrono::seconds(10);
  std::vector<uint32_t> chain;
  for (;;) {
    const auto now = std::chrono::steady_clock::now();
    if (now - start >= std::chrono::seconds(seconds))
      break;
    if (now - listed >= std::chrono::seconds(2)) {
      listed = now;
      threads.clear();
      for (auto& t : kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
        if (!t || !t->is_guest_thread() || !t->thread_state() || !t->thread_state()->context() || !t->guest_object())
          continue;
        const auto* kt = t->guest_object<rex::system::X_KTHREAD>();
        threads.push_back({t, uint32_t(kt->stack_base), uint32_t(kt->stack_limit)});
        names[t->handle()] = t->name();
      }
    }
    ++rounds;
    round.clear();
    uint32_t idle = 0;
    for (const Watched& w : threads) {
      chain.clear();
      chain.push_back(w.thread->handle());
      uint32_t sp = *reinterpret_cast<const volatile uint32_t*>(&w.thread->thread_state()->context()->r1.u32);
      for (int i = 0; i < kFrames && w.limit && sp >= w.limit && sp + 4 <= w.base; ++i) {
        const uint32_t back = Load(memory, sp);
        if (back <= sp || back > w.base || back - 8 < w.limit)
          break;
        chain.push_back(Load(memory, back - 8));
        sp = back;
      }
      round.push_back(&chains[chain]);
      idle += (chain.size() > 1 && chain[1] == kIdleReturn) || (chain.size() > 2 && chain[2] == kIdleReturn);
    }
    idle = std::min(idle, kTaskThreads);
    ++rounds_by_idle[idle];
    for (Counts* c : round)
      ++(*c)[idle];
    std::this_thread::sleep_for(std::chrono::milliseconds(kEveryMs));
  }
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  const auto path = rex::filesystem::GetExecutableFolder() / "logs" / "ac1_stacks.txt";
  const auto idle_path = rex::filesystem::GetExecutableFolder() / "logs" / "ac1_stacks_idle.txt";
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (std::FILE* f = std::fopen(path.string().c_str(), "wb")) {
    std::fprintf(f, "# rounds %llu in %.2f s\n", static_cast<unsigned long long>(rounds), took);
    for (const auto& [handle, name] : names)
      std::fprintf(f, "# thread %08X %s\n", handle, name.c_str());
    for (const auto& [key, counts] : chains) {
      uint32_t count = 0;
      for (uint32_t c : counts)
        count += c;
      std::fprintf(f, "%u", count);
      for (uint32_t v : key)
        std::fprintf(f, " %08X", v);
      std::fputc('\n', f);
    }
    std::fclose(f);
  }
  if (std::FILE* f = std::fopen(idle_path.string().c_str(), "wb")) {
    std::fprintf(f, "# rounds %llu in %.2f s\n# rounds by idle task threads:", static_cast<unsigned long long>(rounds), took);
    for (uint32_t c : rounds_by_idle)
      std::fprintf(f, " %u", c);
    std::fputc('\n', f);
    for (const auto& [key, counts] : chains) {
      for (uint32_t c : counts)
        std::fprintf(f, "%u ", c);
      for (uint32_t v : key)
        std::fprintf(f, "%08X ", v);
      std::fputc('\n', f);
    }
    std::fclose(f);
  }
  REXLOG_INFO("[ac1] call chains: {} rounds in {:.1f} s, {} different, {}; with 0 to 5 task threads idle: {} {} {} {} {} {}",
              rounds, took, chains.size(), path.string(), rounds_by_idle[0], rounds_by_idle[1], rounds_by_idle[2],
              rounds_by_idle[3], rounds_by_idle[4], rounds_by_idle[5]);
}

}  // namespace

namespace ac1 {

void StartStackSampler() {
  if (const int from = REXCVAR_GET(ac1_stacks_from_s); from > 0)
    std::thread(Sample, from, REXCVAR_GET(ac1_stacks_s)).detach();
}

// From now on, for so many seconds (ac1_set_at's "stacks").
void SampleStacks(int seconds) { std::thread(Sample, 0, seconds).detach(); }

}  // namespace ac1
