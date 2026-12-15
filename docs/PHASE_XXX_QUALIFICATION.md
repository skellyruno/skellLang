# Phase XXX — cross-language, security and adaptive research qualification

Baseline ab840080219337673ca527abc584ccb5a96bb467 passed all nine jobs in
49558109204. Linux/Windows 26 frontend CTests each, 33/32 native codex
tests, 12/11 repeated codex tests. The Python suites ran 178 tests each;
platform and optional provider skips are not passes. Dedicated ML-KEM
jobs ran two tests each successfully. Authenticated encryption, tamper,
rotation, key recovery, private diagnostics and Windows Credential
Manager cases passed where supported. Not a security audit.

## Native language baseline

Exact-head Linux executable from artifact 16886288719, ZIP SHA256
05e4a9a426eb17339cbe83f75feaac0746c6059b1fb486175619c08696515e17.
AMD EPYC 9V74, one pinned logical CPU, Clang 17 -O3 -ffp-contract=off
-fno-fast-math, Go 1.23.2, Java 21, Node 22.16.0, Python 3.13.5,
Ruby 3.3.8, PHP 8.4.24, Swift -O and Kotlin/JVM. Compare two binary64
kernels: ordered midpoint quadrature and fixed-rate scalar gradient
recurrence, counts 768..1024, varying offsets, initials and rates.
257 individual input cases per kernel/backend, 3 warmups, seven
in-process timed rounds, medians; startup/build excluded. All 13
configurations (10 external languages, checked C alternative,
Skell native and Skell Wasm) matched all individual values exactly.
See phase30_crosslang.csv. C checked checks each intermediate finite
value, but does not reproduce every exported Skell guard; ordinary
language loops do not have the same admission contract.
This is a narrow algorithm benchmark, not a whole-language ranking.
C/C++/Go/Java/Swift/Kotlin/JS were faster on these loop fixtures.
Rust, Zig, Julia, C#, and GPU languages were not available for this
local run; prior CI includes Rust and Wasm interop, not a fresh
matched benchmark for those languages.

Rejected optimization: an integer loop-induction lowering tested by
editing exact-head generated LLVM IR (not rebuilding the compiler).
9234 bitwise output comparisons, 24 invalid count trap checks passed.
Seven rotated process pairs: original integration/learning 0.6433/1.264315
ms vs candidate 0.839185/1.115121 ms. Integration regressed; no source
emitter or default change.

## Structural algorithm generation

benchmarks/affine_discovery.py safely parses a small arithmetic grammar
and extracts exact rational coefficients for affine-in-state
recurrences, rejecting unsupported/nonaffine expressions. It emits
actual Rune 2 code that computes repeated affine maps by composition
instead of evaluating every update. In exact real arithmetic the
composition (a,b) o (a,b) = (a*a,a*b+b). Binary64 reassociation changes
rounding: the generated candidate is explicitly approximate, not a
strict compiler rewrite. It uses bounded count <=1024, initial [-1,1],
and rounded coefficient stability guards; finite inadmissible maps
return -2, invalid u32 counts trap. No general certified FP error bound
or guarantee for all admitted arbitrary expressions. Do not use this
path in strict compilation, arbitrary nonlinear training or DSP
without independent workload qualification.

On the gradient recurrence state-rate*(1.5*(state*0.75-0.375)),
discovered a=1-9*rate/8, b=9*rate/16. Native compiler built original
fold and generated jump through LLVM/Clang. 41,000 differential cases
across every count 0..1024, 8 rates and 5 initial values; 4,000 additional
cases from two other generated affine families. Maximum original
sequential difference 5.551115123125783e-14; 70-digit Decimal oracle
sample maximum jump error 5.595524044110789e-14 vs sequential
1.1657341758564144e-15. Independent Wasm qualification 2440 values
and 4 invalid count traps. Nonaffine and unsupported grammar rejects.
Local C++ direct-call benchmark, strict Clang17, 16 x 257 calls per
round, 3 warmups, 9 paired trials:
22.016387 ms sequential vs .339291 ms jump (64.889x);
repeat 23.566801 vs .316557 ms (74.447x).
Different mathematical algorithm under explicit approximate contract;
not equivalent bitwise, not compiler-wide or neural-network speedup.
CI adds independent generation and native/Wasm replay; no performance
threshold on shared machines.

## Neural learning and self-improvement

Exact-head native CI: MLP 658 parameters, 800 Adam steps, loss
.704537524 -> .035641399; 1008/1024 held-out. 722-parameter causal
transformer 900 steps, 32/32 retrieval, loss .000273325; tensor-backed
35210-parameter transformer 240 steps, 32/32, loss .000114324.
Both native platforms pass; synthetic tasks, not general reasoning.
Six-generation lineage retains 594 vs initial 722 parameters,
promotions and failed candidates; bitwise resumed checkpoint tests pass.
Independent native transfer audit (generation-2 champion sb+b*, decay6,
rate index0) did not establish superiority; current meta-policy replay
fallback has no validated gain. Keep Adam and simple proposal baselines.

Local extended NumPy 2.3.5/scikit-learn 1.8.0 single-thread audit:
Iris/Wine/Breast Cancer Wisconsin/Digits, 5 seeds 17,43,97,127,191,
stratified 60/20/20 train/validation/test, training-only scaling,
24/12 tanh hidden widths, 600 updates, batch32. Match initial
weights/samples across candidates. Four Adam rates .0015/.003/.006/.012
versus three Adam rates .003/.006/.012 plus evolved .006. Both selectors
get four candidates; choose lowest validation loss, evaluate held-out
test, never select on test. 100 unique training runs shared across
selectors. Compiled actual evolved equation verified on 540 moment
grid cases before independent NumPy training. Schedule matched
awaken_training.h and evolve.cpp: expression (sigma+.1)*.1+1e-8,
a1=.05+.2*gate, a2=.001+.019*gate, rate .006. This is optimizer
transfer audit, not native training speed or new learned architecture.
Adam-only vs adaptive selections:
Iris 146/150 vs146/150, mean loss .104511/.100635;
Wine 175/180 vs175/180, .099139/.095544;
Breast cancer 547/570 vs549/570, .101285/.129807;
Digits 1714/1800 vs1703/1800, .181684/.172743.
Evolved selected 5/20, adaptive accuracy wins/ties/losses 2/15/3.
Total 2582/2700 vs2573/2700. No promotion; independent per-domain
quality gate fails. This is a small public-data research audit, not
clinical validation or proof no future learned optimizer can win.

## Cipher interoperability

New tests/test_cipher_crosslang.py independently exercises the existing
AES-256-GCM+HKDF-SHA256 envelope through Node crypto with ten synthetic
payload lengths (0..32768), both directions, fifty wrong-key/malformed
or tampered requests rejected by both implementations. Fresh ephemeral
test keys in memory and subprocess stdin; no secrets or ciphertext
retained. Locally used exact 6009-byte cipher.py envelope-function
prefix (FNV-1a 2238370940, matched baseline); full package test in CI.
Node/Python APIs may share OpenSSL ancestry; this checks interoperability,
not independent cryptographic proof. No crypto algorithm change.

## Remaining gates

No automatic affine optimization in strict production compiler; no
general algorithm synthesis, self-hosting, arbitrary neural-network
acceleration or universal language/crypto superiority claim. Full
updated-head CI pending. Master directive recovered; Quick4 not found,
direct checkout DNS unavailable; compiler obtained from verified
exact-head artifact. No production changes or main merge.
