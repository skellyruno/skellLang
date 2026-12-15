# Challenge-driven development

## Bounded simulation and training • 2026-12-14

[flow.skell](../examples/collections/flow.skell) implements a unit oscillator
using [velocity Verlet](https://bpb-us-e1.wpmucdn.com/sites.ucsc.edu/dist/7/1905/files/2025/03/leapfrog.pdf#page=4)
and a two-row [explicit heat stencil](https://solidification.mechanical.illinois.edu/Book/pdf/Chap6-7page.pdf#page=5).
The heat recipe accepts an interior pulse and diffusion ratio in [0, 0.5].
The training recipe computes both reverse derivatives at the same parameters
before updating them. For targets -1 and 3 at inputs -1 and 1, the fitted
line predicts 9 at 4. Tests compare the orbit to sine/cosine, every probe
to an independent heat recurrence and training to the closed-form prediction.

Local Windows Node 24.22.1, 2954-byte WASM module. Median of nine timed
rounds after three warmups, each with 256 varying starts × 4096 steps,
gave 7.20 ns/step checked WASM and 6.77 ns/step unchecked JS with matching
checksum. This machine showed a checking and execution cost. No general
speedup established. The Linux CI harness in tests/native/flow.cpp also
compares against strict C++ with contraction disabled.

Working identity (not a new required syntax or a promise of performance):
Skeleton = portable program structure; Awaken = specialization/execution;
X-Ray = inspectable proofs, ownership, resources and optimization decisions.
Bones = scientific computing and mathematical foundations; Nerve = scheduling and interoperability.
These are working architectural identities, not separate language products.

## Qualification rules
Use representative external problems, preserve official problem definitions
when claiming official scores, compare identical inputs/precision/algorithm
and independently validate the output. Report compile time, warm/cold
runtime, peak memory, thread count, compiler options and hardware when
available. Keep negative results. Never replace a correctness gate with a
speed target. No claim of language-wide superiority from microbenchmarks.

| Problem | Source | Current scope |
| --- | --- | --- |
| Rosenbrock nonlinear optimization | https://docs.scipy.org/doc/scipy/tutorial/optimize.html | Actual compiled polynomial and reverse gradients; Python inverse-BFGS driver, native and WASM gradient tests. |
| Sparse conjugate gradient | https://www.nas.nasa.gov/software/npb.html | Original manufactured 64x64 Poisson problem, not official NPB CG class. Native host CSR/PCG, independent residual. |
| Midpoint quadrature | Standard integral of 4/(1+x^2) on [0,1] | Full SkellLang fold, native/WASM. |
| N-body | https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/nbodyinprocess.html | Outstanding: mutable vector state, long iteration, physical integration. |
| Spectral norm | https://benchmarksgame-team.pages.debian.net/benchmarksgame/ | Outstanding: matrix-free operator and reductions with captures. |
| Graph traversal | GAP-style graph workloads | Outstanding: dynamic integer arrays, queues, general loops. |
| Compiler self-hosting | Existing Rune scanner/bootstrap | Partial: scanner and binding powers, full parser/backend outstanding. |

Next: source-visible heap tensor/CSR algorithms, reusable solver scratch,
SIMD/parallel sparse matvec, independent SciPy/BLAS/C++/Rust references,
official benchmark inputs and general source loops/recursion with resource
accounting. No third-party benchmark source copied.

## Scale-up round

- Screened Poisson: 1024×1024 (1,048,576 unknowns), positive diagonal shift for a known SPD system, nontrivial manufactured solution, no stored matrix, independent residual and solution error. This is a distinct, better-conditioned problem than unshifted Poisson or official NAS CG. Native host only. Five solver vectors = 40 MiB payload, excluding caller buffers and allocator overhead.
- Scalar model training: full SkellLang loss, reverse derivative, gradient update and captured fold loop; optimized/unoptimized LLVM and WASM comparisons against independent arithmetic. One trainable parameter, not a full neural network.
- General vector state, source heap tensor operations, general graphs, N-body, database and server remain next application-level gates.

## Heap tensor and security challenge round

- Native heap tensor: 1024×1024 mutable binary64 values with rank-aware access, shape-preserving moves/borrows and checked slice scan. Independent recurrence and invalid-axis tests.
- SkellCipher defensive qualification: complete single-bit mutation/truncation campaign against a synthetic envelope, public AES-GCM known-answer check, oversized-body preflight before key resolution. See SECURITY_CHALLENGES.md.

## Exact integer phase

First-class u64 recipes, locals, comparisons, mutable state and modular arithmetic use LLVM i64 and WASM i64, not binary64. Explicit pack64(hi,lo) checks 32-bit numerical halves; lo32/hi32 return exact number halves. Native private u128 recipes use i128 with wrapping add/sub/mul and bitwise operations; pack128/hi64/lo64 provide exact 64-bit interop, u128 exports and WASM deliberately rejected. Unsigned division and remainder trap on zero; u128 division is not implemented. Scalar foreign functions now support number/u64 mixed ABI, trusted static linking only. No new floating-point optimizations applied to these functions. ExactMath adds bounded public BigUInt modular reduction/multiplication and uint32 exponentiation up to 4608 decimal digits, plus exhaustive GF(256) field tests. No side-channel guarantees or full symbolic algebra.

## Exact symbolic challenge

The compiler now uses shared bounded BigUInt coefficients to normalize u64/u128 polynomials modulo their bit width, cancel terms, factor common variables and prove additive recurrences independent of state. See docs/SYMBOLIC.md and examples/collections/symbolic*.skell. The benchmark compares 4096 calls with 4096 source iterations against the closed form on the same WASM engine; no speed claim before measured qualification. Native-only u128; strict trap and floating-point semantics preserved.
