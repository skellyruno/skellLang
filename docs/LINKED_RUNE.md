# Linked Rune 2 programs

## Standard numeric recipes

    skell compile examples/Quantize.skell quantize.wasm --module stdlib/numeric.skell

The standalone compiler supports `abs(x)`, `root(x)`, `floor(x)` and
`ceil(x)`. Earlier user recipes named floor or ceil keep precedence.
The optional numeric module supplies `rune_min(x,y)`, `rune_max(x,y)`,
`rune_clamp(x,lo,hi)` and `rune_lerp(a,b,t)`. Min and max choose the
second operand on ties. Clamp traps on reversed bounds. Lerp evaluates
`a + (b - a) * t` in order and allows extrapolation. Checked operations
trap on nonfinite intermediate values.

Run these commands from the repository root with the standalone compiler.

```
skell check examples/collections/main.skell --module examples/collections/math.skell
skell compile examples/collections/main.skell mix.wasm --module examples/collections/math.skell
skell compile examples/collections/main.skell mix.ll --module examples/collections/math.skell
```

Append up to eight plaintext .skell dependencies, prerequisites first, after
all other options. This also works for build and for the math input of web
--wasm. Each file is a complete module. Each can call recipes revealed by
earlier files. The final artifact exposes only the root reveal list. Private
recipes remain callable within their defining module. All recipe names must
be unique across the link, including private names. There is no implicit
filesystem search. Missing, cyclic or forward references fail resolution.
The combined sources share 32 KiB and 32 recipes. The compiler still
checks every input even if optimization removes a recipe.

## Fixed collections

```
skell recipe mix with x as number yields number
skell let values as numbers = [x, combine(x, 3), x*x]
skell return values[1]+values[2]-values[0]
skell end
```

The native compiler gives each element a local slot. Initializers run once
in order before the name becomes visible, so an unused element can still
trap. Use canonical zero-based integer indices such as values[0]. Variables,
negative indices, leading zeros and out-of-range accesses are rejected.
A literal is nonempty, at most 512 characters and shares the existing
32-slot local budget. Elements are immutable numbers with recipe-local
lifetime. No heap, mutable references or array ABI are needed. These
extensions currently require the native driver. The Python frontend does
not yet accept collection declarations or link dependencies.

## Bootstrap scanner

Compile examples/RuneLexer.skell and call scan(mode, current, ahead)
with integer byte codes and -1 at EOF. Start with mode 0. Positive results
consume the current byte and supply the next mode. Zero ends a token
without consuming the current byte. Emit the span unless the last mode
was 6 (whitespace), reset to 0 and retry the byte. A negative result
rejects the stream. At EOF stop after finishing the last token. Keep
the 128-token limit in the host. See tests/native/bootstrap.cpp for
the driver and differential tests. The compiler still uses its native
lexer. The SkellLang scanner covers expression tokens, including indexed
identifiers, and leaves statement parsing and buffer management to the host.

## Runtime and web

Direct recursive dispatch on the executing pool now throws a logic error
before taking the submission mutex. Avoid cyclic waits between separate
pools. Generated websites skip redundant state writes and repeat calculations
when the source value changes. Tests cover repeated inputs, traps and reset.

## Local compiler benchmark

Against 13bebc5, benchmarks/incremental.cpp on Windows x64 Ryzen 5 3450U,
MSVC 19.51 /O2 /fp:strict, with 30 parsed recipes and four jobs, measured
1183.5 to 697.7 microseconds uncached and 100.8 to 99.55 microseconds
warm. Six runs per build in ABBA order, median of run medians, 101 emissions
per mode per run. Every output matched serial IR within its build. The
uncached path now generates proven bodies and bulk kernels in independent
worker slots after ordered range proofs. Treat warm timing as inconclusive.
These figures exclude parsing, process launch, linking and execution.

## Runtime-indexed immutable collections

