// ac1-nx (2026-12-26): the end of rex/ppc/diet_ops.h (include that one): any-mode forms of the scalar float instructions that had
// none, above all the fused ones. The contract is the one of the forms there: the bits the instruction gives with the flush mode
// off, whatever the mode is, and a mode write only in the cold helpers. The generator writes them in the functions listed in
// fp_any_mode_functions (docs/ac1-any-mode.md). Tested by sdk/tests/fp_fused_any_mode_test.cpp.
#pragma once

#include <cmath>

#include <rex/ppc/fma_single.h>

namespace rex::ppc {

namespace detail {
// The plain expression with the mode cleared, as the *SingleSlow helpers of diet_ops.h.
#define REX_FP_MODE_OFF(NAME, EXPR)                                                                             \
  [[gnu::noinline, gnu::cold]] inline double NAME(double a, double b = 0.0, double c = 0.0) noexcept {          \
    REX_DIET_SLOW_SITE();                                                                                       \
    using P = rex::platform::FPSCRPlatform;                                                                     \
    const auto saved = P::getcsr();                                                                             \
    P::setcsr(decltype(saved)(saved & ~decltype(saved)(P::FlushMask)));                                         \
    REX_DIET_FP_BARRIER(a);                                                                                     \
    REX_DIET_FP_BARRIER(b);                                                                                     \
    REX_DIET_FP_BARRIER(c);                                                                                     \
    double r = EXPR;                                                                                            \
    REX_DIET_FP_BARRIER(r);                                                                                     \
    P::setcsr(saved);                                                                                           \
    return r;                                                                                                   \
  }
REX_FP_MODE_OFF(FmaddsSlow, FmaddsSingle(a, b, c))
REX_FP_MODE_OFF(FmaddSlow, std::fma(a, b, c))
REX_FP_MODE_OFF(AddDoubleSlow, a + b)
REX_FP_MODE_OFF(SubDoubleSlow, a - b)
REX_FP_MODE_OFF(MulDoubleSlow, a * b)
REX_FP_MODE_OFF(DivDoubleSlow, a / b)
REX_FP_MODE_OFF(SqrtDoubleSlow, std::sqrt(a))
REX_FP_MODE_OFF(SqrtSingleSlow, double(float(std::sqrt(a))))
REX_FP_MODE_OFF(ReciprocalSqrtSlow, double(float(1.0 / std::sqrt(a))))
REX_FP_MODE_OFF(FctidSlow, std::bit_cast<double>(fctid(a)))
REX_FP_MODE_OFF(FctiwSlow, std::bit_cast<double>(fctiw(a)))
#undef REX_FP_MODE_OFF

// What FmaddsAnyMode's fast path leaves: the instruction itself, which only a number below FLT_MIN makes depend on the mode, as an
// operand or as the result (FLT_MIN itself too: the exact sum may lie just below it). Not a cold function: exact ties are frequent
// (a time * 60 + 0.5: one in 16).
[[gnu::noinline]] inline double FmaddsRare(double a, double b, double c) noexcept {
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b) || IsBelowFloatMin(c)) return FmaddsSlow(a, b, c);
  const uint64_t result = std::bit_cast<uint64_t>(std::fma(a, b, c)) << 1;
  if (result - 1u < 0x7020000000000000ull) return FmaddsSlow(a, b, c);
  return FmaddsSingle(a, b, c);
}
}  // namespace detail

/// fmadds (fmsubs with -c; fnmadds, fnmsubs: the negated result): a * b + c rounded once to single, the bits of FmaddsSingle
/// (rex/ppc/fma_single.h). The sum is computed in double and then rounded to single. That is the instruction's result unless the
/// double lies exactly halfway between two singles, where only the exact sum tells the side. And the mode has no part in it when
/// the operands are zero or at least 2^-126 (or singles: multiples of 2^-149, normal numbers in double) and the result is too: the
/// exact sum is then a multiple of 2^-356, so a zero is exact and nothing is tiny in double.
/// Bit i of Known: operand i is proven to be a single (tools/single_floats.py) and needs no test.
template <unsigned Known = 0>
inline double FmaddsAnyMode(double a, double b, double c) noexcept {
  REX_ONE_MODE_PLAIN(FmaddsSingle(a, b, c));
  REX_DIET_CENSUS(2);
  const double d = std::fma(a, b, c);
  bool rare = IsBelowFloatMin(d) | ((std::bit_cast<uint64_t>(d) & 0x1FFFFFFFu) == 0x10000000u);
  if constexpr ((Known & 1) == 0) rare |= IsBelowFloatMin(a);
  if constexpr ((Known & 2) == 0) rare |= IsBelowFloatMin(b);
  if constexpr ((Known & 4) == 0) rare |= IsBelowFloatMin(c);
  if (rare) [[unlikely]] return detail::FmaddsRare(a, b, c);
  return double(float(d));
}

