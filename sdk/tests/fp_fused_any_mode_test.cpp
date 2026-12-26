// ac1-nx (2026-12-26): the any-mode forms of rex/ppc/fp_any_mode.h, above all FmaddsAnyMode, and the operand tests of the ones in
// rex/ppc/diet_ops.h, against the plain instruction with the host's flush mode OFF: the form must give the same bits with the mode
// off and with it on, in every rounding mode, and leave the mode alone. FmaddsAnyMode's reference is what the generated code runs:
// FmaddsSingle, and the float-compare form of it that tools/codegen_batch8.py writes.
//
// Operands: every triple of a list of edge values, then random ones of eight kinds that aim at the places where such a form can
// go wrong: exact ties and sums a hair beside one (the double rounding), results around FLT_MIN, cancellation, denormal singles
// and doubles, values that are no singles, and frame numbers (time * 60 + 0.5).
//
//   clang++ -O3 -mfma -std=c++23 -ffp-contract=off -fno-math-errno -Isdk/include -Isdk/thirdparty/simde
//           -Isdk/thirdparty/simde/simde sdk/tests/fp_fused_any_mode_test.cpp -o fp_fused_any_mode_test.exe
//   (without -mfma the fused operation is the C library's, as in the PC build of the game; the console's compiler: with
//   tools/tests/ac1_audio_natives/arm_host.cpp, run by qemu-aarch64, as tools/tests/ac1_visible_native/build_run_arm.py)
//   fp_fused_any_mode_test [millions of random sets = 20] [seed = 1] [control | time]          (the edge values with seed 1 only)
// "control" puts three wrong forms in the place of the right one, each of which must report differences: the plain instruction with
// the mode on, the double form without the test for ties, and the form without the test of operands that are not proven singles.
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <rex/ppc/diet_ops.h>