`skell let chosen as number = lookup values at index+1` or
`skell return lookup values at index` accepts one checked numeric index
expression and an existing immutable numbers collection. Index is evaluated
once. Valid indices are integral and in range (negative zero equals zero).
Invalid indices trap, without truncation or unchecked memory access. The
existing eager initializers still run, even unused ones. Native LLVM uses
SSA selects and a checked validity branch; WASM uses a private scratch local
and structured branches. The syntax is a whole local/return expression;
assign to a local to compose or nest. This is runtime indexing of fixed-size
source collections, not variable-length source collections. Python grammar
remains unchanged. `OwnedNumbers` and `OwnedText` in native/runtime/owned_values.h
are bounded move-only host values with checked indexing, resizing, Unicode
scalar validation and staged numerical maps. They are host APIs, not Rune
heap types or a complete borrow checker. No realtime safety claim.

Bootstrap stage two now delegates operator binding powers to the compiled
SkellLang recipe as well as scanner state transitions. The Pratt recursion,
AST storage, type checker and compiler driver remain C++. Tests compare
precedence and existing scanner parity, plus optimized/unoptimized WASM and
LLVM collection lookup including traps and signed zero.

## Runtime-length collection values and text literals

`skell let active as numbers = take count from all` copies a previously declared fixed numerical collection into immutable local slots with a checked logical length from zero to capacity. `length active` returns the runtime length; `lookup active at index` requires an integral in-range index, and direct static indexing of runtime-length values is rejected. Inactive slots cannot be read through source syntax. This is bounded local storage, not variable heap allocation or mutable arrays. `skell let label as text = "SK\\u{1FA7B}"` stores immutable Unicode scalar values; `length label` counts scalars and `lookup label at index` returns a numeric code point. Canonical ASCII source with explicit Unicode escapes, no text ABI, concatenation or general dynamic source strings yet. Both use existing 32-slot budget. Incremental cache keys now include typed node topology rather than relying on synthetic expression text alone. GPU batching validates and packs in one loop and limits concurrent dispatches to two; automatic mode falls back to WASM under saturation, explicit GPU requests report capacity. No physical GPU performance claim.

## Compressed uniform collections and multi-stage execution

`skell let samples as numbers = repeat count of value` creates an immutable uniform collection with a checked runtime length up to 1,048,576 and one stored numeric value. The initializer is eager even for zero length. Indexing is checked and constant space; it is not a mutable heap array. LLVM count checks now use ordered comparisons and truncation rather than a comparison per possible count. Empty text lookup compiles and traps. Native OwnedText adds scalar indexing, slicing, byte-exact equality/search and joining (not grapheme segmentation or normalization). Owned WASM SIMD now proves and emits eager numeric locals and abs, retaining checked fallback for unproven expressions. GPU buffers are reused only for matching size and live device, with a maximum two idle pairs and two admitted GPU operations; successful readback is copied and unmapped before reuse. Loss invalidates cached resources. Auto GPU decisions include packing and require a 10% margin. New multi-stage benchmark compares checked JS, forced scalar WASM and SIMD WASM; no physical GPU or whole-application speed claim.

## Native scoped heap collections

`skell let data as numbers = allocate count` allocates zero-initialized native binary64 storage for a runtime integral count from 0 to 1,048,576. `skell put data at index = value` checks the index before evaluating and storing the numeric value; `lookup data at index` and `length data` read the live owner. Normal returns free all owned allocations in reverse order, including calls into earlier recipes. No pointer-valued source expressions, ownership transfers, escaping references or aliases. A zero-length owner allocates one inaccessible cell. Four owners per recipe and 32 total local/statement slots remain enforced; up to 32 MiB payload per invocation, not a process-wide heap budget. Allocation failure and invalid bounds trap (fatal, no recovery or unwind). Native LLVM uses 64-bit C allocation ABI and needs a compatible trusted Clang target; WASM/batch output rejects modules containing heap owners, even unreachable ones. Existing scalar and compressed collection semantics remain. This is first source-level heap storage, not a full allocator, borrow checker, general lifetime system, garbage collector or realtime-safe API. Tests include native executable creation, zero initialization, independent ownership, signed zero, invalid indices, repeated large allocations, Linux linker-wrapped allocation accounting, allocation failure injection and ASan qualification. Windows builds use existing Clang-object/MSVC-harness approach.

