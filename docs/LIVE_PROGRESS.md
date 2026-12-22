# Live Studio and sparse solver results

Baseline 1095fd1 on Windows x64. The Phase XXXVII ledger starts at
26/64. Three local Forge checks, recursive replay and physical CPU/GPU
partitioning bring provisional coverage to 31/64 (48.4375%). The remaining
target is 17 gates. The tested numeric library subset does not close the
broader standard library conformance gate. No credit for plugin integration,
full-suite speed or external audits.

## Forge

From the repository root run
`python -m skelllang.live examples/SkellWarmth.skell`.
The optional Tk preview works on plaintext in memory. Copy the text to
retain edits. It never writes the file or runs a plugin.

* Live compilation — edit a statement. The graph refreshes after complete
  Studio validation. Invalid input clears the graph and reports the error.
* Visual graph round trip — select an effect to see its source, bound
  parameter and knobs. Move it earlier or later, then undo. The gain
  remains fixed. Tests verify source restoration, comments, mixed line
  endings, bindings and the existing Studio formatter round trip.
* Offline debugging — select an effect and toggle Breakpoint. Continue
  runs a 64-sample impulse up to and including the selected effect. Step
  advances one effect and Restart resets the filter state. Edits invalidate
  the running trace. The inspector uses the generated graph's saturation
  and low-pass equations at fixed parameter values, with mono binary64
  samples after gain. It cannot attach to JUCE or inspect host automation.

Run `python -m unittest discover -v -s tests -p "test_live*.py"`.
All five passed locally including the withdrawn Tk window. A skipped GUI
test on headless systems does not verify the interface.

Export the original skelllang/v0_1.py from 1095fd1 to a temporary .py file
and pass its path to `python benchmarks/live_compile.py`. Two runs of
12 rotating batches of 80 alternating SkellWarmth edits measured median
microseconds per compile. Each variant checks both outputs against baseline.

|Run|Original|Current one-off|Live session|
|---|---:|---:|---:|
|1|1580.45|1206.39|306.62|
|2|2663.31|2093.42|474.21|

An earlier sequential run showed a slower one-off build. Host load varied
substantially. These timings exclude UI rendering and disk access.

## Sparse solver

Compile benchmarks/csr_solve.cpp against each runtime with MSVC
`/O2 /W4 /WX /fp:strict /std:c++17 /EHsc`. Run old, new, new, old.
Medians in milliseconds over 14 solves per variant follow.

|Half bandwidth|Original|Current|
|---|---:|---:|
|1|11.504|11.196|
|16|111.339|111.406|
|64|179.083|163.750|

Iterations, reported residual and sampled solution agreed. The linear
symmetry check uses n+1 additional indices. The final residual check
costs another matrix product and catches underflow after rescaling.
The challenge smoke test passed both grid sizes and new rejection tests.

## Recursive failure learning

Build native/compiler/evolve.cpp with the same strict options and run
`evolve.exe --failure-replay`. Four controlled evaluation failures were
serialized and parsed through the existing archive format. Each previously
tied candidate dropped below the unseen alternative. Next-generation
mutations matched before and after replay. This qualifies the existing
history penalty locally. The test uses synthetic failures and an in-memory
archive. It does not establish an accuracy improvement. Ranking now scores
each expression once instead of scanning history twice per sort comparison.

## Numeric library

Run `python tests/native/check_numeric_library.py` from a developer shell
with Node and a C++17 compiler. On Windows, the generated C++ and JS runtimes
each passed 3,264 binary64 or trap comparisons against a Python reference.
All eight functions exported in codex_expr.LIBRARY were tested. The suite
also rejects wrong arity and nonnumeric arguments in every position.
This covers the Codex numeric namespace. Broader language standard library
conformance remains open.

The standalone Rune compiler now supports floor and ceil directly, with
previously declared recipes taking priority. Link stdlib/numeric.skell
for rune_min, rune_max, rune_clamp and rune_lerp. Existing abs and root
complete the same eight-operation contract. From a Windows x64 developer
shell with Node and llvmlite, run
`python tests/native/check_rune_library.py PATH_TO_SKELL --windows-traps`.
Raw and optimized builds each passed 3272 Wasm comparisons, 2569 native
finite results and 703 native traps. These additions target the standalone
compiler. The separate Python Rune frontend has not been extended.

## Strict native execution

Windows x64, MSVC /O2 /fp:strict, llvmlite 0.50, affinity mask 64.
Use `python -m benchmarks.strict_native BEFORE AFTER fresh` then run
`fresh/bench.exe` seven more times with the same affinity. The reference
compiler SHA-256 matches the Phase XXXVII handoff. See
[raw samples](../benchmarks/live_evidence/strict.csv) and
[assembly counts](../benchmarks/live_evidence/metrics.json).

Medians in ns/call across nine runs with 11 shuffled rounds per run.
The harness checks every result bitwise before timing. Timing varied
substantially even on unchanged kernels. Only scratch and smooth changed
their instruction counts.

