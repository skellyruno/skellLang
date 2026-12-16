# Phase XXXVIII | Living discovery memory and strict fold optimization

Base 1095fd1bc0a97c0ebc67ba342c8259d85db50486 (CI 49698644688,
10/10). Master directive recovered, Quick4 offline kit not recovered,
direct git checkout DNS unavailable; verified baseline Linux artifact used.

Extend proven arithmetic to fold steps where every eager local and
the recurrent state reach the result through nonfinite-propagating
operations; earlier function calls require all-input-live proof.
Inputs are checked by caller; bounded index is finite. Under strict
binary64 semantics a nonfinite intermediate cannot disappear, so a
single exit check suffices. Unused index allows integer induction;
index-dependent safe folds keep ordered double induction. Unsafe,
dividing, masking, dead-local and non-recurrent steps retain eager
checks. No fast-math, reassociation, or approximation. Cache keys
record proof classification so a changed step cannot leave stale caller
IR. Existing bounded/unoptimized paths remain intact.

Local prototype edited actual prior compiler LLVM IR, not a rebuilt
compiler: 3072 independent native words, 3072 existing Wasm reference
words, 11 traps each. Six step fixtures include eager discarded overflow,
masked overflow, hidden ignored-argument overflow, invalid count and
nonfinite inputs at zero iterations. New CI compiles both raw and
optimized fixtures and checks cache invalidation. Full integration
qualification outstanding.

AMD EPYC 9V74, pinned logical CPU, Clang17 O3 -march=native
-ffp-contract=off, 257 inputs, three warmups, eleven rotated rounds.
Two prototype integer-induction benchmarks, count16 previous 92.085
and98.052 ns, new34.523 and34.866 ns (2.67/2.81x), strongest matched
C++ deferred 40.218/38.188. Count256 previous1470.228/1691.674,
new1252.141/1323.307 (1.17/1.28x). Count1024
previous6964.650/6169.682,new6580.679/5360.434 (1.06/1.15x),
C++ deferred6046.203/5241.616 still faster. Zero-count overhead
2.729/2.641 vs3.000/2.999; no universal speed claim. Midpoint
integration with division not optimized. Actual compiled new head
measurements required before final performance gate.

Opt-in discovery memory: exact problem/mode digest; scope hashes
compiler, Python version, CLI and proof source. Records prior winning
method and failed methods; bounded 128 records, exclusive single writer
lock and atomic file replacement. Does not cache proof, generated
source or admit results from history. Every remembered method is
independently proved and compiler checked again. Failed hint cannot
remove fallback alternatives. Digest does not guarantee confidentiality
for simple expressions; keep local memory private. A crashed writer can
leave a lock: verify no writer is active before manual lock removal.

Local exact-source six-map test on prior actual compiler, 12 distinct
processes: 70 ->29 symbolic substitutions (58.57% fewer), same
generated source/certificates and success coverage. Wrong hint,
unsupported map, scope/mode invalidation, simultaneous lock,
malformed file preservation and eviction passed. Not neural training
or unseen-family generalization. CI runs the test on Windows and Linux.
Usage: python tools/discover_recurrence.py --compiler /path/to/skell
--output new.skell --memory local-memory.json --right --table
'3*x+2147483648*y*y' 'y+1' (one command).
Previous 26/64 provisional long-term rubric unchanged until full
qualification; one additional persistent-failure-learning gate has
local evidence. No release authorization.