## Scoped heap ownership stage two

`skell resize data to count` allocates zeroed replacement storage, preserves the live prefix, releases the old block and updates the logical length. Shrink/regrow never exposes discarded data. `skell let moved as numbers = move data` transfers ownership within the same recipe without copying the payload. `skell release moved` explicitly frees it. Old names remain reserved, and subsequent lookup, length, mutation, resize, release or move is rejected after transfer/release. Normal returns release only live owners. Generated native modules use an atomic 64 MiB allocation budget shared by invocations/threads within that module, including transient replacement storage. It is NOT a process-wide budget across independently linked modules. Fatal traps are unchanged. Allocations and resizing are not audio-callback safe. Heap values remain nonescaping numerical owners; no borrow aliases, heap text, arbitrary records, WASM allocator or inter-recipe ownership ABI yet. Linux native executable linking now explicitly includes libm to resolve lowered truncation and other math operations; the Linux allocation-accounting harness links it too. Tests cover repeated grow/shrink, zero regrowth, move chains, release, invalid use after move/release, nested budget failure and leak accounting. AddressSanitizer qualification remains an explicit gate.

## Scoped shared borrows, heap Unicode text and preallocated pools

`skell let view as numbers = borrow data` creates a read-only alias to a live local heap owner, without allocating or copying. Multiple shared borrows may coexist. `skell endborrow view` ends a borrow; the name is retired. Mutation, resizing, moving and releasing the underlying owner are rejected until every shared borrow ends. A borrow cannot itself be borrowed, moved, released, written or resized. Remaining borrows end implicitly on recipe return; only true owners are freed. No cross-recipe borrowing, mutable borrows, inferred lifetimes, escaping references or control-flow joins yet. `skell let label as text = allocate count` creates a resizable heap-backed sequence of Unicode scalars (binary64 cells, initialized to U+0000, not UTF-8 bytes). `put` validates integral code points, excludes surrogate range and rejects values above U+10FFFF. Text moves/borrows require matching annotation; numeric aliases cannot bypass text checks. Lookup returns numeric code points; no concatenation or text ABI yet. The native runtime `RealtimeNumberPool` preallocates fixed numerical blocks on the control thread, supports bounded single-thread acquire/read/write/release, fails on exhaustion, clears recycled cells and rejects stale-generation or foreign handles. No locks or dynamic allocations in these operations; acquire performs O(block size) zeroing. Handles require the pool to remain alive. Not thread-safe and not a DAW qualification or integrated source-level pool. Tests count operator-new calls across 80,000 leases and check stale handles, nonfinite values, capacity and zeroing. Existing heap allocation qualification exercises Unicode ranges, shared borrow lifetime failures and implicit cleanup.

## Exclusive borrows and cross-language native acceleration

`skell let alias as numbers = borrowmut data` (or matching text annotation) creates one exclusive mutable borrow; existing shared/exclusive borrows block creation. Until endborrow, the owner cannot be read, written, moved, resized, released or borrowed again. The alias may read/write but cannot structurally change ownership or length. Text scalar checks remain active through mutable aliases. No cross-recipe or inferred lifetimes. Pool acquire accepts only empty handles; a foreign or stale nonempty handle must not be overwritten. Pool lifetime and single-thread rules remain.

