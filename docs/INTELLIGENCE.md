# Bones intelligence and quantum computation

## Phase XIX

The Phase XVIII Linux failure occurred in GCC 15 intrinsic wrappers when the AVX2 function target also disabled FMA. Target AVX2 alone inside runtime dispatch. Strict builds still disable contraction and fast math. The Linux job checks disassembly for fused instructions and runs Clang ASan and UBSan on the scheduler. All eligible kernels evaluate a cancellation case at widths 1 through 65 where contraction changes zero to a nonzero result. MSVC exercises the portable kernels.

### Discovery and replay

The enumerator produced 3,804 distinct behaviors from 15,664 combinations through seven nodes. Independent typed tree evaluation checked 95,100 cases. On six held-out targets both fixed and disagreement sampling solved six under the same 16-query cap per target, using 67 and 35 queries respectively. Reusing the six verified functions yielded 36 distinct candidate behaviors. Two counterexamples guided selection of `law4(law1(x,y),y)` for `((x+2)(y+1))²+y² mod 5`, absent from the original grammar results. Verification used all 25 unique input pairs including discovery probes. This establishes equality only on the finite grid. The exporter emits Rune source after verification. Independent JavaScript and C++ checks use closed forms.

Evolution now compares 12 combinations of neural weight, exploration and failure penalty on recorded proposals with matching budget and architecture. Earlier folds select a candidate. The final two folds (one with only two folds available) must show no loss and mean gain above 0.001, also required in development. No runner-up retuning. Seven local generations retained the default with zero observed gain in generations six and seven. Generation seven scored 32/32 retrieval and 3/32 arithmetic. Replay cannot score actions missing from the archive. Earlier transfer evidence favoring Adam remains in force.

### Windows measurements

Ryzen 5 3450U, MSVC 19.51 Release, strict floating point. One integrated CTest run. Timings vary with host load. These compare local implementations only.

| Validated 28×29×35 branching forward path | Median µs | p95 µs |
| --- | ---: | ---: |
| Allocating dot | 131.662 | 189.194 |
| Allocating selected (dot) | 127.950 | 278.400 |
| Prepared dot | 65.294 | 153.156 |
| Prepared selected (dot) | 65.688 | 144.819 |

One warmup per mode, then 31 rotating batches of 16 calls with changed inputs per batch. Preparation and calibration excluded. Prepared borrows inputs, reuses 15,680 bytes of numeric workspace by last use, validates each node and copies the final result after success. Use one instance per concurrent execution. This host API can throw. The graph retains the 64-node and 128-per-dimension bounds. Six unseen shapes gave five fastest-kernel matches but a mean time ratio of 1.028746 to dot. Another run matched two and measured 1.036041. Calibration stays optional.

Tensor Adam, batch eight, 35,210 parameters, two warmups and nine alternating measurements. Serial median/max 18.1002/20.9590 ms and four persistent workers 9.0610/15.4270 ms. Separate run measured 20.9316 vs 11.4117 ms median. Per-example graphs stage up to 32 MiB of gradients plus graph storage. Ordered reduction preserves serial rounding. The masked two-block replay checks gradients, parameters, moments and checkpoint continuation across 1, 3 and 4 workers for 24 steps. The existing 240-step serial task retained 32/32. No network transport or GPU involved.

### Reproduce

Run from the repository root. On Windows use the Release subdirectory for executables. Use the Linux native workflow for Clang linking and sanitizer commands.

```sh
cmake -S native/compiler -B build-frontend -DCMAKE_BUILD_TYPE=Release
cmake --build build-frontend --config Release
ctest --test-dir build-frontend -C Release -V --no-tests=error
build-frontend/SkellSynthesisSmoke --emit-rune > build-frontend/qualified-laws.skell
build-frontend/skell compile build-frontend/qualified-laws.skell build-frontend/qualified-laws.wasm
node tests/native/check_discovered.mjs build-frontend/qualified-laws.wasm
build-frontend/SkellEvolve build-frontend/gen1.txt
for i in 2 3 4 5 6 7; do build-frontend/SkellEvolve build-frontend/gen$((i-1)).txt build-frontend/gen$i.txt; done
```

Goal: a general computational platform with a verifiable classical/quantum
intermediate representation, AI model training, automated algorithm discovery
and eventually qualified heterogeneous hardware execution.

## Implemented host baseline

native/runtime/neural.h: configurable 2..16 layer dimensions (up to 1024
each, <=1048576 trainable parameters), dense tanh hidden activations,
stable log-sum-exp categorical cross entropy, analytic reverse backprop,
mini-batch Adam, bounded work and reusable scratch. Reject invalid inputs
before updating weights; stage Adam updates before commit. The CPU
binary64 reference is not mixed precision, distributed training, generic
autograd or a transformer. Model parameters can be copied and restored;
restoring resets Adam state. No private data or external ML dependency.

