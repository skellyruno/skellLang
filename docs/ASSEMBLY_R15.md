# R15 — AVX-512 assembly qualification
Parent R14 assembly benchmark 4b8a246f57e66c098c94995b37a9fff96ca81454.
New optional benchmark retains original AVX2 version for older hardware.
Local run: representative IR only, not full compiler. AMD EPYC 9V74 virtual CPU,
single pinned CPU, Clang 17, -O3 -march=x86-64-v4 -ffp-contract=off.
All 14 lengths bitwise matched ordered Python arithmetic. Nine interleaved trials.
Median ns/sample: representative LLVM, SSE2, AVX2, AVX-512:
64: 0.151192125, 0.617073625, 0.1535295, 0.161948625
8192: 0.2639245205238217, 0.6402561625496286, 0.3582197095527024, 0.39744505335073
262144: 0.5014692544937134, 0.6538249254226685, 0.5789656639099121, 0.33333098888397217.
Full compiler qualification, direct code generation, stateful DSP and instrument
benchmarks remain outstanding. No universal performance claim.
Run from full checkout: PYTHONPATH=. python benchmarks/benchmark_assembly_r15.py --output r15.json