Optimized native LLVM now emits `skell_try_NAME(int64_t count,double* out,const double* input)` for proven unary numeric exports. Status 0 succeeds, 1 rejects count/address/alignment/overlap, 2 rejects values outside the proven finite range (absolute value <= 2^128); no output written on rejection. Count 0 is a no-op. Valid readable/writable memory, correct lengths, immutable input and a compatible 64-bit native ABI remain caller contracts; raw pointers cannot prove actual allocation length. No allocation, locks or scalar trap fallback in this wrapper. It is deliberately a restricted nonfatal API, not a general FFI for arbitrary recipes. `skell bindings SOURCE.skell output.h|output.rs|output.py` emits matching checked unary C/C++ declarations, Rust extern declarations (unsafe), or Python ctypes functions over array('d') with independent output. Compile the same source to optimized .ll, link a native shared library, and use matching bindings. Linux CI builds and executes C, Rust and Python clients and compares a million-element Python reference with the native batch including output allocation. Windows DLL packaging, foreign-function imports into SkellLang, other languages, general structs/string ABI and DAW certification remain outstanding. Performance gains are workload-specific; no blanket acceleration of other languages.

## Multi-input numerical interoperability and allocation reuse

Checked native batch exports now accept one to eight independent binary64 input arrays for proven numerical recipes. Output must be disjoint from every input; input arrays may share storage. Count/address/domain checks run before any output writes. A separate private noalias-output loop permits optimization without falsely asserting noalias on rejected public calls. No general foreign-function imports or arbitrary pointer validation. Generated bindings use the same compiler proof directly rather than emitting and searching complete LLVM text. Python uses PyDLL to hold the GIL during validation and computation, accepts caller-provided output with out=, and optionally exposes per-function statistics() for native time, elapsed time, elements, calls and native rejection count. No Python-thread mutation during a call through ordinary Python, but foreign concurrent writers remain forbidden; holding the GIL can reduce Python thread concurrency. Allocation-free native loops do not imply allocation-free ctypes wrappers. Tests exercise C/Rust/Python multi-input parity, eight planes, shared inputs, late invalid data with unchanged output, output reuse and profiling. Python benchmark compares new output and reusable output to the same checked Python reference. No claim of general 1000x acceleration or all-language compilation superiority.

## Scientific computing foundation

`skell derive dx from energy by x` generates a numerical partial-derivative recipe from an earlier pure polynomial recipe. It accepts scalar number inputs/locals, literals, unary signs, add/subtract/multiply, and up to 15 original locals; expression, source, node and work budgets remain enforced. The generated tangent expressions are verified by the existing parser and lower to ordinary native LLVM and WASM, including eligibility for checked numerical batch bindings. Original primal values are evaluated, with checked finite arithmetic; unsupported calls, branching, division, collections and nonnumeric operations reject rather than silently approximating derivatives. No reverse-mode AD, arbitrary differentiation or symbolic simplification yet. The host-only `native/runtime/scientific.h` includes compensated dot, Welford population statistics, cache-tiled strict-order matrix multiplication, partial-pivot linear solves with conservative singularity rejection, prepared radix-2 complex FFT and bounded exact unsigned big-integer addition/multiplication (up to 4608 decimal digits). Inputs and workloads are bounded; FFT execution uses preallocated data, is nonthrowing and has no allocations; planning allocates. Big integers are not constant-time and unsuitable for secrets. The other APIs allocate and are control/application-thread operations. Matrix and FFT tests compare independent references, solver tests exercise row pivoting/singularity, exact integer tests verify 4000-digit products; CTest also benchmarks tiled versus simple strict-order matrix multiplication. Native/WASM partial derivatives are compared with analytical results. No general tensor engine, full scientific standard library, arbitrary-precision floating point or physical DAW qualification. Existing plugins unchanged.

## Fixed-shape tensors, reverse differentiation and parallel matrices