native/runtime/quantum.h: little-endian pure-state circuit simulator,
<=20 qubits, bounded gate count/work, H/X/Z/S/T/Rx/Ry/Rz/CX/CZ/CP/SWAP,
adjacent inverse cancellation under ideal unitary semantics, OpenQASM 3
gate export, expectation Z. A classical state vector uses exponential
memory (16 bytes per amplitude), no actual quantum device, noise model,
measurement scheduling, pulse control, error correction or hardware
routing. Floating-point simulation is approximate; canceled gates are
not promised bitwise identical.

Qualification: NativeScientificIntelligence. Independent central
finite-difference gradient check, nonlinear classification using offset
held-out grid, rejection without weight change, Bell and 20-qubit GHZ,
inverse circuit on every four-qubit basis state, cancellation, QASM
text check and one-qubit parameter-shift variational optimization.
Do not claim training quality beyond the tested synthetic model.
The source-level examples/collections/solvers.skell still demonstrate
small training programs; these generalized libraries are C++ host code.

## Research direction

1. Typed source tensor graph and reverse-mode tensor AD with checked
   shape/stride and ownership; stable softmax, attention, normalization,
   embeddings and transformer training; compare against PyTorch.
2. CPU SIMD/GPU mixed precision with numerical qualification; memory
   planning, activation checkpointing and distributed training.
3. Train the optimizer cost model using independently validated public
   workloads, compiler/hardware fingerprints, held-out benchmark cases;
   reject rules that lack semantic proof. No automatic production edits.
4. Quantum circuit IR in Skeleton; lowering to OpenQASM 3, verification
   against independent simulator, hardware-specific routing, measurement
   and classical feedback; actual provider/hardware qualification only
   when access is available. Hybrid classical/quantum optimization.
5. No claim of AGI or quantum speedup from simulation. Evaluate models
   and algorithms on objective held-out workloads and publish limitations.

References: https://docs.pytorch.org/docs/stable/generated/torch.optim.Adam.html
and https://openqasm.com/versions/3.0/index.html .

## Phase X: trainable decoder transformer

native/runtime/transformer.h implements a bounded CPU reference decoder block with embeddings, two or more heads, causal attention, RMSNorm, residual tanh MLP, masked next-token loss and scalar reverse-mode AD. All parameters train with Adam; in-memory checkpoint retains moments and step. Tests cover 36 finite differences across trainable groups, future-token masking, held-out token-pair retrieval, exact checkpoint continuation and invalid-input rejection. Linux links examples/collections/adam.skell through the actual compiler and executes it on every parameter update. The generated checkpoint contains synthetic model data only. The trainer remains C++ with one compiled SkellLang kernel; full tensor graph lowering, stacked layers, tokenizer, disk resume loader, mixed precision, GPU, distributed training and large-model qualification are outstanding.

## Tensor-level differentiation

TensorGraph is a bounded native CPU matrix graph with one reverse-mode node per tensor operation. Supports linear (transposed weights), add, bias, tanh, gather, RMS normalization, fused causal multihead attention and masked categorical loss. Reverse rules accumulate alias gradients; backward visits only ancestors and resets gradients between runs. Optional tensor backend in TinyTransformer shares parameter layout, initialization, checkpoint and optimizer with the scalar reference. Larger bounded shapes: vocabulary <=256, context <=64, width <=128, hidden <=256. Limits are admission limits, not all combinations guaranteed to fit graph work/storage caps. NativeScientificTensorGraph checks independent finite differences, scalar trajectory parity, wider model training and same-process timing. Still C++ host graph, not a full source tensor language, stacked decoder, GPU backend or distributed runtime.


## Phase XII: evolutionary graph research

The tensor decoder now accepts 1..4 attention/MLP blocks. Extra block
parameters append after the original head, leaving old single-block
layout and default scalar behavior intact. Each block participates in
tensor reverse differentiation. Dot and packed linear execution orders
preserve increasing inner-index accumulation; strict-build bitwise
parity and alternating timing tests qualify the schedules. No automatic
hardware switch is installed.

    build-frontend/SkellEvolve generation1.txt
    build-frontend/SkellEvolve generation1.txt generation2.txt

Each run mutates width, heads, hidden width or block count, trains up to
five bounded candidates for identical step budgets on a common synthetic
task and ranks held-out accuracy/loss/parameter count. Independent
qualification retrains the incumbent and selected candidate with a
different seed and split. Only a non-regressing accuracy, bounded loss
and meaningful quality/size improvement may promote a candidate. If
the candidate fails, retain the incumbent; do not search the qualification
set for another winner. WorkerPool runs independent candidates with
deterministic data and seeds. The versioned, exclusive-output lineage
stores 32 generations of architecture and qualification evidence;
no persistent model weights or source rewrite. Fresh synthetic splits
can overlap prior generations, so this is not a generalization claim
beyond this task family. Training time and structural size do not
establish accelerator latency. CI runs two successive generations,
preserves the first record, and publishes public synthetic evidence.

