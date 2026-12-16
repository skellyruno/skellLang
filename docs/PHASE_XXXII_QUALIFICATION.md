# Phase XXXII — recursive discovery intelligence

Baseline 9daf699a829eafe53b475085fa9ef9a78d82fc1d passed all nine
CI jobs (49640627109). Exact-head Linux compiler artifact 16926769546,
ZIP SHA256 448bd3bfd0bc709348ee9ee2967a83fed86c42f3b85033926de62dcb904c5e76.
Master directive recovered; Quick4 search did not locate the kit.

## Exact recurrence synthesis beyond finite differences

Over Z/(2^32), the polynomial substitution operator T admits a monic
relation T^d p = sum(c_i T^i p) for certain observables. The new search
finds relations of order <=3 by elimination with odd unit pivots. If
columns are dependent modulo two, later unit-pivot searches cannot
recover full rank; stop and use the alternative. The closure solver
constructs a finite invariant monomial span of at most three terms,
then derives a division-free characteristic polynomial via determinant
expansion. Cayley-Hamilton supplies a monic relation even when the
earlier solver cannot divide by even coefficients. This is an
application of established mathematics, not new universal mathematics.
Independent certificate replay uses variable-string monomials and its
own symbolic substitution, rejects corrupted coefficient identities.
The emitted Rune 2 computes t^n in the quotient by the monic relation,
then combines the initial observables. Both binary powering orders
use typed u64 wrap and project low 32 bits; n and input states are
admitted as u32. Maximum 32 rounds, no approximate floating arithmetic.
Scope remains <=3 states, degree <=8, <=64 polynomial terms, <=3
relation order (Newton path retains its existing order-six limit).
Unsupported or nonclosing maps may still have undiscovered algorithms.

## Qualification

Twelve maps include Fibonacci/Tribonacci, exponential, oscillatory,
nonlinear lifted observables and four nonunit-pivot families. Each
backend: 10,240 sequential, 20,480 full-u32 independent matrix-reference,
20,480 composition and 3,200 Wasm word checks = 54,400. Both pass, plus
12 independently verified certificates and 12 corrupted certificate
rejections per backend, 290 invalid Wasm argument traps per backend
(sum of dimension*(dimension+1)*5 over fixtures), three unsupported
linear-relation fixtures. Prior Phase XXXI both backends rerun against
latest compiler: 66,048 checks each, all pass. These are output-word
checks, not distinct independent problem domains. Existing neural and
crypto baseline CI green; not modified or claimed improved this pass.

## Performance

AMD EPYC 9V74, Clang17 -O3 -march=native -ffp-contract=off; direct
compiled calls on 257 deterministic states per count, 3 warmup and 9
rotated measured rounds, 8 repetitions at 4096, 64 elsewhere. Exact
output equality and checksum against optimized C++ fast doubling.
First C++ comparator scanned all 32 bits; preserve as weaker rejected
baseline, replace with significant-bit fast doubling. Strong final
first/pinned repeat at 4096, median ns/call:
Skell sequential 1131.449416/1135.655156, left 30.902237/30.902724,
right 19.523346/19.528696, C++ checked loop 1128.478113/1119.307879,
C++ checked fast doubling 24.954767/24.954767. Right is 57.95–58.15x
over sequential, 1.58x over left, 1.28x over this C++ baseline.
At count 1 ordinary loop faster; at UINT32_MAX pinned left 59.881080,
right 79.491063, C++ doubling 58.469054 ns. Do not choose a global
winner. C++ rejects invalid arguments through exceptions; Skell traps.
No general language ranking, end-to-end compiler speed claim, or
guarantee on unseen workloads. Keep both generators explicit opt-in.

## Recursive proof-method scheduling

Three methods: existing Newton, unit-pivot and closure. Profile actual
bounded symbolic attempts, including failed substitutions, and train
on 18 distinct maps. Compare all six fixed permutations and a one-
feature decision split (six structural Boolean features). Require
>5% lower validation substitution count than all fixed permutations.
Nine validation maps: 44 vs best fixed 58; learned split is all self
linear coefficients equal one. Freeze before 12 test maps: 86 vs
best fixed 110 (21.82% fewer); training-selected fixed 113; default
Newton/unit/closure 114. All routes accept same ten and reject two.
Fresh selected proofs replayed; all ten generated programs pass actual
frontend. Related map families occur across splits; no claim of
out-of-domain generalization. Substitution count excludes parsing,
certificate verification, linear algebra, codegen and runtime; not
wall-clock speed or improved solution quality. No automatic deployment.
Local ledger has bounded JSON with explicit version, validates identity
and input shape, treats historical records as untrusted hints. CLI
optionally learns from ledger, still replays fresh certificates and
uses compiler check before exclusive .skell creation; no overwrite,
fallback on frontend rejection. Actual CLI success, duplicate and
unsupported refusal tested.

Run:
python tests/native/test_discovery.py ledger.json
python tools/discover_recurrence.py --compiler build-frontend/skell --output new.skell --evidence ledger.json --right '2*x+2*y' '3*y'

No production changes. Full new CI pending. Further: larger closure
spaces and nonpolynomial domains, automatically qualify generated
execution costs, stronger proof search metrics and independent
families, neural transfer, general GPU, self-hosting and direct native
machine-code generation remain open. Local complete evidence kit
contains both initial and strengthened C++ benchmarks and policy ledger.