`skell let a as tensor = 2,3: [1,2,3,4,5,6]` defines an immutable row-major rank-2 tensor. Ranks 2–4 are supported within the existing 32-local budget (including shape metadata). `cell a at row,col` validates each axis independently before flattening; no cross-row out-of-range aliasing, direct flattened indexing or implicit broadcasting. These are small source-level tensors lowered to scalar slots, not general heap tensors or GPU tensor kernels. `skell reverse rx from energy by x` builds a bounded scalar tape, emits primal intermediates once, propagates adjoints backwards, and compiles a single partial derivative using existing checked native/WASM operations. Pure polynomial arithmetic only, at most 64 tape entries and 32 generated locals. Reverse accumulation order differs from forward AD; comparisons are analytical, not a claim of universally bit-identical derivatives. No vector gradient ABI or higher-level tensor AD. The host matrix runtime now accepts the existing WorkerPool and partitions disjoint output rows, preserving k order and strict floating-point semantics; small workloads avoid dispatch. Matrix allocation and pool dispatch are not audio-callback operations. Tests include three-way strict-order matrix reference/serial/parallel benchmarks, rectangular edge shapes, analytical reverse/forward derivative comparisons and tensor index traps. Invalid solver inputs are validated before copying, and BigUInt uses explicit copy semantics rather than exposing an empty moved-from representation. No production changes.

## Challenge workloads and bounded iteration

`fold STEP over COUNT from INITIAL` is a whole numerical local/return expression, calling an earlier (number accumulator, number index) -> number recipe in order for indices 0 through count-1. Count must be an integer in [0,1024]; operands are ordinary scalar expressions and the step's full expanded cost is charged at the maximum trip count. Both native LLVM and WASM emit actual loops; no unrolled source generation or unchecked iteration. Count is checked before evaluating initial value. Fold dependencies participate in reachability, private-module access checks and inspect. This is not general mutable control flow or unbounded looping. `examples/collections/challenges.skell` contains complete midpoint quadrature and Rosenbrock objective/compiled reverse gradients. The optimization driver is Python, not source-level SkellLang. `native/runtime/sparse.h` implements bounded symmetric CSR validation and Jacobi-preconditioned CG for SPD systems, with independent true residual check and explicit nonconvergence status. The host Poisson problem is inspired by sparse scientific workloads, not an official NAS CG score. Scientific allocation instrumentation moved to a separate translation unit to fix GCC's mismatched-new-delete build diagnostic without suppressing warnings. CTest prints challenge metrics. See docs/CHALLENGES.md for scope and references.

## Captured folds and million-variable scientific challenge

`fold STEP over COUNT from INITIAL with A,B,...` passes up to four invariant numerical captures to an earlier recipe (accumulator,index,captures). Count is checked first; initial and captures are evaluated once, even at zero trips. Existing count and expanded-work limits remain. Native and WASM implement the same sequence. `train` in challenges.skell performs full one-parameter model gradient descent using generated reverse gradients. The matrix-free screened Poisson host solver handles up to 1024×1024 unknowns with shift in [1,16], bounded iterations, independent returned-value residual and five binary64 vectors. This is not the unshifted large Poisson problem or NAS benchmark; no general million-row CSR support is claimed. Exact-head tests compare independently manufactured solutions and invalid/nonconverged cases.

## Native heap tensors and mutable slice scans

`skell let grid as tensor = allocate 1024,1024` creates a zeroed row-major heap tensor (constant rank 2–4 extents, at most 1,048,576 cells). `put grid at row,col = value` and `cell grid at row,col` independently check axes. Tensor move/borrow/borrowmut preserve shape and obey existing owner checks; numerical/text alias annotations cannot erase shape. Flat resize is rejected; release is supported. `skell scan data at START over COUNT using STEP from INITIAL with CAPTURES` changes a numerical owner or exclusive borrow in place, in increasing absolute index order. Step receives accumulator, previous cell, absolute index and up to four invariant numeric captures. Each step returns the next accumulator and replaces that cell. Start/count validated before mutation, count <=1024 and expanded work <=100000; initial/captures evaluated once. Scan accepts flat slices of tensors intentionally, and zero length has no writes. Native-only; no general mutable loop blocks, heap tensor ABI or WASM heap. Fatal arithmetic traps remain; scan is not transactional on a later failure and not real-time certified. Tests reuse the existing native heap/ASan harness. SkellCipher v1 format unchanged, ciphertext size preflight and synthetic tamper/KAT regressions added.
