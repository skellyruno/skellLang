# Phase XXXIII — nonunit congruence discovery

Baseline 7e9d88ad76ef138fd27ff4e0f25430262953e7ee passed 9/9 CI
(49644635293). Exact Linux compiler artifact 16928862014, ZIP SHA256
56b214431959ff193c2818f43c2e0e026799d4eb779170ba9ebd7c90d0ce66bc.

## New proof method
Solve bounded congruences over Z/(2^32) by minimum 2-adic valuation
pivoting, row and column permutation, odd-unit normalization and exact
integer division after divisibility checks. Each pivot divides all
remaining coefficients, so later free-variable choices do not affect
earlier divisibility constraints. Back-substitution produces a candidate
and verifies all original residuals. Try monic relations of degree 1..3
even when the unit-only solver reports rank deficiency. Independent
polynomial certificate checker remains mandatory. Bounds remain 1..3
state variables, 64 union monomials, order <=3; no arbitrary mathematics.

Exhaustive small-ring enumeration: all 256 2x2 matrices over Z/4 and
all 16 targets each, plus 64 random 2x3 matrices over Z/8 and all 64
targets each = 8192 comparisons. 1000 constructed 32-bit satisfiable
systems plus 1000 guaranteed contradictions. Six new nonlinear maps
rejected by every old method, now independently certified and compiled.
Each left/right backend passes 6144 sequential, 12288 full-range
lifted matrix, 12288 composition, 1920 Wasm words (32640 per backend),
180 invalid Wasm inputs and six certificate mutations. Original 12-map
linear suite passes 54400 words per backend again; legacy scheduler
unchanged (86 vs110 substitutions). No weakening of bounds or strict
compiler behavior.

## Learning and compatibility
Add fourth method to explicit CLI, keeping legacy v1 profiles and
legacy API default unchanged. Auto mode tries adic if legacy methods
fail; v2 profile can reorder all four methods. Original 18/9/12 map
splits enlarged to 22/12/16 distinct map instances, related families.
Frozen single-feature policy validation 62 vs75 best fixed substitutions;
test 100 vs106 best fixed four-method order, vs184 original ordering
plus fallback. All 14 supported held-out maps recovered, two abstain.
Savings 5.66% vs strongest fixed test ordering and 45.65% vs appended
fallback; cost counts symbolic substitutions only, not solver operations
or wall time. Historical ledgers are hints; independent proof and compiler
check still required. Legacy v1 and new v2 CLI tested.

## Performance
AMD EPYC 9V74, Clang17 -O3 -march=native -ffp-contract=off,
257 deterministic inputs, 3 warmups, 9 rotated rounds, checksums
and per-case equality. Example x'=3*x+2^31*y*y, y'=y+1.
At count 1024, native median ns/call:
first Skell sequential 714.708658, left 40.080739, right 31.775292,
C++ checked loop 681.715953, specialized 11.573930.
Repeat 696.497568 / 38.915370 / 31.453307 / 628.525778 / 11.564202.
Right 22.49x / 22.14x vs Skell loop; specialized C++ remains faster.
Reference uses x_n=3^n*x + 2^31*floor((n+(y&1))/2) mod 2^32,
independent exponentiation. At small counts ordinary loop wins;
full u32 count left often beats right, no global default.
First benchmark fixture failed syntax and then expanded-work budget
at 4096; corrected literal and bounded sequential limit to 1024.
No measured 4096 speedup or 1000x claim. Timing excludes compilation.
No production migration or general optimizer superiority.

## Remaining
Full updated-head CI pending. Quick4 not recovered; reused exact verified
compiler artifact and Phase XXXII source archive. Neural/crypto paths
not changed; no fresh broad cross-language or GPU performance claim.
General order expansion, shorter specialized identities, self-hosting
and heterogeneous execution remain open.