## Phase XIII: mathematical training-rule evolution

The genome includes the optimizer equation and a discrete learning rate in
addition to architecture. Four equations share the existing Adam moment
accumulator: original Adam, bias-corrected momentum, damped Adam and a
blended variance denominator. This is bounded mathematical search, not
unrestricted algorithm synthesis or evolution of moment recurrences. Each
generation reserves candidates for rule/rate mutations and a joint topology
mutation. The baseline equation and rate are unchanged. Two fresh splits
and initializations must independently avoid regression; at least one must
show a material gain. Qualification is synthetic and splits may overlap
across trials/generations. Equal steps do not imply equal compute cost.
V2 lineage records the rule, rate and both accepted/incumbent scores; V1
architecture-only history migrates as original Adam/default rate with one
trial. Weights are not persisted here. No production rule is automatically
installed. Linux CI compiles the candidate recipes through Awaken and
resumes a native-reference lineage using the compiled update callbacks;
strict grid checks compare them to a long-double oracle and C++ equations.
The floating-point Awaken path does not imply symbolic equivalence proofs
for arbitrary real-valued optimizer equations. Independent workloads,
learned rule construction, full optimizer state evolution, hardware
qualification and compiler self-hosting remain open.

## Phase XIV: bounded recursive mathematical discovery

Awaken synthesizes positive-denominator postfix expression trees over the
corrected second-moment square root, four positive constants, addition and
multiplication. Programs are capped at 15 tokens and validated before use;
fixed-stack evaluation and forward differentiation share the grammar. The
update remains a bias-corrected first moment divided by a synthesized
positive denominator. Search also mutates four convex EMA coefficient
pairs and retains the historical exact Adam update path. This is restricted
expression synthesis, not arbitrary program invention or unrestricted
optimizer recurrence evolution.

Selection uses an approximate parameter-update work budget (capped at 2x
steps); it is not equal FLOPs or wall-clock time. Qualification includes
held-out token retrieval and modular arithmetic, with separate seeds and
splits; neither is a real-world dataset. V3 lineage stores all selection
candidates, scores, steps, domain failures, the selected candidate and
qualification result (full scores if both trials complete). V1/V2 history
remains readable and migrates without inventing missing evidence. The
archive is bounded and exclusively created, not an authenticated record.
Linux CI exports a generated candidate as .skell, compiles it through
Awaken and checks native callback parity on a numerical grid and 20 model
updates. Candidate search itself uses the validated fixed-stack evaluator.
No production promotion, hardware learning, distributed runtime or
persistent model weights are introduced here.

## Phase XV: evidence-directed discovery and checkpoint continuation

Phase XIV failed Linux archive round-trip when a legitimate candidate loss
exceeded an arbitrary 1000 limit, and Windows rejected a shadowed variable.
V4 removes that inconsistent bound while still rejecting negative/nonfinite
scores and fixes the warning at its source. V1-V3 history is readable.
New expression operators are sqrt(1+x) and 1/(1+x); positive-domain forward
AD and source export support both. Four additional time-varying convex EMA
recurrences derive their coefficients from the generated expression and
step; existing fixed recurrences remain unchanged. This is a bounded family
of synthesized schedules, not unrestricted recurrence programs.
Candidate proposal order incorporates historical relative loss/accuracy,
domain failures and rejected qualification, plus deterministic exploration.
Fresh evaluation and qualification remain mandatory. This is an evidence-
weighted heuristic, not a trained meta-optimizer or proof of generalization.
Champion checkpoint commands train the archived champion on a separate
fixed synthetic retrieval stream; serialize weights, moments, products and
step with exact genome and generation identity. Resume reconstructs the
minibatch stream from step count. CI compares 60+60 versus uninterrupted 120
steps byte-for-byte. Checkpoints are bounded, exclusively created and not
authenticated. This is a separate training stream, not a saved qualification
winner. Hardware cost learning, real datasets, arbitrary tensor lowering,
distributed and quantum execution remain outstanding.

## Phase XVI: independent transfer and learned proposal qualification

Phase XV passed all nine CI jobs, generated native callback parity, and
60+60 checkpoint continuation. Generation two promoted a synthesized
update (sb+b*, decay 6), but arithmetic remained only 3/32 correct.
Phase XVI adds an opt-in transfer audit of the archived optimizer (not
weights/topology) on two independently generated dense-classifier task
families, three matched seeds, 600 updates, and three Adam rates. Records
include all 24 outcomes, parameter counts, losses, accuracy, failures and
training elapsed time. Identical model/data budgets do not imply identical
FLOPs. No transfer outcome automatically promotes a candidate.