namespace {

using namespace rex::ppc;
using P = rex::platform::FPSCRPlatform;
using u64 = uint64_t;

#if defined(__aarch64__)
#define OPAQUE(x) __asm__ __volatile__("" : "+w"(x))
#else
#define OPAQUE(x) __asm__ __volatile__("" : "+x"(x))
#endif

void SetMode(bool flush, int rounding) {
  auto csr = P::getcsr();
  using C = decltype(csr);
  csr = C((csr & ~C(P::RoundMaskVal)) | C(P::GuestToHost[rounding]));
  csr = flush ? C(csr | C(P::FlushMask)) : C(csr & ~C(P::FlushMask));
  P::setcsr(csr);
}

constexpr int kBatch = 4096;
struct Set {
  double a, b, c;
};
Set g_in[kBatch], g_sets[kBatch];
uint32_t g_words[kBatch][3];  // g_sets as singles
u64 g_want[kBatch], g_got[kBatch];

// One pass of a form over the batch. The operands are hidden from the compiler one by one, so the forms stay scalar code and
// nothing is folded. `kLoaded`: they come as singles through the any-mode load, as in the generated code (the compiler sees them
// being widened, and narrows some operations on them).
template <bool kLoaded = false, typename F>
[[gnu::noinline]] void Run(F form, u64* out) {
  for (int i = 0; i < kBatch; ++i) {
    double r;
    if constexpr (kLoaded) {
      uint32_t a = g_words[i][0], b = g_words[i][1], c = g_words[i][2];
      __asm__ __volatile__("" : "+r"(a), "+r"(b), "+r"(c));
      r = form(SingleToDoubleAnyMode(a), SingleToDoubleAnyMode(b), SingleToDoubleAnyMode(c));
    } else {
      double a = g_sets[i].a, b = g_sets[i].b, c = g_sets[i].c;
      OPAQUE(a);
      OPAQUE(b);
      OPAQUE(c);
      r = form(a, b, c);
    }
    OPAQUE(r);
    out[i] = std::bit_cast<u64>(r);
  }
}

bool IsNan(u64 v) { return (v & 0x7FFFFFFFFFFFFFFFull) > 0x7FF0000000000000ull; }
bool g_control = false;
u64 g_failures = 0, g_checks = 0, g_nan_bits = 0, g_nan_bits_fused = 0;
void Compare(const char* name, const char* state) {
  g_checks += kBatch;
  if (std::memcmp(g_want, g_got, sizeof(g_want)) == 0) return;
  for (int i = 0; i < kBatch; ++i) {
    if (g_want[i] == g_got[i]) continue;
    if (IsNan(g_want[i]) && IsNan(g_got[i])) {  // of two NaN operands the compiler's order of a + b chooses one
      ++g_nan_bits;
      if (std::strstr(name, "madds") || std::strstr(name, "msubs")) ++g_nan_bits_fused;
      continue;
    }
    if (g_failures++ < 20 && !g_control)
      std::printf("FAILED %s (%s): %016llX %016llX %016llX gave %016llX, not %016llX\n", name, state,
                  (unsigned long long)std::bit_cast<u64>(g_sets[i].a), (unsigned long long)std::bit_cast<u64>(g_sets[i].b),
                  (unsigned long long)std::bit_cast<u64>(g_sets[i].c), (unsigned long long)g_got[i], (unsigned long long)g_want[i]);
  }
}

int g_rounding = 0;
// `plain` with the mode off is the reference; `form` in both modes.
template <bool kLoaded = false, typename Plain, typename Form>
void Check(const char* name, Plain plain, Form form) {
  SetMode(false, g_rounding);
  Run<kLoaded>(plain, g_want);
  for (const bool flush : {false, true}) {
    SetMode(flush, g_rounding);
    const auto before = P::getcsr();
    Run<kLoaded>(form, g_got);
    const auto after = P::getcsr();
    SetMode(false, 0);
    if ((before ^ after) & decltype(before)(P::FlushMask | P::RoundMaskVal)) {
      ++g_failures;
      std::printf("FAILED %s: it changed the mode\n", name);
    }
    Compare(name, flush ? "flush mode on" : "flush mode off");
  }
}

// tools/codegen_batch8.py's RexFmaddsFcmp (the generated precompiled header's REX_FMADDS).
[[gnu::always_inline]] inline double FmaddsFcmp(double a, double b, double c) {
  const float fa = float(a), fb = float(b), fc = float(c);
  if (__builtin_expect((double(fa) == a) & (double(fb) == b) & (double(fc) == c), 1)) return double(__builtin_fmaf(fa, fb, fc));
  return double(float(std::fma(a, b, c)));
}

u64 g_state = 1;
u64 Next() {
  g_state ^= g_state << 13;
  g_state ^= g_state >> 7;
  g_state ^= g_state << 17;
  return g_state;
}
double Make(u64 sign_and_mantissa, int exponent) {  // the mantissa from the word, 2^exponent
  return std::bit_cast<double>((sign_and_mantissa & 0x800FFFFFFFFFFFFFull) | (u64(exponent + 1023) << 52));
}
double Single(int low, int high) {  // a random single of an exponent from low to high
  return Make(Next() & 0x800FFFFFE0000000ull, low + int(Next() % unsigned(high - low + 1)));
}
double AnyDouble() {
  static const uint16_t exponents[] = {0,     0,     1,     2,     0x369, 0x36A, 0x380, 0x381, 0x382, 0x3FF, 0x47E, 0x47F,
                                       0x7FE, 0x7FF, 0x1FF, 0x200, 0x3BF, 0x3C0, 0x3C1, 0x3B4, 0x3B5, 0x43E, 0x43F, 0x5FE};
  const u64 r = Next(), how = Next();
  u64 e = (r >> 52) & 0x7FF, m = r & 0x000FFFFFFFFFFFFFull;
  if (how & 8) e = exponents[(how >> 8) % (sizeof(exponents) / sizeof(exponents[0]))];
  switch (how & 7) {
    case 0: m = 0; break;
    case 1: m = 0x000FFFFFFFFFFFFFull; break;
    case 2: m &= 0x000FFFFFE0000000ull; break;
    case 3: m = (m & 0x000FFFFFE0000000ull) | 0x10000000ull; break;
    default: break;
  }
  return std::bit_cast<double>((r & 0x8000000000000000ull) | (e << 52) | m);
}
double Denormal() { return std::ldexp(double(int64_t(Next() & 0xFFFFFF) - 0x800000), -149); }

Set Random() {
  const u64 how = Next();
  Set s;
  switch (how & 7) {
    case 0: s = {Single(-126, 127), Single(-126, 127), Single(-149, 127)}; break;
    case 1: s = {Single(-12, 12), Single(-12, 12), Single(-24, 24)}; break;
    case 2: {  // a product of about 25 bits, so often a tie, and a sum of nothing or of something the double cannot hold
      const int bits = 1 + int(how >> 8) % 23;
      const double x = double((Next() & ((1u << bits) - 1)) | 1 | (1u << (bits - 1))), y = double((Next() & ((1u << (24 - bits)) - 1)) | 1 | (1u << (23 - bits)));
      s = {std::ldexp(x, int(how >> 16) % 8 - 4), (how >> 40) & 1 ? -y : y, 0.0};
      if ((how >> 41) & 3) s.c = Single(-90, -20);
      break;
    }
    case 3: {  // half a unit of c's last place, or a hair beside it, from the product
      s.c = Single(-60, 60);
      const int e = std::ilogb(s.c) - 24;
      const double i = std::ldexp(double(Next() & (how & 256 ? 0xFF : 0xFFFFF)), -23);
      s.a = std::ldexp(1.0 + i, e);
      s.b = (how >> 40) & 1 ? 1.0 - i / 2 : -(1.0 - i / 2);
      if ((how >> 41) & 1) s.b = std::copysign(1.0 - i, s.b);
      break;
    }
    case 4: {  // around FLT_MIN
      const int e = -127 + int(how >> 8) % 4, p = int(how >> 16) % 60 - 30;
      s = {Single(p, p), Single(e - p, e - p), 0.0};
      if ((how >> 40) & 1) s.c = Single(-149, -120);
      if (((how >> 41) & 7) == 0) s = {std::ldexp(1.0, p), std::ldexp(1.0, -126 - p), -Make(0, -149 + int(how >> 50) % 8)};
      break;
    }
    case 5: {  // cancellation
      s = {Single(-70, 20), Single(-70, 20), 0.0};
      s.c = -double(float(s.a * s.b));
      if ((how >> 40) & 1) s.c = double(std::nextafterf(float(s.c), 0.0f));
      break;
    }
    case 6: {  // a frame number: a time in seconds, 30 or 60 a second
      s = {double(float(double(Next() % 1000000) / (how & 256 ? 30.0 : 7919.0))), how & 512 ? 60.0 : 30.0, how & 1024 ? 0.5 : 0.0};
      break;
    }
    default: s = {AnyDouble(), AnyDouble(), AnyDouble()}; break;
  }
  if (((how >> 44) & 15) == 0) s.a = Denormal();
  if (((how >> 48) & 15) == 0) s.b = Denormal();
  if (((how >> 52) & 15) == 0) s.c = Denormal();
  if (((how >> 56) & 7) == 0) s.a = std::bit_cast<double>(std::bit_cast<u64>(s.a) ^ (Next() & 0x1FFFFFFF));  // no single
  if (((how >> 59) & 7) == 0) s.b = std::bit_cast<double>(std::bit_cast<u64>(s.b) ^ (Next() & 0x1FFFFFFF));
  return s;
}

u64 g_rare = 0, g_slow = 0, g_ties = 0, g_mode = 0, g_fused = 0;
// The operands of the batch, those of `known` rounded to singles.
void Take(unsigned known) {
  SetMode(false, 0);
  for (int i = 0; i < kBatch; ++i) {
    Set s = g_in[i];
    if (known & 1) s.a = double(float(s.a));
    if (known & 2) s.b = double(float(s.b));
    if (known & 4) s.c = double(float(s.c));
    g_sets[i] = s;
    g_words[i][0] = std::bit_cast<uint32_t>(float(s.a));
    g_words[i][1] = std::bit_cast<uint32_t>(float(s.b));
    g_words[i][2] = std::bit_cast<uint32_t>(float(s.c));
  }
}
// How many operand sets reach the places the form is about.
void Count() {
  for (int i = 0; i < kBatch; ++i) {
    const Set& s = g_sets[i];
    const double d = std::fma(s.a, s.b, s.c);
    const bool tie = (std::bit_cast<u64>(d) & 0x1FFFFFFF) == 0x10000000;
    const bool tiny = IsBelowFloatMin(s.a) || IsBelowFloatMin(s.b) || IsBelowFloatMin(s.c) || IsBelowFloatMin(d);
    g_rare += tie || tiny;
    g_slow += tiny;
    g_ties += !IsNan(g_want[i]) && std::bit_cast<u64>(double(float(d))) != g_want[i];
  }
  g_fused += kBatch;
}

u64 g_seen[3] = {};  // the differences of the control's three wrong forms
template <unsigned kKnown>
void CheckFused() {
  Take(kKnown);
  const auto plain = [](double a, double b, double c) { return FmaddsSingle(a, b, c); };
  if (g_control) {
    const auto wrong = [&](int k, auto form) {
      const u64 before = g_failures;
      Check("a wrong form", plain, form);
      g_seen[k] += g_failures - before;
    };
    wrong(0, plain);
    wrong(1, [](double a, double b, double c) {
      const double d = std::fma(a, b, c);
      const bool rare = IsBelowFloatMin(a) || IsBelowFloatMin(b) || IsBelowFloatMin(c) || IsBelowFloatMin(d);
      return rare ? detail::FmaddsRare(a, b, c) : double(float(d));
    });
    wrong(2, [](double a, double b, double c) { return FmaddsAnyMode<7>(a, b, c); });
    return;
  }
  Check("fmadds", plain, [](double a, double b, double c) { return FmaddsAnyMode<kKnown>(a, b, c); });
  Count();
  SetMode(false, g_rounding);
  Run([](double a, double b, double c) { return FmaddsFcmp(a, b, c); }, g_got);
  SetMode(false, 0);
  Compare("RexFmaddsFcmp", "the other reference");
  if constexpr (kKnown == 7) Check<true>("fmadds of loaded singles", plain, [](double a, double b, double c) { return FmaddsAnyMode<7>(a, b, c); });
}

struct Cr {
  bool lt, gt, eq, un;
  void compare(double left, double right) noexcept {
    un = __builtin_isunordered(left, right);
    lt = __builtin_isless(left, right);
    gt = __builtin_isgreater(left, right);
    eq = left == right;
  }
  double bits() const { return double(lt | gt << 1 | eq << 2 | un << 3); }
};

#define FORM(EXPR) [](double a, double b, double c) { (void)b, (void)c; return EXPR; }
template <bool kLoaded>
void CheckOthers() {
  Check<kLoaded>("fadds", FORM(double(float(a + b))), FORM(AddSingleAnyMode(a, b)));
  Check<kLoaded>("fsubs", FORM(double(float(a - b))), FORM(SubSingleAnyMode(a, b)));
  Check<kLoaded>("fmuls", FORM(double(float(a * b))), FORM(MulSingleAnyMode(a, b)));
  Check<kLoaded>("fdivs", FORM(double(float(a / b))), FORM(DivSingleAnyMode(a, b)));
  Check<kLoaded>("fcmpu", [](double a, double b, double) { Cr cr; cr.compare(a, b); return cr.bits(); },
                [](double a, double b, double) { Cr cr; CompareAnyMode(cr, a, b); return cr.bits(); });
  Check<kLoaded>("fmsubs", FORM(FmaddsSingle(a, b, -c)), FORM(FmaddsAnyMode(a, b, -c)));
  Check<kLoaded>("fnmadds", FORM((-FmaddsSingle(a, b, c))), FORM((-FmaddsAnyMode(a, b, c))));
  Check<kLoaded>("fnmsubs", FORM((-FmaddsSingle(a, b, -c))), FORM((-FmaddsAnyMode(a, b, -c))));
  Check<kLoaded>("fsqrts", FORM(double(float(std::sqrt(a)))), FORM(SqrtSingleAnyMode(a)));
  Check<kLoaded>("fres", FORM(double(float(1.0 / a))), FORM(DivSingleAnyMode(1.0, a)));
  Check<kLoaded>("frsqrte", FORM(double(float(1.0 / std::sqrt(a)))), FORM(ReciprocalSqrtAnyMode(a)));
  Check<kLoaded>("fadd", FORM(a + b), FORM(AddDoubleAnyMode(a, b)));
  Check<kLoaded>("fsub", FORM(a - b), FORM(SubDoubleAnyMode(a, b)));
  Check<kLoaded>("fmul", FORM(a * b), FORM(MulDoubleAnyMode(a, b)));
  Check<kLoaded>("fdiv", FORM(a / b), FORM(DivDoubleAnyMode(a, b)));
  Check<kLoaded>("fmadd", FORM(std::fma(a, b, c)), FORM(FmaddAnyMode(a, b, c)));
  Check<kLoaded>("fsqrt", FORM(std::sqrt(a)), FORM(SqrtDoubleAnyMode(a)));
  Check<kLoaded>("fctid", FORM(std::bit_cast<double>(fctid(a))), FORM(std::bit_cast<double>(FctidAnyMode(a))));
  Check<kLoaded>("fctiw", FORM(std::bit_cast<double>(fctiw(a))), FORM(std::bit_cast<double>(FctiwAnyMode(a))));
}

void CheckBatch(unsigned turn) {
  switch (turn & 7) {
    case 0: CheckFused<0>(); break;
    case 1: CheckFused<1>(); break;
    case 2: CheckFused<2>(); break;
    case 3: CheckFused<3>(); break;
    case 4: CheckFused<4>(); break;
    case 5: CheckFused<5>(); break;
    case 6: CheckFused<6>(); break;
    default: CheckFused<7>(); break;
  }
}

// Nanoseconds for a stretch of n fused operations between vector code: the mode switched off and on around the plain form, against
// the any-mode form with the mode left on. `chain`: each result is the next one's operand.
template <bool kNew, bool kChain>
[[gnu::noinline]] double Stretch(int n, int rounds) {
  SetMode(true, 0);
  const auto on = P::getcsr();
  const auto off = decltype(on)(on & ~decltype(on)(P::FlushMask));
  double x[8] = {1.25, 1.5, 0.75, 1.125, 0.625, 1.75, 0.875, 1.0625}, k = 0.40625, m = 0.8125;
  OPAQUE(k);
  OPAQUE(m);
  const auto t0 = std::chrono::steady_clock::now();
  for (int r = 0; r < rounds; ++r) {
    if constexpr (!kNew) P::setcsr(off);
    double v = x[0];
    OPAQUE(v);
    for (int i = 0; i < n; ++i) {
      if constexpr (kNew) v = FmaddsAnyMode<7>(kChain ? v : x[i], k, m);
      else v = FmaddsFcmp(kChain ? v : x[i], k, m);
      OPAQUE(v);
      if constexpr (!kChain) x[i] = v;
    }
    x[0] = v;
    if constexpr (!kNew) P::setcsr(on);
  }
  const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
  SetMode(false, 0);
  return ns / rounds;
}

}  // namespace

