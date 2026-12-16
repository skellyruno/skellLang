# R10 — Skelly Skeleton DSP specialist experiment
R9 parent dcbca2533dc23c2fd9810920a80311a3a8a639a4; R9 CI still running.
New module identifies only predeclared cubic feedforward plus bounded linear
feedback audio DSP structures. Five local unit tests passed; optional NumPy.
Fresh 60-case evaluator with independent SciPy holdout oracle, 12 each FIR,
IIR, cubic, recursive-cubic, tanh. No evaluator labels or coefficients passed
to the solvers. R9: 36/60, 231.480688 ms total process CPU; recursive specialist:
12/60, 149.772013 ms; local sequential fallback cascade: 48/60,
304.466267 ms. Zero incorrect accepted candidates in all three tracks.
Single-thread BLAS/OMP; fixed ordering; same process, no enforced isolation.
Not a hardware-normalized competition or independent SkellForge/Vision/Mind
run. No generalized nonlinear discovery claim. Case data and seed stay outside Git.
SkellCore joint contract prototype PR #58 at 74b3ae8c2b7ff7331daf5fc56badb1860e85d010.
A local actual SkellLang proposal passed the SkellCore reference/memory
roundtrip; independently evaluated FIR holdout max error 1.11e-16.
Core wider CI failed; job log retrieval 404. Keep draft and preserve R9 CI.