A deterministic six-hidden-unit reward predictor uses features of earlier
generations and is admitted only if its latest-generation holdout MSE
beats a constant by a margin. The predictor only nudges proposal ordering;
archive heuristic, exploration and independent training qualification remain.
This is neural-guided ranking, not an evolved meta-search algorithm.

A separate hypothesis test induces cyclic translations from two observations
and checks composed unseen inputs/depths against an iterative oracle. The
translation hypothesis is explicitly supplied; this is not open-ended
mathematical reasoning. A small shape-checked host tensor DAG lowers to
existing TensorGraph operations and measures parity-qualified dot/packed
execution on four widths. This is a host IR prototype, not source tensor
compilation, GPU generation or a learned hardware policy. CI also compares
1000+1000 resumed champion updates against 2000 uninterrupted updates.
No production changes or universal acceleration claim.

## Phase XVII: structural law search and native graph specialization

Phase XVI completed 9/9 CI, 13,632 unseen composition cases, generated
optimizer parity, 24 transfer trials and 2000-step checkpoint parity.
Transfer artifact 16849282358 (SHA256 1dad4213836373611a51cef92da5e3fd8b2b98d166dde438bff40b9c20a98c2a):
champion 2335/2400, mean loss .071720; Adam rate .012 2345/2400,
mean loss .068059. Retain Adam as the stronger aggregate reference.
New structural search fits the simplest consistent modular constant,
affine or quadratic law from sparse observations; ambiguous or unsupported
laws are rejected. Affine composition uses repeated squaring; quadratic
composition uses bounded iteration. This is restricted hypothesis search.
A static graph generator specializes A*B+A for 2,3,4 square widths and two
arithmetic-equivalent schedules, emits actual Rune 2 source, and CI compiles
and checks against an independent native oracle with alternating timing.
Input matrices are generated from scalar arguments, not general tensors.
Meta-policy replays candidate ranking weights on chronological archive
prefixes, then requires improvement on the latest generation; all actual
candidate promotion gates remain unchanged. Replay only observes previously
evaluated proposals, not counterfactual search outcomes. Six generations
in Linux CI exercise the history gate; no policy improvement is guaranteed.
No real-data transfer, automatic GPU code, distributed execution, quantum
scheduling or self-hosting claim. Production remains unchanged.

Local validation exposed nested cell expression syntax and statement budget
limits in the initial generator. The corrected generator computes one
shape-specialized output cell per call, with checked tensor A access and
implicit affine B. Loop and unrolled arithmetic preserve increasing-k
order. Using the Phase XVI Linux compiler artifact, equivalent generated
source compiled to LLVM and a native shared object; 870 output comparisons
passed against an independent Python oracle with exact schedule parity on
binary-fraction inputs. Full updated-source CI remains required.

### Independent real-data audit (NumPy)

The optional `benchmarks/awaken_real_transfer.py` experiment uses the
bundled scikit-learn 1.8.0 Iris and Wine datasets (UCI measurements), no
network download, fixed 70/30 stratified splits, train-only scaling, matched
initialization/minibatches, 24/12 tanh hidden units, 600 steps of batch 32.
Run `OPENBLAS_NUM_THREADS=1 python benchmarks/awaken_real_transfer.py new.csv`.
All 24 local outcomes are retained in `benchmarks/awaken_real_transfer_phase17.csv`.
The champion recurrence is independently reimplemented in NumPy, not the
native C++ runtime. Iris: champion 129/135 loss .190573, best accuracy
Adam .012 131/135 loss .170295, best loss Adam .003 .107918. Wine:
champion 159/162 loss .082368, Adam .012 158/162 loss .098251, Adam .003
loss .078061. Repeated splits overlap and the small sample is insufficient
for statistical claims. No optimizer promotion; no native speed claim.

## Phase XVIII: finite-domain synthesis and measured CPU scheduling

Phase XVII exact-head CI 49477292850 passed 9/9. 81 modular laws,
4050 unseen input/depth checks, 870 compiled graph comparisons, six
evolution generations. Actual neural history and meta-policy gates
fell back; no evidence of learned ranking improvement. Keep Adam as
transfer reference.

New standalone synthesis_smoke.cpp enumerates all distinct behavior
signatures obtainable in its bounded two-variable modular-5 grammar
(constants 0,1,2; add, subtract, multiply, max; at most seven AST nodes).
It uses semantic deduplication, a fixed query budget, and a separate
exhaustive finite-domain qualification oracle. A disagreement-driven
query policy is selected against fixed-order querying on six training
tasks and tested on six different manually specified target laws.
Local strict GCC C++17: 3804 unique behaviors, 15664 combinations.
Training fixed 5/6 with 76 queries, adaptive 6/6 with 38; heldout both
6/6, fixed 67 vs adaptive 35 queries. Corrupted, ambiguous and
out-of-grammar cases rejected. Query counts exclude the independent
25-point qualification sweep and do not equate to computational speed.
This is bounded program synthesis and policy selection, not unrestricted
mathematics or an evolved algorithm generator.