int main(int argc, char** argv) {
  const u64 millions = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20;
  const u64 seed = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1;
  g_state = seed * 0x9E3779B97F4A7C15ull | 1;
  g_control = argc > 3 && argv[3][0] == 'c';
  const auto saved = P::getcsr();
  if (argc > 3 && argv[3][0] == 't') {
    for (const int n : {1, 2, 4, 8}) {
      const int rounds = int(millions * 1000000 / 8);
      std::printf("%d fused operations: switched %.1f ns, any-mode %.1f ns; as a chain %.1f, %.1f ns\n", n, Stretch<false, false>(n, rounds),
                  Stretch<true, false>(n, rounds), Stretch<false, true>(n, rounds), Stretch<true, true>(n, rounds));
    }
    P::setcsr(saved);
    return 0;
  }
  static const u64 magnitudes[] = {
      0x0000000000000000, 0x0000000000000001, 0x000FFFFFFFFFFFFF, 0x0010000000000000, 0x0170000000000000,  // up to DBL_MIN, 2^-1000
      0x3690000000000000, 0x36A0000000000000, 0x36A8000000000000, 0x3800000000000000, 0x380FFFFFC0000000,  // 2^-150, denormal singles
      0x380FFFFFFFFFFFFF, 0x3810000000000000, 0x3810000000000001, 0x3810000020000000, 0x3820000000000000,  // around FLT_MIN
      0x3BF0000000000000, 0x3C00000000000000, 0x3E60000000000000, 0x3E70000000000000, 0x3E70000020000000,  // 2^-64 2^-63 2^-25 2^-24
      0x3FE0000000000000, 0x3FEFFFFFE0000000, 0x3FEFFFFFFFFFFFFF, 0x3FF0000000000000, 0x3FF0000000000001,
      0x3FF0000010000000, 0x3FF0000020000000, 0x3FF0000030000000, 0x3FF8000000000000, 0x404E000000000000,  // ties, 1.5, 60
      0x4170000000000000, 0x4170000010000000, 0x4340000000000000, 0x41E0000000000000, 0x43E0000000000000,  // 2^24 2^53 2^31 2^63
      0x47EFFFFFE0000000, 0x47EFFFFFF0000000, 0x47F0000000000000, 0x7FEFFFFFFFFFFFFF,                      // FLT_MAX, past it
      0x7FF0000000000000, 0x7FF8000000000000, 0x7FF0000000000001};
  constexpr int kEdges = 2 * int(sizeof(magnitudes) / sizeof(magnitudes[0]));
  const auto edge = [&](int i) { return std::bit_cast<double>(magnitudes[i >> 1] | (u64(i & 1) << 63)); };
  u64 edges = 0;
  int filled = 0;
  for (int i = 0; i < kEdges * kEdges * kEdges && seed == 1; ++i) {
    g_in[filled++] = {edge(i % kEdges), edge(i / kEdges % kEdges), edge(i / kEdges / kEdges)};
    if (filled < kBatch && i + 1 < kEdges * kEdges * kEdges) continue;
    for (; filled < kBatch; ++filled) g_in[filled] = g_in[0];
    filled = 0;
    for (g_rounding = 0; g_rounding < 4; ++g_rounding) {
      for (unsigned known = 0; known < 8; ++known) CheckBatch(known);
      if (!g_control) {
        Take(0);
        CheckOthers<false>();
        Take(7);
        CheckOthers<true>();
      }
    }
    edges += kBatch;
  }
  if (edges) std::printf("%llu edge sets, each with 8 kinds of known operands in 4 rounding modes\n", (unsigned long long)edges);
  g_rare = g_slow = g_ties = g_fused = 0;
  for (u64 batch = 0; batch * kBatch < millions * 1000000; ++batch) {
    for (Set& s : g_in) s = Random();
    const unsigned r = unsigned(Next() >> 40) & 15;  // to nearest mostly, toward zero (the game's other mode), up, down
    g_rounding = r < 11 ? 0 : r < 14 ? 1 : r == 14 ? 2 : 3;
    CheckBatch(unsigned(batch));
    if ((batch & 15) == 0 && !g_control) {
      Take(0);
      CheckOthers<false>();
      Take(7);
      CheckOthers<true>();
    }
  }
  P::setcsr(saved);
  std::printf("%llu million random sets, %llu comparisons; of %llu fused ones %llu on the rare path, %llu with the mode cleared, "
              "%llu where the double form is wrong; %llu NaNs of other bits (%llu fused)\n",
              (unsigned long long)millions, (unsigned long long)g_checks, (unsigned long long)g_fused, (unsigned long long)g_rare,
              (unsigned long long)g_slow, (unsigned long long)g_ties, (unsigned long long)g_nan_bits, (unsigned long long)g_nan_bits_fused);
  if (g_control) {
    const bool seen = g_seen[0] && g_seen[1] && g_seen[2];
    std::printf("CONTROL %s: differences of the plain form %llu, without the test for ties %llu, without the operands' test %llu\n",
                seen ? "ok" : "FAILED", (unsigned long long)g_seen[0], (unsigned long long)g_seen[1], (unsigned long long)g_seen[2]);
    return seen ? 0 : 1;
  }
  std::printf(g_failures ? "RESULT: FAILED, %llu differences\n" : "RESULT: ok, %llu differences\n", (unsigned long long)g_failures);
  return g_failures ? 1 : 0;
}
