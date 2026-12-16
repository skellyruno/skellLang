# Phase XXXIV — periodic residual specialization

Baseline aa8ae374d4a777eba69753476ef20a30d538a5b9: nine CI jobs
completed successfully (49672432140). Local compilation used recovered
Phase XXXII Linux compiler artifact 16928862014 (SHA256
56b214431959ff193c2818f43c2e0e026799d4eb779170ba9ebd7c90d0ce66bc).
Compiler source not changed; no production migration.

## Proof and execution

Let T be substitution by a polynomial map over Z/(2^32), x a coordinate,
a its direct coefficient, and h=(T-aI)x. Search periods p=1,2,4,8.
If T^p h=h and (a-1)h=0 as formal polynomials, induction proves
T^n x=a^n x+sum_{j=0}^{n-1} T^j h. The latter sum reduces to full
periods plus a bounded prefix. Independent verifier expands the two
polynomial identities in its separate variable-string representation.
Generate scalar binary powering or precomputed constant factors in
four-bit groups, skipping groups above the highest set bit and factors
equal to one. Exact low-word integer semantics; no floating point
reassociation. Degree/term, source and statement caps remain. The
frontend can still reject an oversized emitted candidate. CLI remains
opt-in; no claim of arbitrary mathematical discovery.

Local Linux, Python, actual Skell LLVM and Wasm compiler, Clang17 and
Node22: 10 map instances including period 1/2/4/8 and base 0/1/-1/2.
Each backend 8,704 sequential, 17,408 full-range matrix oracle,
17,408 composition and 2,720 Wasm output words = 46,240;
240 invalid Wasm inputs per backend. Altered certificates and four
unsupported maps rejected. Prior linear and adic both backends
regression passes 108,800+65,280 exact output checks; exhaustive
small-ring solver and full-width tests rerun. No independent security
audit, neural-training or GPU qualification added in this pass.

## Performance

AMD EPYC 9V74, one logical CPU (taskset CPU0), Clang17 O3 -march=native
-ffp-contract=off, 257 deterministic inputs, 3 warmups and 9 rotated
rounds, direct calls, per-case equality and checksum parity.
Count=1024 for x'=3*x+2^31*y*y, y'=y+1.
Initial strengthened benchmark ns/call: loop 968.279669, prior left
38.915856, prior right 45.023833, scalar periodic 12.392510,
precomputed 6.459144, checked C++ binary 11.617704, matched C++
precomputed 5.660019.
Repeat: 923.475195 / 57.155642 / 31.629864 / 12.699416 /
6.483949 / 11.598735 / 5.704767. 142.42x loop, 4.88x prior
right on repeat. At max u32 count precomputed 15.542011 ns,
matched C++ 8.848796 ns. Same algorithm C++ remains faster.
Shared environment timings show large variability (see raw evidence);
do not extrapolate to all programs, short counts, or hardware.
Compilation excluded. No release/default performance gate.

## Discovery policy

Five methods with v3 ledger; v1/v2 retained. Disjoint map instances
23 development,13 validation,17 held out. Related families, not
unseen-domain generalization. Learned split 95 substitutions vs100
best fixed on validation, strict <95% gate not met; do not promote.
Fixed learned-from-training order held-out 128 substitutions vs124
oracle fixed and209 appended fallback, 15/17 admitted. Not wall time.
Original v1 and v2 policy regressions unchanged (86 vs110,100 vs106).
Explicit periodic and v3 CLI checked with actual compiler.
No neural/crypto or production default change; Quick4 unavailable.

Reproduce from repository root with recovered compiler:
python tests/native/qualify_periodic.py /path/to/skell
python tests/native/qualify_periodic.py /path/to/skell --table
python tests/native/test_genesis_discovery.py
PYTHONPATH=. python benchmarks/bench_periodic.py /path/to/skell
New full CI pending.
