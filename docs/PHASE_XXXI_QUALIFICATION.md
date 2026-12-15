# Phase XXXI — NEM VA RU: exact structural discovery

Baseline 5a328b01c299b5717a6c5478fb2766ea797f7753 passed all nine
CI jobs (49637421354). Exact-head Linux compiler artifact 16925687730,
ZIP SHA256 1192c0164e4688b1ce673b035aeef8f5cab6864edb6ca0c66c52409ece2807b4.
No production defaults changed.

## Exact finite-difference closure

Discover bounded polynomial maps over Z/(2^32), not arbitrary real
functions. For simultaneous polynomial state map F, define the
substitution operator T p = p o F and D = T - I. If D^(d+1) x_i=0
as a formal polynomial over this ring, then for every nonnegative n,
T^n x_i = sum_{k=0}^d binomial(n,k) D^k x_i. Closure is established
by exact sparse polynomial substitution and coefficient cancellation,
not fitting finite sampled values. This is a known finite-difference
identity applied by automatic synthesis, not a claim of novel mathematics.
The parser accepts bounded integer literals, 1..3 state variables,
addition/subtraction/multiplication and unary minus. Bounds: order 6,
degree 8, 64 polynomial terms, 64 AST nodes, 512 input characters,
32 emitted recipes and 32 KiB source. Resource-limit, unsupported and
nonclosing maps reject; frontend may impose further expression limits.
No nonlinear arbitrary-function or floating point transformation.

The generated binomial coefficient uses unsigned 64-bit multiplication
and division by the power of two in k!, followed by multiplication by
the inverse of its odd part modulo 2^32. k<=6 implies power at most 16;
64-bit wrapping loses no low 32 bits after the division. Counts smaller
than k return zero. Both number/word-builtin and typed-u64 candidates
are emitted as Rune 2. Typed candidate admits u32 inputs at entry,
uses integer arithmetic internally, projects low 32 bits on output.
This preserves exact ring values, not arbitrary overflow semantics.

Local actual compiler + Clang 17 + Node 22: six maps, including coupled
three-state z'=z+y*y with x'=x+3,y'=y+2*x, fifth-degree y increment,
and a modular-only closure x'=x+2^31*x. Both emitters independently
pass 12,288 sequential reference output words, 24,576 full-u32 count
output words (independently evaluated direct-state finite differences
and Python arbitrary-precision binomial coefficients), 24,576
composition output words, 4,608 Wasm output words: 66,048 per emitter.
Each rejects 90 invalid Wasm input cases, six unsupported maps.
Counts 0..2^32-1, random full-width state. Totals include multiple
checks of the same generated families, not independent datasets.
Previous affine test rerun: 45,000 native comparisons, 2,440 Wasm,
four invalid counts. Prior synthetic Node/Python cipher test rerun
locally against recovered envelope functions, passes; full package
crypto and post-quantum suites already green at baseline.

## Measured alternatives and negative results

AMD EPYC 9V74, Linux x64, Clang17 -O3 -march=native -ffp-contract=off.
257 deterministic inputs per count, 3 warmups, 9 rotated measured rounds,
16 or 128 repetitions for coupled map (32/256 for simple map), exact
values and checksums against sequential C++. Report medians in ns/call,
compiler/setup excluded. Repeat pinned to logical CPU 0.
For count=4096:
simple x'=x+1,y'=y+x*x, first run: Skell sequential 4.636065,
word-generated 6.919382, typed-generated 4.649562, C++ checked loop
5.107369, C++ checked closed 4.116124. Repeat: 4.612962/6.901143/
4.655642/5.140321/4.085603. LLVM already optimizes the sequential loop;
no speedup over optimized Skell. Do not replace ordinary path.
Coupled nonlinear map: 12.285019/12.828064/7.964251/9.238327/7.031372.
Repeat: 12.414154/12.852383/7.971547/9.221060/7.024076.
Typed candidate is 1.54-1.56x faster than optimized Skell sequential
and 1.61x vs first generator at 4096, but about 13% slower than the
handwritten checked C++ closed form. Very short timings noisy; invalid
contract traps vs exception-based C++ rejection differ. No universal
speedup. Generated path covers full u32 counts vs current bounded
repeat limit 4096; no large-count performance extrapolation.

## Adaptive learning research

80 fresh independent Adam training trajectories (four public datasets,
five new seeds 211,223,239,251,263, four rates .0015/.003/.006/.012),
same 24/12 tanh network, 600 updates, batch32, train-only scaling,
stratified 60/20/20. Replay early resource allocation: rank by validation
loss at 150 updates, retain two candidates, then choose by validation
at 600. Full oracle trains all four. Actual experiment computes all
trajectories, so 1500 vs 2400 update budget is hypothetical deployed
saving, not a wall-time measurement. Same aggregate test classification
2597/2700 both, match selected full winner 15/20. Breast cancer 553/570,
digits 1723/1800, iris 143/150, wine 178/180 each. Mean test loss:
breast cancer .079007 both, digits .155299 both,
iris early .151120 vs full .120910, wine .048165 vs .054496.
No quality promotion: loss regression on Iris, small dataset/seed count,
no native training efficiency claim. Retain Adam and full search as
reference. Raw trials and reproducible script retained in local evidence
kit. No arbitrary self-improving AI or new physical discoveries claimed.

## Handoff

Add generator and two native/Wasm regression runs to Linux CI.
Full updated-head Windows/Linux CI pending. General tensor lowering,
machine-code generation, GPU partitioning, self-hosting, new discovery
policies and strong cross-domain neural transfer remain open.
Rust/Zig/Julia/C#/GPU comparison not rerun in this pass. Quick4 not
recovered; used exact CI artifact, no production modifications.
