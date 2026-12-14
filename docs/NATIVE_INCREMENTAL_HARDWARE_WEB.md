# Native incremental lowering, hardware variants and web computation

## Recipe reachability and website exports

The standalone Rune 2 compiler checks the whole file before optimizing. LLVM
and WASM start from revealed recipes and follow calls in returns and **all**
eager locals, including unused locals that can trap. A finite constant truth
condition selects the live arm of `when`, `and` or `or`. Unknown and trapping
conditions retain both paths. Calls must still target earlier declarations.
WASM renumbers calls and exports together, reserving index zero for the
finite check. `--no-opt` keeps every declaration.

The generated `site.wasm` exports only recipes named by `calculate` across
the site, once each in first-use order. A revealed helper can remain internal.
Use `skell compile math.skell math.wasm` separately for a public library with
the complete reveal list. Export filtering cannot protect secrets in client code.

Run `node tests/native/check_reachability.mjs PATH_TO_SKELL` for differential
execution and `node benchmarks/reachability.mjs BASELINE_SKELL NEW_SKELL`
with matching builds. On Windows x64, Ryzen 5 3450U, MSVC 19.51 /O2 /fp:strict,
Node 24.22.1, against 738ed7a, a checked square with 30 unused recipes shrank
from 765 to 74 bytes. With zero unused recipes both outputs were 74 bytes.
Fresh process compilation including startup and file I/O took 59.18 vs 60.62 ms
with 30 unused recipes and 59.34 vs 63.92 ms without them (11 alternating
measured pairs after one warmup). The 30-unused run took 28.92 vs 28.43 ms
for 1,048,576 checked calls from JS, versus 16.61 ms for checked JS
(median of 21 after three warmups, checksum verified). These are local
microbenchmarks with warm filesystem caches. Only the size reduction is
established. Next measure in-process analysis cost on application modules
and browser loading separately from JS call overhead.

LLVMCache is an explicit bounded one-generation in-memory cache for verified checked-function SSA bodies. Exact source, types, local symbols, optimization and linkage form the key. Fresh module parsing, reachability and numerical proofs still run; nothing is written to disk. Reuse across edits is tested against cold output. No persistent cache, incremental linker or CLI build daemon yet.

`skell compile input.skell input.ll --x86-variants` emits portable uniform kernels and explicit AVX2/AVX-512F variants for eligible functions. The host helper cpu_dispatch.h detects CPU and OS support before selecting a function pointer; AVX-512 preference is explicit because wider instructions are not universally faster. Target is x86 only for this flag; compile/link with a baseline target to preserve portability. This is host dispatch, not automatic arbitrary program multiversioning. Test on Linux with -march=x86-64 and exact numeric parity, including forced portable selection. Windows dispatch remains unverified unless separately exercised.

`skell web examples/SkellyCompute.skell out --wasm examples/SkellyComputeMath.skell` builds a site and an actual Rune 2 WASM module. `calculate STATE FUNCTION LABEL` binds a declared state to a verified exported unary numeric function; initial load and state changes update the result, traps and load failures display an error. Only pages that need WASM permit same-origin fetch and wasm-unsafe-eval in CSP. No arbitrary JS or eval. Static pages remain script-free. Density adds a compact layout option. Serve over HTTP(S), not file://. Automated Node tests use real WASM execution and a DOM test double; real browser and design inspection outstanding. WebGPU, server-side runtime, full language collections, self-hosting and PGO not implemented here.
