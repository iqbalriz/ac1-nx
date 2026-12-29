// native_standins.h (ac1-nx, 2026-12-29): what the generated code and the natives ask of the rest of the program, for the tests in tools/tests/ac1_*_native*: one file for all of them, so
// that a check the generator gains is added in one place. Included once, by the test's test.cpp, after "cpu/banjo_hot_prelude.h" and <cstdio>, <cstdlib>.
// The generated code's own checks (the PC build has them on) are counted in g_failed_checks, 0 wanted.
#pragma once
extern "C" {
int g_failed_checks = 0;
volatile unsigned long long g_rex_ro_checked = 0, g_rex_flush_flow_checked = 0, g_rex_r1_checked = 0, g_rex_promoted_calls = 0, g_rex_stack_fwd_checked = 0, g_rex_lr_write_checked = 0;
volatile unsigned long long g_rex_diet_census[6] = {}, g_rex_nx_census[64] = {};
unsigned long long g_rex_stack_vectors_compared = 0, g_rex_stack_lanes_compared = 0;
unsigned char g_rex_indirect_census = 0;
void RexRoMismatch(unsigned a) noexcept { if (g_failed_checks++ < 5) std::printf("  constant at %08X differs from the image\n", a); }
void RexR1Mismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  r1 check"); }
void RexFlushFlowMismatch(int on) noexcept { ++g_failed_checks; std::printf("  flush check (%d)\n", on); }
void RexPromotedMismatch(unsigned) noexcept {}  // no function table here
void RexStackFwdMismatch(unsigned) noexcept { ++g_failed_checks; std::puts("  stack forward check"); }
void RexStackRangeBroken(unsigned long long) noexcept { ++g_failed_checks; std::puts("  stack range check"); }
void RexStackVectorMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; std::puts("  stack vector check"); }
void RexStackLaneMismatch(double, double) noexcept { ++g_failed_checks; std::puts("  stack lane check"); }
void RexStackWordMismatch(unsigned, unsigned) noexcept { ++g_failed_checks; std::puts("  stack word check"); }
void RexLrWriteMismatch(unsigned long long, unsigned long long) noexcept { ++g_failed_checks; std::puts("  lr check"); }
void RexIndirectCensus(unsigned, unsigned, unsigned) noexcept {}
#if defined(REX_INDIRECT_SHARED)  // the console's calls by address keep what they found
uint64_t rex_targets[2048] = {};
unsigned char g_rex_site_cache_dirty = 0;
#endif
}
namespace rex::syscount {
void Census(unsigned, uint64_t) {}
void CensusDenormalSite(uint64_t) {}
void CensusFpuRegionEnd(unsigned) {}
void CensusSite(unsigned) {}
}  // namespace rex::syscount
namespace rex::runtime {
PPCFunc* ResolveIndirectFunction(uint32_t a) {
  std::printf("no function at %08X\n", a);
  std::exit(3);
}
}  // namespace rex::runtime
#if !defined(NATIVE_STANDINS_NO_KEYS)
// The natives' keys: all on from the start. (Base idea 2903: the call that finds a key unread runs the game's code; with a table of zeros and an Init that wrote nothing, every native that asks On()
// declined every call, and the physics test compared the game's code with itself.)
namespace banjo::hand {
uint8_t g_state[kNatives];
[[maybe_unused]] static const bool g_all_on = [] { for (uint8_t& s : g_state) s = 2; return true; }();
uint8_t Init(uint32_t which) { return g_state[which] = 2; }
void Count(uint32_t, uint32_t) {}
}  // namespace banjo::hand
#endif