New tensor_schedule_smoke.cpp tests arbitrary rectangular inputs and
a typed host DAG (input/product/add/ReLU), rejects bad shapes, output
alias and nonfinite data, and compares scalar dot/row schedules with
runtime-guarded GCC/Clang x86-64 AVX2, preserving increasing-k accumulation.
MSVC uses portable kernels in this harness. Calibration measures six
shapes and predicts schedule using nearest shape in log dimension space.
Six disjoint heldout shapes, five rotated timing trials, matching numerical
results on non-dyadic seeded inputs; local selected AVX2 6/6 fastest,
mean normalized kernel time .340131 vs dot 1.0 (timings hardware-specific,
exclude validation/allocation). Not integrated into compiler/runtime
defaults, not automated instruction generation, no GPU benchmark.
Direct export of a borrowed-tensor Rune 2 recipe was rejected by current
compiler (unknown or duplicate export); preserve ABI restrictions.
General source-level DAG lowering and bootstrap remain outstanding.
Both harnesses are registered in strict Windows/Linux CTest. No
production changes, optimizer promotion, distributed or quantum claims.

## Phase XXIII: fused elementwise execution from typed discoveries

Phase XXII exact head 41982c0 passed all nine CI jobs (49493125040),
including 20,620 typed discovery values and derivatives, native compiler
parity and 20 frontend CTests. Preserve its restricted GPU path and
platform-specific transformer choices.

TensorRecipe::fused() converts the already validated typed steps to an
immutable bounded ElementwiseProgram. It evaluates independent flat
buffers with cell-local ordered forward and reverse scratch instead of
materializing a full tensor and gradient at each operation. Reverse mode
returns derivatives of sum(output), retains ordered alias accumulation,
checks all intermediate domains (including unused forward nodes), and
keeps the existing graph cell-budget admission. Outputs remain staged
until evaluation succeeds. The existing eager graph and GPU code paths
remain unchanged, except signed-zero-sensitive literal deduplication.
The fused API is opt-in and does not support broadcasting, graph input-ID
aliasing, arbitrary control flow, general tensor products or GPU training.

Local strict GCC and Clang ASan/UBSan tested the standalone core with
32,769 non-dyadic polynomial outputs/gradients, forward parity, identity,
invalid shape/dependency, overflow and unused-node rejection. The integrated
Rune test compares parsed discoveries against eager AD across five lengths
and adds alternating full forward+reverse timings, shared expression and
identity checks. Exact updated-head CI required before integration claims.
For 32,769 cells and six total nodes (two inputs and four operations), eager
graph reserves 393,230 doubles including sum root (3,145,840 bytes).
Fused execution retains result and two gradient buffers (786,456 bytes)
plus 1,152 bytes of scalar scratch and small metadata, excluding caller
inputs and allocator overhead. This is an analytical storage comparison,
not measured peak RSS or a speedup claim. No compiler default changes,
production migration or optimizer promotion.

## Phase XXIV: ordered SIMD fusion and immutable binding lowering

Phase XXIII Windows native CI passed 20/20 frontend tests and 33,863
integrated fused value/gradient cases (run 49541943298); its scalar fused
12-call median was 42.1185 ms versus eager 31.4873 ms. Preserve the
memory improvement but do not select scalar fusion automatically.
Phase XXIV adds explicit ElementwiseProgram::evaluate_simd with SSE2
on x64, portable scalar fallback elsewhere, independent lanes,
ordered gradient accumulation and scalar ordered reduction. It checks
each intermediate, masks invalid lanes, handles odd lengths without
out-of-bounds loads and preserves signed zero. It is an interpreter over
typed steps, not a general native machine-code generator.
Local strict GCC 14.2 -O3 and Clang 17 -O2 ASan/UBSan passed 1,000
random programs / 33,220 cells, independent materialized reference
and scalar bitwise value/gradient parity, unused overflow, nonfinite
inputs and signed zero. On AMD EPYC 9V74, GCC paired median of seven
full forward+reverse allocation-inclusive trials, microseconds/call:
15 cells 0.619381 / 0.461586; 256 9.94239 / 7.0587; 4097
161.099 / 116.52; 32769 1450.67 / 1088.79 (scalar / SSE2).
1.33–1.41x faster than scalar fusion on this one polynomial.
No claim of speedup over eager graph. SIMD scratch 2304 bytes,
scalar scratch 1152 bytes, excluding output/gradient buffers.
Registered randomized harness in strict CTest; integrated Rune test
now compares SIMD with eager graph and benchmarks both. Typed recipe
lowering additionally admits immutable numeric bindings within the
same 64-instruction budget, preserves checks on unused bindings and
rejects mutable/control-flow constructs. This is bounded elementwise
DAG fusion, not arbitrary tensor graph fusion. Parser integration
requires exact-head CI. No automatic dispatch, GPU or production changes.

