// ac1-nx (2026-12-27): textures unpacked without the lock of the game's GPU memory (ac1_unpack_unlocked), so that a frame no longer
// stands still while a town loads. The picture stays the same.
//
// What happened. The game's "Loading" thread makes a texture in 0x827D2E48: it takes the lock of the GPU memory's manager
// ([82CB7DDC], the lock is its first word), gets a block, unpacks the texture into it (0x829E42A0) and gives the lock back at the
// end. Every frame needs the same lock: its last task (0x827D1250) for the housekeeping below, its own loading task (0x821747C8) for
// each buffer it makes or frees. So a frame waited for a whole texture, or for several, since the loading thread has the lock back
// before the waiting one is awake. Measured on the PC with a census of the game's locks, since taken out (200 s on foot through Masyaf): held 196 times
// for 0.3 ms and more, up to 9.9 ms, all of them this function; the frame waited for it up to 6.1 ms. On the Switch, whose
// unpacking takes some ten times as long, these are the pauses of 40 to 100 ms at the edge of a new quarter.
//
// What the lock is for. The manager's lists, and the blocks' places: once a frame 0x827D1250 has 0x821489B8 move a block into a
// gap further down (it copies the block and tells the texture its new address). Nothing else moves one. The unpacking itself
// touches the new texture's own block and memory of its own (no static data: tools of the port, static_writes.py; Direct3D's part
// of it, the cache range at 0x8214F1E0, is atomic for a thread that does not own the device).
//
// So: the lock is given back for the unpacking and taken again after it, and a frame whose end falls into one moves no
// block. A frame's end without a move is an ordinary one for the game (nothing to move: it returns 0, and nobody reads it).
// After kMostPutOff such ends in a row the next texture is unpacked the game's way, so that the blocks are moved in the end.
#include "renut_pch.h"

#include <atomic>
#include <chrono>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(ac1_unpack_unlocked, true, "Assassin's Creed",
                    "Textures are unpacked without the lock of the game's GPU memory, which every frame needs too: no frame waits for "
                    "a texture while a town loads. false: with it, as the game does. All of it: src/ac1_textures.cpp");

REX_EXTERN(__imp__RtlEnterCriticalSection);
REX_EXTERN(__imp__RtlLeaveCriticalSection);
REX_EXTERN(__imp__sub_829E42A0);
REX_EXTERN(__imp__sub_821489B8);

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kManager = 0x82CB7DDC;  // the pointer to the manager; its first word is the lock
constexpr uint32_t kMostPutOff = 120;

// Textures being unpacked without the lock. Written only by a thread that has the lock, read by the frame's end, which has it too.
std::atomic<uint32_t> g_unpacking{0};
std::atomic<uint32_t> g_put_off{0};  // frame ends in a row that moved no block because of one
std::atomic<uint32_t> g_put_off_all{0};

// Whether the calling thread has the lock, once: only then does leaving it once give it to others.
bool HeldOnce(uint32_t section, PPCContext& ctx, uint8_t* base) {
  return REX_LOAD_U32(section + 0x14) == 1 && REX_LOAD_U32(section + 0x18) == REX_LOAD_U32(ctx.r13.u32 + 0x100);
}

void Note(double ms) {
  static std::atomic<uint32_t> textures{0};
  static std::atomic<uint32_t> all_us{0}, longest_us{0};
  static std::atomic<int64_t> said{0};
  const uint32_t us = uint32_t(ms * 1000);
  const uint32_t n = textures.fetch_add(1, std::memory_order_relaxed) + 1;
  const uint32_t sum = all_us.fetch_add(us, std::memory_order_relaxed) + us;
  uint32_t longest = longest_us.load(std::memory_order_relaxed);
  while (us > longest && !longest_us.compare_exchange_weak(longest, us, std::memory_order_relaxed)) {
  }
  const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();
  int64_t last = said.load(std::memory_order_relaxed);
  if (now - last < 20 || !said.compare_exchange_strong(last, now, std::memory_order_relaxed))
    return;
  REXLOG_INFO("[ac1] textures unpacked without the memory's lock: {} so far in {} ms, the longest {:.1f} ms; {} frame ends moved no block meanwhile",
              n, sum / 1000, double(std::max(longest, us)) / 1000, g_put_off_all.load(std::memory_order_relaxed));
}

}  // namespace

// Unpacks a texture; its only caller is 0x827D2E48. r3 the unpacker's context, r4 the texture, r6 and r7 the packed data.
REX_HOOK_RAW(sub_829E42A0) {
  const uint32_t manager = REX_LOAD_U32(kManager);
  const uint32_t section = manager ? REX_LOAD_U32(manager) : 0;
  if (!section || !REXCVAR_GET(ac1_unpack_unlocked) || g_put_off.load(std::memory_order_relaxed) >= kMostPutOff || !HeldOnce(section, ctx, base)) {
    __imp__sub_829E42A0(ctx, base);
    return;
  }
  const uint32_t texture = ctx.r4.u32;
  const uint32_t place = REX_LOAD_U32(texture + 32) & 0xFFFFF000u;
  const uint64_t context = ctx.r3.u64;
  g_unpacking.fetch_add(1, std::memory_order_relaxed);
  ctx.r3.u64 = section;
  __imp__RtlLeaveCriticalSection(ctx, base);
  ctx.r3.u64 = context;
  const auto from = Clock::now();
  __imp__sub_829E42A0(ctx, base);
  const double ms = std::chrono::duration<double, std::milli>(Clock::now() - from).count();
  const uint64_t result = ctx.r3.u64;
  ctx.r3.u64 = section;
  __imp__RtlEnterCriticalSection(ctx, base);
  ctx.r3.u64 = result;
  g_unpacking.fetch_sub(1, std::memory_order_relaxed);
  if ((REX_LOAD_U32(texture + 32) & 0xFFFFF000u) != place) [[unlikely]]
    REXLOG_ERROR("[ac1] a texture was moved while it was being unpacked: {:08X} from {:08X} to {:08X}", texture, place,
                 REX_LOAD_U32(texture + 32) & 0xFFFFF000u);
  Note(ms);
}

// Moves one block of the GPU memory into a gap; its only caller is the frame's end, which has the lock. r3 1: it moved one.
REX_HOOK_RAW(sub_821489B8) {
  if (g_unpacking.load(std::memory_order_relaxed)) {
    g_put_off.fetch_add(1, std::memory_order_relaxed);
    g_put_off_all.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = 0;
    return;
  }
  g_put_off.store(0, std::memory_order_relaxed);
  __imp__sub_821489B8(ctx, base);
}
