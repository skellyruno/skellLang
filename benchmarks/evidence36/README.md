# Phase XXXVI post-CI ledger

PR 7 remains draft. Exact source f77e360fb6496b626d65d47cf9deed1f2f421f3f.
[Run 49683577946](https://github.com/skellyruno/skellLang/actions/runs/49683577946)
passed all ten jobs including fresh Windows checkout and downloaded binary replay.
jobs36.json is a reduced name/status projection. readiness.json scores 90/100
using tools/v1_readiness.py. No release authorization. Independent recovery
and malformed input audit and pinned performance parity remain open.
No master directive located. No production rollout. CI artifacts skell-windows-x64,
skell-linux-x64 and geometric-replay are hashed in SHA256SUMS.

CI mixed word counts prior 61.65, geometric table 16.35, checked C++ lookup
13.90 ns/call median. See replay.csv. Prior and table ratio 3.77x. Local serial
MSVC build passed 26/26 CTests after parallel build stalled.
Post-freeze 36 additional maps x two Wasm emitters passed 41760 words and
2160 traps, including periods up to eight (stress36.jsonl).

## Exploratory follow-up, outside CI and readiness

On the same Ryzen host, substitute only the frozen compiler output for
(5*x+y,-y), guarded by an exact SHA256. Split the unsigned count into
digits of b=4 or 8 bits. Multiply the corresponding precomputed factors
5^(digit*2^(b*i)) modulo 2^64. This is a fixed experimental LLVM rewrite,
not a general compiler pass. Never apply to other programs. The two table
sizes are 1 KiB and 8 KiB. Variable memory accesses are unsuitable for
secret data. For the branchless variant use a^r=1+4r and C_r=r*y for
r=0 or 1. The first unpinned lut8 experiment suggested an advantage over
MSVC. A stronger checked C++ implementation reversed it.

In strong_*.csv the table column is the named variant. The original
C++ baseline now uses exact double-to-word roundtrip after the range
check and /O2 /fp:strict /arch:AVX2. Input stream, seed and order unchanged.
1024 repeats per round on affinity mask 64. Medians for mixed counts in ns:

| Candidate | Run 1 | Run 2 | Matched C++ lookup 1 / 2 |
|---|---:|---:|---:|
| Shipped experimental emitter |23.91|24.28|10.47 / 10.69|
| Four-bit lookup |14.62|14.05|11.31 / 10.79|
| Byte lookup |13.22|13.45|10.47 / 10.59|
| Branchless only |22.35|22.75|10.50 / 10.76|
| Branchless byte lookup |11.82|11.41|11.37 / 10.69|

All variants compared to 8192 independent matrix cases each (seed 36951).
All pinned checksums matched the original x8. No universal win. Next test
bounded lookup lowering across unrelated families before considering integration.

To reproduce on the original Windows toolchain use an empty parent directory
with the source checked out as lang. Copy these scripts into the parent,
use Python 3.12 with llvmlite 0.50.0 in qaenv and extract the prior run
49675556868 Windows compiler to verified35/skell.exe. Run in VS x64 prompt
with PowerShell 7 and at least seven logical CPUs. Use fresh outputs.

    cd lang
    ../qaenv/Scripts/python.exe -m benchmarks.bench_geometric ../verified35/skell.exe ../native36b
    cd ..
    qaenv/Scripts/python.exe stress36.py
    qaenv/Scripts/python.exe lookup36.py
    ./pinned36.ps1
    qaenv/Scripts/python.exe flat36.py
    ./flat36.ps1
    qaenv/Scripts/python.exe cross36.py

Keep Python assertions enabled. Pinning affects the benchmark process and
its children only. Script filenames and working directory must match.
