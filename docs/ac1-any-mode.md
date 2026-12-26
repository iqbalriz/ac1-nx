# Scalar float code that does not switch the flush mode (2026-12-26)

The 360's vector unit reads and writes a denormal number as zero, its scalar unit does not. On the console both are one unit with one
mode word, and every change between them is a read and a write of it: 44 ns a pair (`msr fpcr` waits for everything before it). In the
town with 54 people 3.2 to 3.7 ms of the game threads' time a frame stood there: the animation, the scene and the physics mix the two in
short stretches.

`fp_any_mode_functions` in `app/renut_config.toml` lists functions in which the generator writes every scalar float instruction in a form
that gives **the same bits in either mode** (`rex/ppc/diet_ops.h`, `rex/ppc/fp_any_mode.h`): a test of the operands, the plain instruction,
and a cold helper that does switch the mode for the few operands under 1.18e-38 (2^-126), and for results that would be. Exact, unlike the base's
`BLUR_FPCR_ONE_MODE`, which leaves the mode on for everything and takes such numbers for zero; that option stays off here.

Which functions: those whose scalar arithmetic comes a few instructions at a time between vector code. A long scalar stretch is cheaper
behind one switch: a form costs 2 to 6 cycles more than its instruction. The hand-written natives (`ac1_hand_*.h`) use the same forms.

Fused operations (`fmadds` and its family) had no form before: the sum is computed in double and rounded to single, which is the
instruction's result unless the double lies exactly between two singles. Those (a frame number: time * 60 + 0.5, one in 16) go through the
exact path.

A fault found on the way: the older forms tested for a denormal **double**. The compiler narrows `float(double(x) + double(y))` to single
precision, where the mode reads a denormal single as zero, so the test is now for anything under 2^-126 (`IsBelowFloatMin`). The base has the
old test.

Checked: `sdk/tests/fp_fused_any_mode_test.cpp`, PC with and without FMA (350 million random sets a seed and 250 million comparisons of edge
values) and the console's compiler under qemu (25 million): 0 differences; its `control` puts three wrong forms in, and each is found.
