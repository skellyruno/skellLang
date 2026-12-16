# Phase XL — Direct machine code and fault-tolerant process compute

Baseline dba0d2b3fa030fa732825d69ae3d34059a297fea, CI 49707117820
10/10 passed. Linux compiler artifact 16957078650, binary SHA256
d5400efaedf670276451a831c8f8b6a9e55f16f181e2ae7d34a00d9e66730835.

## Independent backend
Opt-in tools/direct_x64.py: existing verified compiler front end emits
unoptimized typed IR; Python backend independently parses the restricted
straight-line u64 SSA subset and emits ELF64 ET_REL, SysV x86-64, using
caller-saved integer registers only, liveness-based reuse and no
assembler or LLVM machine-code generation. No executable stack or
relocations; external linker still required. Supports 1–6 u64 arguments
and add/sub/mul/return; unsupported calls, effects, division, non-u64
exports, malformed SSA and register pressure reject. No default backend
change, Windows/ARM codegen, general spills, control flow or JIT.

20 deterministic generated functions x 1024 full-range input cases =
20,480 exact comparisons against both independent Python modular
arithmetic and compiled LLVM; deterministic object bytes and eight
rejection fixtures. Representative (a+b)*c-a direct object has five
instructions including return. Pinned EPYC 9V74, Clang17 O3, 8192
inputs, 3 warmups/11 rounds, equivalent wrapping C++.
Run 1 ns/call: LLVM 2.108897, direct 2.397145, C++ 2.238606.
Run 2: LLVM 1.668117, direct 1.603886, C++ 1.669664.
Timing variability; no consistent speed advantage.

## Local process-isolated execution
skelllang/compute_pool.py provides a bounded 1–8 process pool, fixed
trusted native artifact and function, numerical rows only, length and
shape validation, persistent workers and stable output order. A failed
chunk is retried once on a replacement worker. Only pure deterministic
kernels are suitable. No remote code loading, socket listener or
untrusted-code sandbox. The application must supply the correct ABI
and immutable trusted library. Small bounded IPC frames; this prototype
is not hard real-time or a cross-host transport.

Actual compiled midpoint kernel: 1024 independent Python reference
inputs, two distinct child processes, exact parity before/after killing
and freezing workers; invalid shape, NaN, bool rejected, permanently
invalid native count traps twice and fails closed, subsequent valid
batch works. Initial startup deadline 0.5s failed on shared host; fixed
separate startup budget. 32768-case median of 7 measured rounds:
sequential 85.892349 ms, one worker 140.405868 ms, two workers
95.298895 ms. Two workers 1.47x vs one but sequential wins.
No physical two-node or network qualification; scaling on other
workloads and machines remains open. Existing Relay PSK transport
and admission not changed; no new security protocol claimed.

## Malformed-input audit
191 guaranteed-invalid source fixtures plus 256 seeded mutations:
253 rejected, 3 accepted consistently; one known valid control.
Check/compile agreement, no signalled crashes or hangs; rejection
produces no output; exclusive output preservation and both plaintext
check/compile reject .skellenc. Eight direct-backend rejection fixtures
above. This is bounded parser/backend evidence, not independent
production security/recovery audit or general fuzzing completeness.

## Reproduce
python tests/native/check_direct_x64.py /path/to/skell
python tests/native/check_compute_pool.py /path/to/skell pool.json
python tests/native/audit_malformed_source.py /path/to/skell audit.json
python tools/direct_x64.py --compiler /path/to/skell input.skell input.o

## Actual prior compiler improvement
Phase XXXVIII binary d3ac0542575b3e79216cb8dd2ed066528e60150793f03731b0ba81f33e06b504
vs Phase XXXIX verified binary above. Same pinned CPU and Clang17
flags as earlier midpoint benchmark, 257 inputs, 3 warmups and
11 randomized rounds, exact parity. At 1024 iterations:
run1 previous 3821.547422 ns, new 1839.595331, guarded C++ 2336.122082.
run2 previous 3395.603842, new 1829.309825, guarded C++ 1542.305934.
1.86–2.08x native improvement, no consistent matched C++ win.

Prior long-term ledger 27/64. Independent bounded backend and
malformed-source audit have new local evidence; final CI pending.
Local process parity/recovery is progress toward distributed gates,
not evidence of cross-host execution. No claimed 55% or release
authorization. Master directive recovered; actual Quick4 archive not
recovered. No neural/OS/heterogeneous gate promoted this pass.