/// fsqrts: the root of a number of 2^-126 or more is not tiny, neither in double nor in single.
inline double SqrtSingleAnyMode(double a) noexcept {
  REX_ONE_MODE_PLAIN(double(float(std::sqrt(a))));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a)) [[unlikely]] return detail::SqrtSingleSlow(a);
  return double(float(std::sqrt(a)));
}
/// frsqrte as the generator writes it (the correctly rounded value); fres is DivSingleAnyMode(1.0, a).
inline double ReciprocalSqrtAnyMode(double a) noexcept {
  REX_ONE_MODE_PLAIN(double(float(1.0 / std::sqrt(a))));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a)) [[unlikely]] return detail::ReciprocalSqrtSlow(a);
  return RoundToSingleAnyMode(1.0 / std::sqrt(a));
}

/// The double-precision operations: with operands of zero or at least 2^-126 only a quotient can be tiny in double (as for
/// AddSingleAnyMode and the others: diet_ops.h).
inline double AddDoubleAnyMode(double a, double b) noexcept {
  REX_ONE_MODE_PLAIN(a + b);
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b)) [[unlikely]] return detail::AddDoubleSlow(a, b);
  return a + b;
}
inline double SubDoubleAnyMode(double a, double b) noexcept {
  REX_ONE_MODE_PLAIN(a - b);
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b)) [[unlikely]] return detail::SubDoubleSlow(a, b);
  return a - b;
}
inline double MulDoubleAnyMode(double a, double b) noexcept {
  REX_ONE_MODE_PLAIN(a * b);
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b)) [[unlikely]] return detail::MulDoubleSlow(a, b);
  return a * b;
}
inline double DivDoubleAnyMode(double a, double b) noexcept {
  REX_ONE_MODE_PLAIN(a / b);
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b)) [[unlikely]] return detail::DivDoubleSlow(a, b);
  const double d = a / b;
  if (d == 0.0 && a != 0.0) [[unlikely]] return detail::DivDoubleSlow(a, b);
  return d;
}
/// fmadd (fmsub, fnmadd, fnmsub as for FmaddsAnyMode).
inline double FmaddAnyMode(double a, double b, double c) noexcept {
  REX_ONE_MODE_PLAIN(std::fma(a, b, c));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a) || IsBelowFloatMin(b) || IsBelowFloatMin(c)) [[unlikely]] return detail::FmaddSlow(a, b, c);
  return std::fma(a, b, c);
}
inline double SqrtDoubleAnyMode(double a) noexcept {
  REX_ONE_MODE_PLAIN(std::sqrt(a));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a)) [[unlikely]] return detail::SqrtDoubleSlow(a);
  return std::sqrt(a);
}

/// fctid, fctiw: they round in the guest's mode, so a denormal is 0 except when that is upward or downward.
inline int64_t FctidAnyMode(double a) noexcept {
  REX_ONE_MODE_PLAIN(fctid(a));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a)) [[unlikely]] return std::bit_cast<int64_t>(detail::FctidSlow(a));
  return fctid(a);
}
inline int64_t FctiwAnyMode(double a) noexcept {
  REX_ONE_MODE_PLAIN(fctiw(a));
  REX_DIET_CENSUS(2);
  if (IsBelowFloatMin(a)) [[unlikely]] return std::bit_cast<int64_t>(detail::FctiwSlow(a));
  return fctiw(a);
}

}  // namespace rex::ppc