## Phase XXV: adaptive preparation of typed elementwise programs

Phase XXIV exact head f05632c passed all nine jobs in 49543054486.
AdaptiveElementwiseProgram constructs scalar, available SSE2 and
prepared materialized schedules for an entire bounded elementwise DAG.
The prepared path owns reusable intermediate/gradient buffers, retains
all numeric-domain checks, ordered alias updates and staged outputs.
Qualification compares outputs and gradients bitwise against scalar on
two supplied calibration input sets. Five rotated rounds, bounded to
32 calls/strategy/set/round. A candidate must improve on both medians
by over 5%; rank by worst relative time. If none qualifies, use scalar.
Exclude candidates above estimated execution payload budget; release
prepared storage if not selected. Plan is fixed-length, single-caller,
explicitly prepared, never times on execute. Inputs, metadata, allocator
overhead and temporary calibration peak are outside the payload estimate.
No audio-thread safety claim: outputs allocate. CPU-only, no implicit GPU
dispatch or arbitrary control-flow/tensor-product support. Existing
packed_shader remains separate and unchanged. TensorRecipe::adaptive
connects this opt-in path to typed immutable recipe bindings.

Local GCC 14.2 strict O3 and Clang 17 O2 ASan/UBSan on AMD EPYC 9V74:
24 plans (3 programs, 4 sizes, forward/reverse), 609516 independent
held-out cells, bitwise output/gradient parity, memory exclusion,
invalid shape/nonfinite input, failed calibration and recovery.
Separate seed 123 timed in 5 paired rounds of 8 calls, allocation included.
Final GCC run, 32769 cells, scalar/adaptive median microseconds:
program 0 forward 304.464/162.153 (SIMD), reverse 1213.237/411.517
(prepared); program 1 forward 218.733/102.492, reverse 1264.235/385.766
(prepared); program 2 forward 183.317/93.501, reverse 1381.751/358.476
(prepared). Setup 6.174–48.643 ms; amortization required. Earlier run
selected prepared on all six, timings variable. Sanitizer runs selected
SIMD; instrumentation not a production performance comparison.
No superiority claim over existing eager tensor graph/optimized BLAS.
New CTest and typed parser integration need exact-head qualification.

## Phase XXVI: reuse-aware optimization and reverse-safe arena liveness

Phase XXV exact head 92f292f passed 9/9 CI (49544083649); Linux 22/22
frontend tests and 609,516 held-out cells. Add optional expected_calls
to TensorRecipe::adaptive and AdaptiveElementwiseProgram (zero retains
legacy calibration). For an explicit reuse horizon, cap qualification and
timed evaluations to at most one-quarter of expected calls, skipping
calibration entirely if fewer than 14 evaluations per candidate fit.
A skipped plan validates shapes and memory admission, but numerical
validation occurs at execution. Tuned plans still require two-set
bitwise qualification and >5% speed gain on both calibration sets.
Select the greatest minimum absolute saving; report measured preparation,
minimum saving per call, ceil break-even calls, forecast net savings
and whether the requested horizon amortizes measured preparation.
Preparation is already sunk once measured; keep fastest qualified
steady-state plan even if the forecast is negative. This is a conservative
count-budget heuristic and two-point forecast, not a guaranteed time
budget or globally optimal lifetime scheduler. No persisted profile yet.

Prepared materialized evaluation now allocates reusable value buffers
by last-use analysis. Output and live multiplication operands are pinned
through reverse execution; remaining temporaries can reuse a dead slot
only after its last consumer. All forward operations, including unused
nodes, retain domain checks. Gradient buffers remain per node, original
order unchanged. Local strict GCC 14.2 O3 and Clang 17 O2 ASan/UBSan
passed prior 24 plans/609516 held-out cells, 100 randomized DAGs/1684
additional held-out cells, deterministic break-even and policy tests,
and a 24-node add/sub chain using 2 instead of 24 forward buffers
(91.67% fewer forward intermediate buffer slots, not total memory).
One-call plan: zero calibration evaluations. 1000-call plan: 222
evaluations on the 65-cell fixture (limit 250). Legacy opt-in calibration
still supported. AMD EPYC 9V74 local 32769-cell scalar/selected medians,
five paired eight-call trials: 217.885/107.019,1441.615/437.369,
181.985/82.350,1034.823/379.064,193.041/90.956,1034.927/366.424 us.
These are legacy-horizon steady-state comparisons, not evidence of
lifetime speed improvement from the new horizon policy. Exact new CI
pending. General tensor, automatic machine code, persisted hardware
profiles, GPU scheduling, distributed and self-hosting remain open.

