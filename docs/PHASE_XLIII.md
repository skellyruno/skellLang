# Phase XLIII — rectangular learning and general affine jumps

Parent 086073704f0daf1651bacd92b01f3e8e1c6ea277; Phase XLII run 49721761953 passed 10/10.
No additional milestones claimed, no default compiler changes.

Awaken: immutable rectangular affine projection with augmented moments
G'=A G A^T, B'=A B; new dimension 1..128, row bound
100*sum(abs(coefficients))+abs(shift)<=100. Ridge retuning refits the
same sufficient statistics. Caller supplies feature semantics; nonlinear
features, arbitrary new information, learned feature search, forgetting,
and unrestricted neural changes are not supported. Dropping a dimension
can lose information; preserve the original model. Not a privacy claim.
16 dyadic pooled-refit cases, 4096 held-out comparisons, exact weight
parity, merge, checkpoint and continuation, rejection of invalid changes.
Local GCC O2 warnings-as-errors and Clang ASan/UBSan passed.

Genesis: native C++17 AffineJump uses repeated squaring of a general
64-bit GF(2) affine operator f(x)=Mx XOR b, exact equality cycle detection
on squared operators, and bounded 64-bit count traversal. Independent
row oracle passed 12288 full-width jumps, 199680 basis/zero comparisons
and 1536 sequential comparisons over 48 maps. 1372 of 3072 logical
power table entries reused; not a measured memory or speed claim.
Known algebra, not novel mathematics. No general nonlinear maps,
generated Skell source, compiler lowering or Wasm qualification yet.
GCC O2 warnings-as-errors and Clang ASan/UBSan passed. No timings claimed.

Existing draft PR preserved, new native CI tests added. Windows/full
integration pending. Library directive/Quick4 not recovered on retry;
existing repository rules and prior exact Phase XLII source retained.
