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

LLVMCache is an explicit bounded one-generation in-memory cache for verified checked-function SSA bodies. Exact source, types, local symbols, optimization and linkage form the key. Fresh module parsing and reachability still run. Proofs are recomputed on a module miss; nothing is written to disk. Reuse across edits is tested against cold output. No persistent cache, incremental linker or CLI build daemon yet.

`skell compile input.skell input.ll --x86-variants` emits portable uniform kernels and explicit AVX2/AVX-512F variants for eligible functions. The host helper cpu_dispatch.h detects CPU and OS support before selecting a function pointer; AVX-512 preference is explicit because wider instructions are not universally faster. Target is x86 only for this flag; compile/link with a baseline target to preserve portability. This is host dispatch, not automatic arbitrary program multiversioning. Test on Linux with -march=x86-64 and exact numeric parity, including forced portable selection. Windows dispatch remains unverified unless separately exercised.

`skell web examples/SkellyCompute.skell out --wasm examples/SkellyComputeMath.skell` builds a site and an actual Rune 2 WASM module. `calculate STATE FUNCTION LABEL` binds a declared state to a verified exported unary numeric function; initial load and state changes update the result, traps and load failures display an error. Only pages that need WASM permit same-origin fetch and wasm-unsafe-eval in CSP. No arbitrary JS or eval. Static pages remain script-free. Density adds a compact layout option. Serve over HTTP(S), not file://. Automated Node tests use real WASM execution and a DOM test double; real browser and design inspection outstanding. WebGPU, server-side runtime, full language collections, self-hosting and PGO not implemented here.


## Typed locals and incremental builds

Rune 2 accepts `skell let upper as truth = code >= 65 and code <= 90`.
Annotations must match the inferred number or truth type. Both frontends
keep unannotated locals and reject implicit conversions. Rune 1 is unchanged.
`examples/RuneLexer.skell` implements byte predicates for the bootstrap
lexer. It expects integer bytes and does not yet tokenize a stream.

An explicit LLVMCache reuses the complete IR when ordered live body keys
and target mode match. The one-generation payload cap of 1 MiB includes
both body entries and module output. Larger modules fall back to body
reuse. Only incremental misses use caller-assisted lowering. This cache
is for sequential in-process builds of verified modules, never disk storage.

Compile benchmarks/incremental.cpp with native/compiler on the include
path, C++17, MSVC /O2 /fp:strict /EHsc. On a Ryzen 5 3450U Windows x64
against 12364f0, six runs per build in ABBA order (101 iterations per
mode per run) gave medians of run medians of 1237.25 vs 101.25 us for
unchanged warm IR and 1056 vs 1120.1 us without a cache. The uncached
result was slower and variable even after restoring uncached scheduling.
This measures 30 parsed recipes with four jobs and checks identical IR
against serial emission. It excludes parsing, linking, disk and startup.

Host code can call skell::runtime::map_unary(pool, out, in, kernel, grain)
with a generated unary skell_batch_NAME. Output must be distinct from
input. Small batches execute directly. This API is synchronous and unsuitable
for audio callbacks. Language-level collection syntax remains open.

Generated compute.js indexes outputs by state and recipe and calls WASM
once per distinct calculation on each affected update. Test the generated
SkellyCompute directory with tests/native/browser_compute.py DIR google-chrome.
Install the CI-only Playwright dependency for this check. Chrome waits for actual WASM results and exercises increment and reset. Node also covers duplicate outputs and failure paths.


Compile benchmarks/unary_map.cpp with native/runtime on the include path
and the same MSVC flags. Two Windows runs of the same C++ square callback
with a persistent four-way pool and 262144 doubles took 160.2 and 128 us
versus 274.6 and 210.2 us serial (60 alternating timed samples per mode,
upper median, outputs validated after each call). At 65536 both paths
ran serially and matched within timer resolution. This isolates dispatch
and callback work. It excludes pool creation and generated LLVM guards.