## Phase XXVII: reusable computational profiles

Phase XXVI exact head b2f7b50 passed 9/9 CI (49550201817).
AdaptiveElementwiseProgram accepts an optional caller-supplied environment
identity and previously serialized Profile. Versioned bounded text codec
records qualified strategy timings, estimated bytes, and an exact ordered
program key (literal bit patterns, operation dependencies, root, arity,
length, reverse mode, budget, compiler version, pointer width, SIMD
availability, rounding and x64 denormal mode). The caller must supply an
accurate CPU/OS/build/configuration identity and own local file persistence.
Profiles contain program structure, so keep private profiles local. No
input arrays, credentials or executable code are serialized. No automatic
filesystem writes, machine fingerprint collection or global cache.

Recompute memory admission and require identical key and recorded byte
estimates. A compatible hint chooses using historical timings, then checks
two fresh input sets bitwise against scalar (four untimed evaluations,
no new timing campaign). A rejected candidate falls back to scalar;
incompatible hints follow the ordinary horizon policy. Short horizons
below 16 calls cannot spend the four requalification evaluations. Keep
historical timing evidence separate from fresh tuning; forecasts on a hit
are historical estimates, not new timing evidence. Invalid profile format
throws; caller can discard it and use normal preparation. Timing drift
can still make a valid cached choice slower; no performance guarantee or
authentication claim. Execution checks remain active.

Local strict GCC 14.2 O3 on AMD EPYC 9V74 and Clang 17 O2 ASan/UBSan
passed 18 profiles, 74,970 independent held-out cells, bitwise forward
and gradient parity, malformed records, identity/program/shape/mode/
budget/signed-zero/byte invalidation, nonfinite rejection and recovery.
Fresh 3576 vs cached 72 calibration evaluations across the 18 fixtures.
Separate emit and reuse processes passed using a serialized local file.
4097-cell reverse polynomial, 7 alternating preparation trials:
GCC median fresh 17003.183 us vs cached 534.659 us (31.802x).
This is preparation only, not execution speed or overall application
speedup; timers and operating conditions vary. Existing Phase XXVI
standalone regression passed against the new header. New typed API and
CTest require exact-head Windows/Linux qualification. No production
defaults changed; general tensor/automatic native code/GPU/distributed/
self-hosted optimization remain open.

CTest also launches independent profile emitter and consumer processes via
CMake execute_process, checking both exit statuses and the qualification
result; only serialized text crosses the pipe.

## Phase XXVIII: predictive execution transfer

Phase XXVII exact head 28dd1ca passed 9/9 CI (49552001327).
ExecutionPredictor consumes bounded versioned local profile records and
extracts seven structural features: log length, arity, log instruction
count, literal and multiply fractions, result depth and same-operand
fraction. Topology grouping ignores literal values and length to reject
train/validation overlap. Compare inverse-distance weighted five-neighbor
relative-cost estimation with shape-only neighbors and global per-scope
average. Scope matches existing hardware/build/FP, reverse and budget
identity; unknown scopes or insufficient neighbors abstain. Structural
policy requires >2% validation improvement over both baselines and scalar.
Otherwise use validated simpler policy or abstain. Historical records
are caller-provided hints, not authenticated evidence. Validation gate
is aggregate, not a guarantee on each new program.

TensorRecipe::predictive connects the opt-in learner to the typed API.
An admitted non-scalar hint must match exact program key and current
memory limits. At least 64 expected calls (or legacy zero horizon)
permit 16 evaluations: two fresh bitwise comparisons plus three timed
pairs per set; >5% improvement on both sets required. If the candidate
fails, use scalar. Missing/mismatched hints follow ordinary calibration
and horizon policy. No estimated timings are serialized as fresh
profiles. Quick test timings are distinct from full profiling.
No general GPU, JIT machine code, distributed execution or production
default change.

Local GCC 14.2 strict O3 and Clang 17 O2 ASan/UBSan on x64:
36 training, 18 disjoint validation profiles and 18 test plans from
three separately defined branched DAGs (28,050 held-out output cells).
Initial longer-chain test: structure matched oracle 18/18 but tied global
and shape baselines on validation. Retained negative result. Final GCC
validation normalized cost .304803 for all three policies, structure
abstained and global selected. Structural experimental prediction matched
17/18 oracle choices, cost .474619 vs measured oracle .407142. Clang
sanitizer validation .482146 for all three; test cost .545139 vs oracle
.511449, 17/18. No structural learning advantage demonstrated. In both
final runs global recommendation passed quick qualification 18/18,
288 evaluations vs 3276 full (91.21% fewer), all held-out values and
requested gradients bitwise equal. This is evaluation-count reduction,
not a wall-clock or execution speedup claim. Training costs excluded.
Full exact-head CI pending; generalized learning across domains,
heterogeneous workloads and real applications still open.

