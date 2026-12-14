# Challenge-driven development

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
