// ac1-nx (2026-12-27): the stutter recorder (ac1_stutter_ms; a diagnostic of the console, off).
//
// The SDK's sampler (sdk/src/ui/switch_perf.cpp) takes one thread a millisecond, by turns, and adds up: of a stutter of 100 ms it
// has three samples of each thread, and of the game's functions only the innermost (x29 is a general register in them). This one
// takes the game's own threads together, every ac1_stutter_every_ms: pc, lr, the processor time used so far and every word of the
// stack that points into the code (all return addresses are among them; tools/stutter.py keeps those that follow a call and names
// them). The last second and a half stays in memory; when a frame's own work (Swap to Swap without the frame limiter's sleep) took
// at least ac1_stutter_ms, the rounds of that frame go to logs/ac1_stutters.bin. No thread and no cost while the setting is 0.
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <vector>

#if REX_PLATFORM_SWITCH
#include <switch.h>
#endif

REXCVAR_DEFINE_INT32(ac1_stutter_ms, 0, "Assassin's Creed",
                     "[Switch] Diagnostic: what every game thread did in each frame whose own work took at least this many "
                     "milliseconds, to logs/ac1_stutters.bin (tools/stutter.py). The game's threads are paused for some "
                     "microseconds every ac1_stutter_every_ms. 0 = off")
    .range(0, 1000);
REXCVAR_DEFINE_INT32(ac1_stutter_every_ms, 4, "Assassin's Creed", "[Switch] Diagnostic: the interval of ac1_stutter_ms")
    .range(1, 50);

#if REX_PLATFORM_SWITCH
extern "C" size_t RexSwitchPerfThreads(uint32_t* handles, const char** names, size_t max);  // sdk/src/ui/switch_perf.cpp
extern "C" void RexSwitchPerfImage(uint64_t* base, uint64_t* code_from, uint64_t* code_to);
extern "C" int RexSwitchSystemCore(void);
#endif

