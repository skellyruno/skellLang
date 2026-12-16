# R16 — actual native Rune 2 assembly and semantic qualification
R15 parent 6a62ec4398c70f016c583edaf9adde5c9a3dbea1; CI 49793306008 succeeded.
Actual CI artifact 16998305542 skell-linux-x64, SHA256
d5400efaedf670276451a831c8f8b6a9e55f16f181e2ae7d34a00d9e66730835.
Linux AMD EPYC 9V74 pinned vCPU, Clang 17, -O3 -march=x86-64-v4 -ffp-contract=off.
Actual compiler emitted Rune 2 LLVM IR with x86 variants. 18 lengths x 10 functions
bitwise matched, plus finite fallback outside fast bound. Seven interleaved trials.
Median ns/sample at 64 / 8192 / 262144: fastest checked SkellLang .246389 /
.357112 / .492043; best raw assembly .118879 / .220888 / .282215;
best C-guarded assembly .647642 / .735987 / .868493. Raw assembly omits guard
and scalar fallback; guarded reference is comparable on tested finite inputs,
not proof of full invalid-input ABI parity or expert-optimal assembly.
Stateful C harness calls actual checked SkellLang scalar function vs inline
unchecked assembly recurrence; bitwise valid-domain parity, not full stateful SKL.
Calibration sizes 64/2048/131072 and other sizes used as holdouts; chosen native
symbol within 8% of measured best on four held-out sizes on this machine.
All kernels globally built for v4, not true isolated ISA dispatch or proof of
512-bit codegen. No shipping dispatcher or direct machine-code backend benchmark.
Mixed-target v3 build crashed Clang 17 on avx512f-only function features.
Diagnostic experiment: adding avx512vl,dq,bw,cd to emitted IR allowed v3 compile;
not applied to authoritative emitter or verified portable fix. Preserve failure.
24 newly seeded authored scalar C kernels lifted with existing R12 lifter then
recompiled through actual Rune 2 CLI: 6192 inputs bitwise matched both lifter and
original compiled C. No arbitrary binary, security challenge or blind isolation claim.
Reproduce: PYTHONPATH=. python benchmarks/benchmark_native_r16.py --compiler /absolute/path/skell --output native.json
PYTHONPATH=. python benchmarks/qualify_owned_roundtrip_r16.py --compiler /absolute/path/skell --output roundtrip.json
Full CI for R16 pending. No changes to shipping compiler or host ABI.
