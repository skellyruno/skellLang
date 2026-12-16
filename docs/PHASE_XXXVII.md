# Phase XXXVII | Overdrive

Base f77e360, PR 7. Experimental features remain behind their explicit
APIs. No plugin, encryption format or production optimizer migration.
Local MSVC release compiler SHA256
D5F7409CAC85350082C1AB57C64B37D5FFE1F3C99BA6995D21D8903CC124C247.
Quick4 offline source 858dc6e rechecked. Master directive unavailable.

## Evidence and replay

On Ryzen 5 3450U, VS 18.11 x64 /O2 /arch:AVX2 /fp:strict, llvmlite
0.50 LLVM 22 O3 host, Node 24.22.1. Use a VS developer terminal from
the repo with BEFORE and AFTER pointing to compiler executables. Timing
harnesses ran on logical CPU 6 except compiler process and device tests.
Generated native benchmarks used the combined build before the last
batch-only changes. Native LLVM unchanged. Raw rows in benchmarks/phase37.

    python -m benchmarks.strict_native "%BEFORE%" "%AFTER%" fresh
    python benchmarks/compiler_process.py "%BEFORE%" "%AFTER%"
    "%BEFORE%" compile examples/SkellyComputeMath.skell old.mjs
    "%AFTER%" compile examples/SkellyComputeMath.skell new.mjs
    node benchmarks/compare_tensor_cpu.mjs old.mjs new.mjs
    node benchmarks/check_chain.mjs new.mjs
    node tests/native/check_matrix_simd.mjs new.mjs
    python benchmarks/tensor_transfer.py new.mjs
    python benchmarks/check_awaken_schedule.py

Strict native integrates four ordered additions. Nonfinite input or
intermediate must reach the result via add/subtract/multiply, sign or
absolute value. Check once only with backward liveness through every
callee, or on exit of a terminal single-state pure update. No contraction
or reassociation. Eager dead values, division and masking stay checked.
Dependency changes replay the proof outside the body cache. Tests include
mutating a callee without editing its caller. Small fixed scratch buffers
avoid two locked bookkeeping operations even where LLVM already removed
calloc. Added stack cap 64 doubles per straight-line owner, no resizing.

run1/2.csv: 257 and 8192 inputs, seeded 37017, three warmups, eleven
randomized rounds, direct calls and bitwise comparisons including signed
zero. First_ref files used slower isfinite references and no loop.
Final C/C++ use equivalent exponent checks. Integration at 8192 inputs
4.03 to 2.321 and 3.45 to 2.005 ns, at parity with C/C++. Eight branches
to one. Scratch 14.65 to 2.31 and 14.92 to 2.37 ns, C ~2.01. Smooth loop
140 to 110 ns, C ~108. Fresh CLI compile medians including startup
RuneFlash 43.67 to 44.42 ms, NativeArithmetic 45.92 to 44.30 ms,
peak working sets ~6 MB. No startup win. No hardware counter claims.

matrix37final files: two runs of 11 randomized rounds after 3 warmups.
First six cases are old/new CPU module ns, remaining three old left/right,
new left/right, planned. Earlier matrix37 files predate SIMD. Compare
dense 384 cubed ~7–10x, both 1% sparse ~52x, against old JavaScript.
Exact nonnegative subset only for zero elision. Dense f64x2 computes
four vectors, preserves k order, at most 8 MiB reusable Wasm memory.
Pure JS fallback for unsupported widths/devices. chain37 files record
initial, duplicate validation removed, then final. Chain medians list
all binary trees then planner. BigInt checks independent. Cost optimality
covers multiply-add count within bounds, not wall time. The 1000x1,
1x1000,1000x1 case avoids a million-element intermediate, 323–346x
over old left, comparable to right. Planning can lose on small shapes.

Vega 8 Vulkan transfer rows in tensor_transfer_vega8*.json. Half the bytes,
two workgroup shapes. 768x16x768 7.20 to 6.05 and 6.82 to 6.27 ms.
384 cubed repeat regressed 9.62 to 9.91. BLAS faster. Excludes packing,
pipeline construction and validation. No NPU test.

Awaken fused single-forward scoring ~2.6–2.9x, bitwise parity. Adam
schedules generated from a four-rate search and challenged with fresh
seeds. 56 selection trainings, 398 parameters, 240 updates per trial,
two held-out synthetic families x four seeds. Fixed 3116/3200, cosine
3154, selected 3178. Median 83.87 vs fixed 73.88 ms, equal updates only.
Do not promote. Raw awaken_*.csv and Linux CI replay. Stage-two parser
uses Rune decisions for <=24 tokens, host stack and Pratt fallback.
Differential bootstrap tests and self-emission compare stage one and two.

## Long-term acceptance ledger

Provisional equal-area coverage. One point per passed test, four per area.
No historical percentage comparison. Recheck with the complete PR run.
First column lists earned gates. Last lists unearned gates.

|Area|Verified gates|Open gates|
|---|---|---|
|Language|frontend suite, modules, trap parity|standard library conformance|
|Native|standalone build, strict scalar parity, owned values|independent machine backend|
|Interop|foreign ABI, C/Rust/Python, Wasm parity|portable plugin ABI migration|
|Security|cipher regression, ML-KEM|independent recovery audit, malformed input audit|
|Verification|orbit replay, exact matrix reference, bounded arithmetic tests|independent general proof checker|
|Adaptive|execution predictor tests, device recovery|cross-host transfer, optimal mixed execution|
|Forge|original parser parity|live compilation, debugging, visual graph roundtrip|
|Discovery|polynomial synthesis, chain search|unseen algorithm win, cross-domain synthesis|
|Awaken|gradient tests, held-out schedule gain|equal-time superiority, continual learning|
|Performance|strict integration parity|whole suite parity, repeated 2x, 5x|
|Heterogeneous|physical GPU, SIMD differential|NPU parity, partitioned GPU/CPU graphs|
|Recursive|child selection replay|persistent failure learning, independent domain transfer, repeated generation wins|
|Self-host|scanner and bounded parser bootstrap|full semantics, native lowering, host-free rebuild|
|Invention|none|blind challenge, independent novelty review, proof, strongest baseline win|
|Distributed|none|two-node execution, recovery, parity, scaling|
|OS|none|boot, isolation, scheduling, storage recovery|

26/64 = 40.625% milestone coverage. Provisional engineering rubric, not
a measure of effort remaining. V1 score separately via tools/v1_readiness.py.
No release authorization. Next target sparse versus BLAS and pinned native
parity across the full frozen suite. Preserve the independent audit gate.
