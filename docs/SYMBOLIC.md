# Awaken exact symbolic optimization

The existing Rune compiler automatically applies this pass in normal optimized
LLVM and WASM emission. No alternate backend or language syntax. --no-opt
retains the original expression and loop. BigUInt is shared with Bones host
mathematics; the compile-time coefficient ring is exact modulo 2^64 or 2^128.
There is no new runtime BigUInt type.

- Admit only typed exact integer names, literal pack64/pack128, addition,
  subtraction, multiplication and unary sign. No calls, heap access,
  division, dynamic packs, bit ops, conditional expressions or floating
  point in a polynomial. Eager computations and errors elsewhere remain.
- Normalize monomials by sorted slot IDs and combine equal coefficients.
  Canonical residue arithmetic allows cancellation even on overflow.
- Factor the polynomial with deterministic multivariate Horner selection;
  prefer the variable occurring in the largest number of terms. Emit only
  if the resulting expression tree has fewer nodes than the original.
  This is a bounded heuristic, not a globally optimal arithmetic circuit.
- For a repeat containing exactly one assignment, normalize its expression
  and subtract the previous state. If no state variable remains, prove
  the update is state + invariant and emit state + count * invariant.
  Count validation precedes the direct formula, including invalid or zero
  counts. No runtime iteration remains for this pattern.
- Cap at 64 monomials, degree 16, 8192 work ticks and 128 plan nodes.
  Exceeding any cap falls back to ordinary emission.
- X-Ray inspect fields symbolic_expressions, symbolic_nodes_removed and
  symbolic_loops count static candidates (not dynamic time saved).
  Existing range and finite proof mechanisms remain separate.
- LLVM supports private u128; WASM supports u64 only. Arithmetic is public
  data computation, not constant-time or secret-safe cryptography.

Reproduce:
node tests/native/check_symbolic.mjs build-frontend/skell
python tests/native/check_symbolic.py build-frontend/skell

Tests compare 12000 deterministic full-range input cases per mode,
including cancellation, Horner factoring, coefficient folding, modular
overflow, count limits, zero trips, division and pack traps. Native tests
also cover wide multiplication and wrap. WASM benchmark alternates raw
and optimized execution of a source loop (4096 calls, 4096 repeats) with
identical output checks; medians discard the first two rounds. Do not
generalize this to all software.

Next: affine recurrences with non-unit multiplier, polynomial sums,
exact integer constraint reasoning, alternative factor ordering and
cost models, source-visible arbitrary precision, typed symbolic
differentiation and separately proven strict floating-point transforms.

## Isolated local evidence

With a minimal typed-AST adapter and checksum-matched BigUInt/symbolic headers, GCC -O2 -Wall -Wextra -Werror and Clang ASan/UBSan each passed 100,000 full-range input sets per integer width. Cancellation 13→1 expression nodes, common factoring 11→7, coefficient folding 17→3 (u64) and 29→3 (u128). These are planner-level structural reductions, not execution timings. The actual parser/emitter module smoke and full backend differential tests require exact-head CI.

## Phase VIII: proof-checked candidate search and affine recurrences

Search up to four variable orders (frequency, ascending slot, descending slot, degree frequency), reconstruct the normalized polynomial of each candidate, and select by tree size then multiplication count. The additional search is bounded per candidate. For a single state update P(s)=A*s+B, split the canonical polynomial into invariant A and B. A=1 remains direct addition; otherwise compose (A,B) with itself to obtain (A*A,A*B+B), consume one bit of the count at a time and apply selected powers to state. This is O(log n) even in modular rings with noninvertible A, preserves wrapping, and retains the checked count. Nonadditive loops with static cap below 32 stay ordinary. Multiple state updates, arbitrary nonlinear recurrences, secret-safe execution and general equation solving remain outside this pass. X-Ray reports symbolic_affine_loops and symbolic_verified_candidates. No runtime measurements claimed until executed.


## Evidence-driven learning foundation

Run locally with an existing compiler and Node:

    python tools/awaken_train.py --compiler build-frontend/skell --state awaken-corpus.json --budget 32

Repeat the same command to advance generations. Each invocation generates up to
128 previously unseen synthetic polynomials, prioritizes prior weak structural
reductions, mutates hard cases, and retains a bounded corpus (512 records).
The original and optimized WASM outputs must both match a Python arbitrary-
precision integer oracle on 128 input sets per program before the result
is admitted. Alternating same-process medians are recorded, along with
compiler fingerprint, engine, proof counts and generation. Timing is a noisy
tertiary research signal, not a correctness criterion or a proof of global
optimality. State replacement is atomic; on failure the previous corpus is
preserved. Only local synthetic inputs are used; no source harvesting, network,
automatic production changes or security claims. Web CI runs two generations
and publishes the resulting synthetic corpus artifact. To continue it on
another machine, explicitly supply the prior JSON file.

This is an actual bounded feedback loop for discovering and retaining harder
challenges. Candidate compilation itself uses proof-checked structural
selection, not a learned latency model. The next research stage is calibrated
hardware-specific cost models, multi-state polynomial sum/recurrence synthesis,
and opt-in replay of larger corpora with independent qualification.

## Polynomial summation

Two sequential exact integer assignments can be collapsed when one advances an index by an invariant stride and the other accumulates a polynomial of that index (degree <=3). Both assignment orders are supported, including modular overflow. The compiler computes symbolic forward differences and uses sum of binomial coefficients: total delta = sum of difference[j] * choose(n,j+1). Finite differences must terminate at zero; each synthesized coefficient is reconstructed by the existing proof checker. Count is validated first. For n<=4096, products for choose(n,1..4) fit in u64 whenever n>=k; when n<k a zero factor produces exact zero even with wrapping subtract. Division occurs only in these exact count products, not the modular value ring. Native u64/u128 and WASM u64; arbitrary nonlinear or coupled recurrence remains unchanged. Code uses direct formula, no runtime summation. Tests cover independent sequential oracle, both update orders, zero/max count, signed bit patterns and count traps.

## Learned search profile

SkellAwakenLearn fits ridge regression to actual verified candidate expression-node costs (384 training and 128 disjoint holdout polynomials). The ordinary four strategies always run; an explicitly supplied profile ranks up to 24 permutations and proposes at most two additional candidates. Exact reconstruction and smaller structural cost gate selection. Use skell compile SOURCE OUTPUT.wasm --awaken-profile MODEL or inspect SOURCE --awaken-profile MODEL. Immutable bounded profile, not executable code; native incremental cache bypassed for profiled functions. No latency or general algorithm invention claim. Test held-out error, proof validity, structural non-regression and WASM differential output.

## Separable product synthesis

Enumerate disjoint variable partitions (up to four variables). Split canonical monomials into a rectangular coefficient grid. With a unit pivot, reconstruct left/right factors from the corresponding row/column; require their product to match the original polynomial exactly modulo the integer width. Each emitted candidate must pass the independent plan verifier and improve the existing structural score. This discovers products such as a*c+a*d+b*c+b*d → (a+b)*(c+d), rather than only choosing a variable factoring order. Nonrectangular, nonunit-only or rank>1 grids conservatively retain the previous search. No general symbolic factorization claim.
