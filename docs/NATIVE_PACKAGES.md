# Native packages, service recipes and browser batches

These examples use the standalone compiler. They do not change the Python
Rune grammar, plugin ABI or encrypted-source path.

## Check and inspect a local package

```
skell check examples/package/main.skell --package examples/package/package.skell
skell inspect examples/package/main.skell --package examples/package/package.skell
skell compile examples/package/main.skell debug.wasm --debug --package examples/package/package.skell
```

A package manifest begins with `skelly package 1`, lists ordered `module name`
entries for sibling name.skell files, optionally lists `require NAME ARG... -> RESULT`
contracts, and ends with `awaken`. Contract signatures use single spaces and
must match exported recipes exactly. Use simple lowercase module names with
digits after the first letter. Only regular files are accepted. The manifest
limit is 4096 bytes. The existing eight-module and combined 32 KiB source
limits still apply. No remote resolution, registry, scripts, version solving
or lockfile is involved. Use a trusted local directory.

A generic recipe with at least one T argument generates NAME_number and
NAME_truth. Both bodies must type-check. Specify T on inputs, results or
local annotations. Use explicit specialization names for calls and exports.
Both instances consume the normal budgets. See examples/package/select.skell.

```
skell let sample as record = {negative: x < 0, value: x}
skell return pick_number(sample.negative, -sample.value, sample.value)
```

Records own immutable eager numeric and truth fields in the existing local
slots. There are no references to escape a recipe. Nested records, dynamically
sized Rune values and a general borrow checker remain open.

Inspect emits JSON with declared signatures, source units (root 0, dependencies
1 through 8), one-based declaration lines, public visibility, local slots,
static expanded cost and direct calls before optimization. Cost is a compiler
budget, not a profile. Debug builds disable WASM optimization and add the
standard name section with unit/line labels, parameter and local names.
Keep these builds private. Normal builds omit the section. A stepping
debugger and source maps are future work.

## Run a local service

```
skell web examples/package/site.skell demo --wasm examples/package/main.skell --package examples/package/package.skell
node demo/server.mjs
```

Open the printed loopback URL. Node 22 or newer runs the server. A
`remote count magnitude "Magnitude"` statement connects a bound state
to an exported unary numeric recipe. The server instantiates service.wasm
and serves only the named browser assets. Requests to POST /api/magnitude
use application/json with a Content-Length and an array of objects like
`[{"label":"Reading","value":-2}]`. The response keeps each label and
replaces its value with the result. Requests own their records, and results
are newly allocated. No records persist. The host accepts at most 256 rows,
128 UTF-16 units per well-formed label and 65536 request bytes. JSON number
serialization does not preserve negative zero. Invalid values and traps
reject the whole batch. The browser cancels stale calculations.

This is a local development service. It has no authentication, database or
TLS. Do not expose it publicly or host the output directory as static files.
Server modules are private only when served through the generated allowlist.

## Run an adaptive browser batch

```
skell compile examples/SkellyComputeMath.skell math.mjs
```

Import mapNumbers from math.mjs in an ES module. Await
`mapNumbers("square", new Float64Array([2, 3]))` for an object containing
backend and values. All exports must be unary number recipes. Calls snapshot
up to 1048576 doubles before awaiting. Invalid numbers trap through WASM.
Use trusted ordinary typed arrays without concurrent shared-memory writers.

The compiler proves unsigned integer bounds for each intermediate of
simple additions and multiplications with integer literals. Eligible inputs
are integers 0 through 65535 excluding negative zero. Automatic mode tries
WebGPU for eligible batches of at least 65536 values. The first dispatch per
recipe and power-of-two size bucket checks every output against WASM and
compares one dispatch including transfer and readback with one CPU run.
Device and pipeline initialization are excluded. The decision lasts for the
module lifetime. Small, unsupported or unavailable GPU paths use WASM.
Explicit third arguments "cpu" and "gpu" force one backend for testing.
Forced GPU rejects unsupported input. No universal speedup is implied.

## Bootstrap qualification

The Linux CI stage compiles examples/RuneLexer.skell to LLVM and links
its scan recipe into the native compiler with SKELL_BOOTSTRAP_SCANNER.
That compiler recompiles the scanner and linked collection example for
byte comparison. Only the expression scanner state transitions are written
in Rune. Cursor movement, parsing, typing, lowering and the driver still
require the native host.

### Guarded SIMD and GPU recovery

Owned batch modules now include a portable scalar module and, when eligible,
a SIMD128 variant for straight-line unary binary64 arithmetic. Each pair
checks both input magnitudes against 2^128 before evaluating the proven
finite expression. If the proof fails at runtime the untouched remainder
runs through the checked scalar path. No fast-math, reassociation, precision
narrowing or public memory aliasing. SIMD compile rejection selects portable
WASM. The same public mapNumbers interface is retained. This increases
payload size; small-batch and cold-load costs must be measured separately.
GPU device loss invalidates the device, cached pipelines and timing decisions;
failed pipeline promises can be retried. Automatic mode uses a one-second
retry cooldown after device loss; forced mode can retry immediately.
Mock lifecycle tests exercise recovery but are not physical GPU validation.
