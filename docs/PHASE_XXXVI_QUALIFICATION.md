# Phase XXXVI | Exact geometric residuals

Base 86d79861b7af6db88664a1de8edc88a569d56ed7, successful run 49675556868.
Scope is experimental Rune word recurrence generation, unchanged compiler and
runtime. No default learned policy or production plugin changes.

For each coordinate x, choose its own linear coefficient a and h=(T-aI)x.
Independently replay (T^p-I)(T-aI)x=0 as a polynomial identity modulo 2^32
for p in 1,2,4,8. For n=qp+r define C_k=sum_{j<k} a^(k-1-j) T^j h.
Unroll x one step at a time and group p terms using periodicity. Then

    T^n x = a^n x + C_r + C_p a^r sum_{i<q} (a^p)^i.

Where a^p fixes h use the prior q multiplier. Otherwise d=a^p-1 is
nonzero modulo 2^32. Factor d=2^s u with s<32 and u odd. The last
coefficient equals (a^n-a^r)/d over the integers, including a=0 with
0^0=1. Subtract in wrapping u64, shift right s, multiply by the inverse
of u modulo 2^32. Lost multiples of 2^(64-s) vanish in the result.
Using only 32-bit squaring factors before the shift is unsound. No
float reassociation. Source and recipe budgets still bound admission.

## Evidence

Frozen challenge Git blob 5631e2acf91a070e9e743c42149c43cc54184f99 before
implementation. Eight chosen cases, seven beyond weighted. The 2147483647
case also passed weighted, contrary to the initial test assumption.
Added one post-freeze -x+y boundary case also handled by weighted at p=2.
No blind generalization claim. Each emitter passed 9216 sequential words,
18432 full-count matrix checks, 18432 composition checks, 2880 Wasm words,
280 invalid argument traps, certificate mutations and three negative maps.
Previous weighted scalar and table each passed 38080 checks and 210 traps.
Existing five-method learned split remains disabled (held out 128 vs 124
best fixed). Explicit geometric or final fallback only.

Windows x64 Ryzen 5 3450U, Python 3.12.14, llvmlite 0.50.0 LLVM 22.1 O3
host, MSVC VS18.11 /O2 /fp:strict C++17, Node 24.22.1, unpinned.
CI compiler artifact 16944625171 SHA256
3a4cb3aedd92a14ed4418dc487206a8d6c1cd547fa4f68d2dd1b980601993810.
JIT-default emitted ELF unsuitable for MSVC, corrected to AOT default COFF.
Direct checked calls for first coordinate of (5*x+y,-y). Randomized order,
MT19937 seed 36017, 257 input pairs per size, three warmup and eleven
measured rounds, 128 repetitions, all outputs and checksums compared.
CSV steps=0 denotes additional mixed counts. Within-run medians in ns/call
for runs 1 and 2, raw data in benchmarks/geometric_run{1,2}.csv.

| Count | Prior adic right | Geometric scalar | Geometric table | C++ power | C++ lookup |
|---|---|---|---|---|---|
|1|15.78/23.06|14.93/17.59|15.41/16.76|19.11/21.45|22.36/25.05|
|16|18.53/33.24|15.77/23.33|15.25/22.62|19.38/27.16|18.88/25.33|
|1024|38.78/62.93|27.40/35.63|20.17/32.01|32.26/48.47|23.00/29.74|
|1048576|69.93/68.55|53.50/53.04|31.26/31.98|56.14/58.53|22.91/24.18|
|4294967295|145.36/121.11|65.17/45.28|46.84/32.25|63.69/53.50|27.04/18.54|
|mixed|168.88/153.32|65.78/66.36|44.78/38.48|155.30/174.08|25.87/22.56|

Strongest measured C++ lookup uses 8 KiB of constants and wins long and
mixed counts. Short counts noisy. No default promotion. Next test bounded
read-only lookup lowering and independent families. No allocation, energy,
peak memory or full language comparison inferred from these timings.

## Reproduce

From repository root, VS x64 developer prompt with Python, llvmlite and
Node on PATH. Set SKELL to absolute path of the standalone CI executable.
Choose a fresh output folder. On Linux CI omit --jit for Clang.

    python tests/native/check_relocated.py "%SKELL%"
    python tests/native/qualify_weighted.py "%SKELL%" --geometric --jit
    python tests/native/qualify_weighted.py "%SKELL%" --geometric --table --jit
    python tools/discover_recurrence.py --compiler "%SKELL%" --method geometric --table --output result.skell -- "5*x+y" "-y"
    python -m benchmarks.bench_geometric "%SKELL%" replay
    replay\challenge.exe > replay.csv
    python benchmarks/check_geometric.py replay.csv

## Bounded V1

Developer preview covers existing compiler semantics, exact and explicitly
approximate execution contracts, standalone tools and the tested integrations.
tools/v1_readiness.py names exact required CI steps and platforms, equally
weighted within each requested area. Unmeasured criteria earn zero. Capture
jobs in PowerShell with the following commands using the PR run and full SHA.

    gh api "repos/skellyruno/skellLang/actions/runs/$run/jobs" --jq '[.jobs[] | {name,head_sha,conclusion,steps:[.steps[]|{name,conclusion}]}]' > jobs.json
    python tools/v1_readiness.py jobs.json $sha

Base scored 75. New CI can add five for geometric and five for relocation.
Clean Windows artifact replay can add five more. Remaining gates require pinned performance parity within 10% across sizes,
independent recovery and malformed-input audit.
Any critical correctness, security, data-loss or stability issue blocks release
regardless of score. CI success alone never authorizes release.