namespace ac1 {
bool StartThread(std::function<void()> work, bool first);  // ac1_stacks.cpp

#if REX_PLATFORM_SWITCH
namespace {

constexpr size_t kThreads = 12, kWords = 48, kRounds = 384;
constexpr size_t kCopied = 12 * 1024;  // of each stack, from its top
constexpr const char* kWatched[] = {"TaskThread", "Loading", "Gear::Asynch", "renut render", "renut stage"};

struct Taken {
  uint32_t pc, lr, cpu_us;  // code addresses count from the image's start; pc 0: no sample
  uint32_t words[kWords];
};
struct Round {
  uint64_t tick;
  Taken of[kThreads];
};
struct Frame {
  uint64_t from, to;
  float ms, limiter_ms, render_ms, gpu_ms;
};
struct Watched {
  uint32_t handle = 0;
  uint64_t low = 0, high = 0;  // its stack's mapping
  char name[32] = {};
};

constexpr uint32_t kPending = 16;
Frame g_frames[kPending];
std::atomic<uint32_t> g_asked{0}, g_done{0};
std::atomic<bool> g_started{false};

template <typename T>
void Put(std::vector<uint8_t>& out, const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  out.insert(out.end(), p, p + sizeof(T));
}

void Record() {
  uint64_t base = 0, code_from = 0, code_to = 0;
  RexSwitchPerfImage(&base, &code_from, &code_to);
  const uint64_t hz = armGetSystemTickFreq();
  auto* rounds = static_cast<Round*>(std::calloc(kRounds, sizeof(Round)));
  static uint8_t copy[kCopied] __attribute__((aligned(64)));
  if (!rounds || !base)
    return;
  if (const int core = RexSwitchSystemCore(); core >= 0)  // away from the cores the game's threads fill
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1ull << core);
  const auto path = rex::filesystem::GetExecutableFolder() / "logs" / "ac1_stutters.bin";
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::FILE* file = std::fopen(path.string().c_str(), "wb");
  if (!file) {
    REXLOG_WARN("[ac1] the stutter recorder cannot write its file");
    return;
  }
  std::setvbuf(file, nullptr, _IOFBF, 256 * 1024);
  std::vector<uint8_t> out;
  out.reserve(512 * 1024);
  Put(out, uint32_t(0x31534341));  // "ACS1"
  Put(out, base);
  Put(out, code_from);
  Put(out, code_to);
  Put(out, hz);
  Watched watched[kThreads];
  uint64_t listed = 0, flushed = armGetSystemTick(), spent = 0, taken = 0;
  uint32_t frames = 0;
  size_t next = 0;
  REXLOG_INFO("[ac1] the stutter recorder runs: every {} ms; tick {} of {} a second", REXCVAR_GET(ac1_stutter_every_ms),
              armGetSystemTick(), hz);  // the file's ticks against the log's clock
  for (;;) {
    if (REXCVAR_GET(ac1_stutter_ms) <= 0) {
      svcSleepThread(200'000'000);
      continue;
    }
    svcSleepThread(int64_t(REXCVAR_GET(ac1_stutter_every_ms)) * 1'000'000);
    const uint64_t now = armGetSystemTick();
    if (now - listed > 2 * hz) {
      listed = now;
      uint32_t handles[160];
      const char* names[160];
      const size_t n = RexSwitchPerfThreads(handles, names, 160);
      for (Watched& w : watched)
        if (w.handle && std::find(handles, handles + n, w.handle) == handles + n)
          w = {};
      for (size_t i = 0; i < n; ++i) {
        if (std::none_of(std::begin(kWatched), std::end(kWatched),
                         [&](const char* k) { return std::strncmp(names[i], k, std::strlen(k)) == 0; }))
          continue;
        if (std::any_of(std::begin(watched), std::end(watched), [&](const Watched& w) { return w.handle == handles[i]; }))
          continue;
        for (Watched& w : watched) {
          if (w.handle)
            continue;
          w.handle = handles[i];
          std::strncpy(w.name, names[i], sizeof(w.name) - 1);
          Put(out, uint32_t('N'));
          Put(out, uint32_t(&w - watched));
          Put(out, w.name);
          break;
        }
      }
    }
    Round& r = rounds[next++ % kRounds];
    r.tick = now;
    for (size_t i = 0; i < kThreads; ++i) {
      Watched& w = watched[i];
      Taken& t = r.of[i];
      t.pc = 0;
      if (!w.handle || R_FAILED(svcSetThreadActivity(w.handle, ThreadActivity_Paused)))
        continue;
      ThreadContext c;  // from here to the thread's release: no lock, no allocation
      const bool got = R_SUCCEEDED(svcGetThreadContext3(&c, w.handle));
      size_t size = 0;
      if (got) {
        if (c.sp < w.low || c.sp >= w.high) {
          MemoryInfo m;
          uint32_t page;
          const bool known = R_SUCCEEDED(svcQueryMemory(&m, &page, c.sp)) && (m.perm & Perm_R);
          w.low = known ? m.addr : 0;
          w.high = known ? m.addr + m.size : 0;
        }
        if (w.high) {
          size = std::min<uint64_t>(kCopied, w.high - c.sp) & ~7ull;
          std::memcpy(copy, reinterpret_cast<const void*>(c.sp), size);
        }
      }
      svcSetThreadActivity(w.handle, ThreadActivity_Runnable);
      if (!got)
        continue;
      t.pc = uint32_t(c.pc.x - base);
      t.lr = uint32_t(c.lr - base);
      uint64_t used = 0;
      svcGetInfo(&used, InfoType_ThreadTickCount, w.handle, UINT64_MAX);
      t.cpu_us = uint32_t(used * 10 / 192);
      size_t words = 0;
      const auto* p = reinterpret_cast<const uint64_t*>(copy);
      for (size_t k = 0; k < size / 8 && words < kWords; ++k)
        if (p[k] - code_from < code_to - code_from)
          t.words[words++] = uint32_t(p[k] - base);
      if (words < kWords)
        t.words[words] = 0;
    }
    spent += armGetSystemTick() - now;
    ++taken;

    while (g_done.load(std::memory_order_relaxed) != g_asked.load(std::memory_order_acquire)) {
      const Frame f = g_frames[g_done.load(std::memory_order_relaxed) % kPending];
      g_done.fetch_add(1, std::memory_order_release);
      const size_t kept = std::min(next, kRounds);
      const uint64_t from = f.from - std::min(f.from, hz * 6 / 1000);
      std::vector<const Round*> in;
      for (size_t k = next - kept; k < next; ++k)
        if (const Round& q = rounds[k % kRounds]; q.tick >= from && q.tick <= f.to)
          in.push_back(&q);
      Put(out, uint32_t('F'));
      Put(out, f);
      Put(out, uint32_t(in.size()));
      const Taken* before[kThreads] = {};
      for (const Round* q : in) {
        Put(out, q->tick);
        for (size_t i = 0; i < kThreads; ++i) {
          const Taken& t = q->of[i];
          size_t words = 0;
          while (words < kWords && t.words[words])
            ++words;
          const Taken* b = before[i];
          const bool same = t.pc && b && b->pc == t.pc && b->lr == t.lr && std::memcmp(b->words, t.words, words * 4) == 0 &&
                            (words == kWords || b->words[words] == 0);
          Put(out, uint8_t(!t.pc ? 0 : same ? 1 : 2));
          if (!t.pc)
            continue;
          Put(out, t.cpu_us);
          if (same)
            continue;
          before[i] = &t;
          Put(out, t.pc);
          Put(out, t.lr);
          Put(out, uint8_t(words));
          out.insert(out.end(), reinterpret_cast<const uint8_t*>(t.words), reinterpret_cast<const uint8_t*>(t.words + words));
        }
      }
      ++frames;
    }
    if (!out.empty()) {
      std::fwrite(out.data(), 1, out.size(), file);
      out.clear();
    }
    if (now - flushed > 15 * hz) {  // a closed program keeps what was written so far
      std::fflush(file);
      REXLOG_INFO("[ac1] the stutter recorder: {} frames kept; a round takes {:.0f} us", frames,
                  taken ? double(spent) * 1e6 / double(hz) / double(taken) : 0.0);
      flushed = now;
      spent = taken = 0;
    }
  }
}

}  // namespace
#endif

// Once a frame at Swap (renut_engine/perf/frame_stats.cpp): the frame's length and the limiter's sleep in it, in milliseconds,
// and its first and last system tick.
void StutterFrame(double ms, double limiter_ms, double render_ms, double gpu_ms, uint64_t from, uint64_t to) {
#if REX_PLATFORM_SWITCH
  const int least = REXCVAR_GET(ac1_stutter_ms);
  if (least <= 0)
    return;
  if (!g_started.exchange(true))
    StartThread([] { Record(); }, true);
  if (!from || ms - limiter_ms < double(least))
    return;
  const uint32_t asked = g_asked.load(std::memory_order_relaxed);
  if (asked - g_done.load(std::memory_order_acquire) >= kPending)
    return;
  g_frames[asked % kPending] = {from, to, float(ms), float(limiter_ms), float(render_ms), float(gpu_ms)};
  g_asked.store(asked + 1, std::memory_order_release);
#else
  (void)ms, (void)limiter_ms, (void)render_ms, (void)gpu_ms, (void)from, (void)to;
#endif
}

}  // namespace ac1
