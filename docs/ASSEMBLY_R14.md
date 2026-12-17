# Assembly comparison R14
Run from full checkout: PYTHONPATH=. python benchmarks/benchmark_assembly.py --output assembly.json
Requires Linux x86-64 supporting x86-64-v3, Clang, and a trusted compiler checkout.
Default compiles Rune source through actual compiler. Optional --ir accepts trusted
local pre-generated/representative IR for explicitly labeled backend-only testing.
Local representative (hand-authored IR matching uniform-loop semantics) smoke:
AMD EPYC 9V74 virtual CPU, pinned one CPU, Clang 17, -O3 -march=x86-64-v3 -ffp-contract=off.
11 lengths passed bitwise parity across all three kernels. Nine interleaved timing trials per length.
Median ns/sample (representative IR, SSE2 asm, AVX2 asm):
64: 0.1423, 0.4122, 0.1276
8192: 0.2210, 0.4823, 0.2368
262144: 0.3283, 0.4944, 0.3227.
Measurements include indirect native call cost, not Python per iteration.
Not a full SkellLang speed result, not an exhaustive assembly optimization,
not a language-wide comparison. Full compiler checkout unavailable locally.
Both baselines implement ordered non-FMA binary64 on disjoint buffers.
AVX-512, stateful DSP, instruments, compile time, memory, and Windows outstanding.