|Kernel|Inputs|Before|Current|C|C++|
|---|---:|---:|---:|---:|---:|
|distance|257|5.379|4.556|5.447|5.655|
|distance|8192|5.432|4.778|5.847|5.995|
|filtertap|257|5.432|4.657|5.884|5.756|
|filtertap|8192|5.374|4.660|5.988|5.788|
|integrate|257|4.915|4.920|5.905|5.879|
|integrate|8192|4.814|4.756|5.658|5.573|
|scratch|257|7.733|4.358|5.566|5.734|
|scratch|8192|8.064|4.305|5.569|5.421|
|smooth|257|337.597|328.295|315.070|335.074|
|smooth|8192|283.690|277.888|265.573|272.664|

The scratch proof walks constant-index loads and stores backward and
requires every eager arithmetic result and argument to reach the return
through nonfinite-propagating operations. Bounded loop counts use a signed
conversion after checking range and integrality. Scratch went from 18 to
6 instructions and smooth from 36 to 31. Both raw and optimized modes
passed 4096 vectors and 12 traps in `tests/native/check_strict_native.py`.
The range/alias/gradient suite passed. Smooth still trails C.

## Repository verification

The complete Python suite ran on the installed Python 3.15.2 with the
workspace dependency packages: 188 tests, 180 passed, 7 skipped. The sole
initial error was the Windows Credential Manager test running in the
sandbox. It passed when run outside the sandbox. The original qaenv points
to a Python 3.12 interpreter that is no longer installed. The official
Windows and Linux CI matrix has not run on this working copy.

The strict standalone compiler build was MSVC /W4 /WX and completed
successfully. Numeric Rune, sparse matrix, exact-chain, GPU recovery,
matrix SIMD, range and Forge parity checks passed locally. Physical GPU
timing is a local developer benchmark and is not required by CI.

## Partitioned graphs on physical hardware

Build the compiler with MSVC /O2 /fp:strict /std:c++17 /EHsc and run
`skell compile examples/SkellyComputeMath.skell compute.mjs`.
Run `node benchmarks/mixed_chain.mjs compute.mjs path/to/webgpu/index.js`
using Node 24 and the optional webgpu 0.6.2 test package. The benchmark
rejects fallback adapters. Three D3D12 runs on AMD hardware compared every
output against CPU and recorded the device used by each step.
The separate Vulkan check with `python tests/native/check_shader.py compute.mjs`
passed on Vega 8, including partial workgroups. Dawn previously rejected
the barrier loop. A uniform workgroup load now broadcasts the inner dimension.

|Dimensions|Order|CPU ms|GPU ms|Mixed ms|
|---|---|---:|---:|---:|
|128,1024,256,128|GPU then CPU|141.33|30.45|32.08|
|256,64,64,1024|CPU then GPU|27.45|14.62|12.26|
|128,1024,256,128|GPU then CPU|213.69|33.01|33.26|
|256,64,64,1024|CPU then GPU|45.60|19.03|25.60|
|128,1024,256,128|GPU then CPU|171.54|30.99|33.18|
|256,64,64,1024|CPU then GPU|31.11|15.25|12.65|

Use `multiplyExactChain(inputs,dimensions,"mixed",rates)` for explicit
planning. Rates are six integer costs in [0,10000000], three each for CPU
then GPU. Each triple specifies fixed overhead, cost per multiply-add and
cost per cell transferred, including inputs and outputs. Each step returns
to host memory. The search caps each interval at 256 nondominated plans
and rejects more than 65536 combinations. Explicit device requests can
fail if unavailable. Use the default auto mode for fallback.

The planner matched exhaustive enumeration on 12 small tests in
`tests/native/check_gpu_recovery.mjs`. The rates here were chosen to
exercise both directions. GPU-only was sometimes faster, so the broader
adaptive optimal-execution gate remains open.

## Repeated weights and signed sparse products

Generate the same compute module with the Phase XXXVII compiler and the
current compiler. Run `node benchmarks/prepared_weights.mjs old.mjs new.mjs`
and repeat with `--signed`. Each row uses fresh left inputs, shuffled order,
three warmups and 11 measured repetitions. Compare the complete output
to the old runtime on every call. Raw measurements are in
[live_evidence](../benchmarks/live_evidence/).

Use `const run = prepareTensorRight(weights,k,n)` followed by
`await run(input,m,"cpu")`. The returned function retains its own copy of
the weights and reuses the sparse column index. Prepare again to change
weights. All timings below are milliseconds. Setup is separate.

|1% dense workload|Old|New one-off|Prepared call|Setup|
|---|---:|---:|---:|---:|
|Unsigned 8×512×512, run 1|7.965|8.500|1.149|25.47|
|Unsigned 8×512×512, run 2|11.377|10.898|1.124|18.93|
|Signed 64×512×512, run 1|50.48|12.60|5.27|40.05|
|Signed 64×512×512, run 2|66.24|13.20|5.83|83.47|

Unsigned measurements preceded the signed extension. For dense signed
64×128×128, one-off times regressed from 1.57 to 1.85 ms and 1.38 to
1.53 ms. The benefit depends on sparsity and reuse. No universal speedup.