## Phase XXIX: absolute execution cost discovery

Phase XXVIII exact head 06526f4 passed 9/9 CI (49553229387), 25/25
frontend CTests on both native platforms. Its original test chose all
18 proposed strategies and reduced qualification from 3276 to 288
evaluations on each platform; structural ranking tied the simpler
baselines, so the simpler policy remained active.

ExecutionCostLaw fits a seven-feature nonnegative additive timing model
using normalized weighted coordinate descent on measured microseconds,
separately for each strategy and profile scope. Features represent fixed
overhead, length, lane-adjusted instruction visits, live reverse
operations, multiplications and two piecewise logical working-set
terms at 32 and 256 KiB. The thresholds are modeling proxies, not
measured hardware cache capacities; fitted coefficients are not physical
cycle counts or causal laws. Compare to a nonnegative affine size-only
law with identical fitting algorithm. Both fit before unseen-program
execution. Recompute candidate payload admission and retain the existing
fresh parity and performance gates. Exclude known training topologies,
unknown scopes, fewer than six observations/three families, and lengths
outside the approximate factor-two training envelope. No native JIT,
cache-counter collection, general tensor/GPU integration or persisted
fitted coefficients. Cost estimates are separate from measured evidence.

Local AMD EPYC 9V74 x64, GCC 14.2 strict O3 and Clang 17 O2 ASan/UBSan:
64 training profiles (8 program families), 32 validation (4 families),
32 untouched test plans (4 other families, distinct lengths), 96 timing
estimates and 266,320 held-out output cells with bitwise values and
requested gradients. Final GCC: validation mean absolute natural
log timing error .186584 vs .832195 affine; test .200470 vs .843055
(76.22% lower log-error, not percent execution speed). Cost-law oracle
matches 31/32, relative measured cost .385659 vs .383749 oracle.
Earlier pre-final GCC trials .196190/.798692 (30/32) and
.222250/.854932 (28/32). Final sanitizer .119291/.531616 (32/32);
instrumented results are not production performance. Final GCC selected
shape policy, sanitizer global; absolute cost law did not meet the
2% validation ranking improvement requirement. No policy promotion.
Fresh checks 512 vs 4164 full evaluations (87.70% fewer); 32/32 GCC
and 30/32 sanitizer recommendations accepted, others use scalar.
Synthetic additive law recovery, malformed timing rejection, unknown
hardware, training family and outside-range abstention passed.
Prior Phase XXVIII harness passed against the new header. CI needs
exact updated-head Windows/Linux qualification. This experiment tests
bounded elementwise topology transfer, not arbitrary program cost or
hardware-independent generalization.

## Phase XXX: cross-language and algorithm discovery qualification

See [Phase XXX qualification](PHASE_XXX_QUALIFICATION.md) for exact baseline,
matched language workloads, rejected integer induction, generated affine
composition and native/Wasm tests, independent matched-budget optimizer
transfer audit, and authenticated cipher interoperability. Approximate
algorithm is explicit opt-in research; production defaults unchanged.

## Phase XXXI — exact structural orbit discovery

See [Phase XXXI qualification](PHASE_XXXI_QUALIFICATION.md) for finite-difference closure, exact modular binomial evaluation, two generated backends, independent native/Wasm qualification and stronger C++ and LLVM baseline measurements. Research path remains explicit opt-in. Preserve negative neural budget-allocation and simple-loop optimization results.

## Phase XXXII — recursive discovery intelligence

See [Phase XXXII qualification](PHASE_XXXII_QUALIFICATION.md) for exact modular observable recurrences, independently replayed certificates, two generated execution architectures, learned proof scheduling and strong baseline comparisons. No production compiler rewrite.

## Phase XXXIII — nonunit congruence discovery

See [Phase XXXIII qualification](PHASE_XXXIII_QUALIFICATION.md). Extend exact
monic relation search with minimum-valuation modular elimination and a
four-method learned portfolio. Independent proof, compiler validation,
legacy profile compatibility and explicit opt-in generation preserved.

## Phase XXXIV — periodic residual specialization

[Qualification and reproduction](PHASE_XXXIV_QUALIFICATION.md): certified scalar exponential and periodic residual decomposition, compile-time factors, same-algorithm C++ baseline, rejected learned policy promotion and unchanged legacy regressions.

## Phase XXXV — weighted periodic residual discovery

See [qualification](PHASE_XXXV_QUALIFICATION.md). Extend certified periodic
residuals with scalar action that closes over a full period; preserve all
legacy profiles and strict language semantics. Native and Wasm replay.
