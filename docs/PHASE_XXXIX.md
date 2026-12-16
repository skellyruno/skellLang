# Phase XXXIX | Guarded interval folds and exact discovery scheduling

Baseline 67c14c52b290512d7a05656690a9839dd0bfeebb passed 10/10 CI
(49703207928). Recovered Linux compiler artifact 16956322323,
binary SHA256 d3ac0542575b3e79216cb8dd2ed066528e60150793f03731b0ba81f33e06b504.
Master directive and Quick4 reusable setup recovered, actual offline
kit unavailable. No production changes.

## Native proof

For a pure numeric fold step with direct accumulator add/subtract and
state-independent increment, prove every eager arithmetic node finite
over index [0,1023], captures +/-2^20. Outward binary64 intervals
use nextafter, recognize squares of the same slot, and require divisor
magnitude >=2^-500 throughout its enclosure. Intermediate magnitude
<=2^500; increment magnitude <=2^20. With initial state <=2^20,
each rounded step increases magnitude by at most 2^21, so all 1024
states stay below 2^32. Reject calls, structured state, unknown ops,
unsafe divisors and state-dependent increment. No approximation or
arithmetic reassociation. Entry guard on initial and captures; original
checked fallback for all other inputs. Integer induction exact over
bounded count. Cache class invalidates changed step proof.

Standalone helper tested 450045 sampled enclosures each with GCC O2
and Clang ASan/UBSan; zero, tiny divisor and overflow rejection.
Actual base LLVM prototype 4096 native comparisons including both
guard branches, 4096 Wasm references, five invalid traps. Five-fixture
oracle against base compiler 2560 native comparisons. Updated-head
CI tests raw/optimized compiler generation, both branches and traps.
Prototype, not rebuilt new compiler, timed below.

AMD EPYC 9V74 pinned CPU0, Clang17 O3 -march=native
-ffp-contract=off, 257 inputs, 3 warmups and 11 randomized rounds,
bitwise parity and checksum. At count1024 midpoint:
run1 previous/prototype/checked C++ guarded 3489.492/1799.179/2002.620 ns;
run2 4735.871/2231.951/2375.177 ns. 1.94–2.12x prior generated,
near matched C++ (shared-host variation; no universal win).
At count16 51.560/28.085/23.440 and 70.814/26.458/34.872 ns.
Zero count may regress; no general speed or compile-time claim.
Independently rebuilt Phase XXXVIII vs XXXVII learning count16
109.693->53.486 and105.411->41.911 ns; count1024
6752.686->5917.493 and6470.363->5869.602 ns. Strong C++ still mixed.

## Teaching the proof scheduler

Exact subset DP: remaining rows depend only on the set S of attempted
methods, not their ordering. Add the work of candidate m on all rows
not solved by S plus optimal continuation from S union m. At most
128 states for 7 methods instead of 5040 permutations, deterministic
ties in original method order. Same objective and validation gate.
56 independent randomized exhaustive competitions (1..7 methods)
passed exact optimal order and cost. New v4 all-seven-method ledger,
old formats preserved; old three policy results unchanged.
Development/validation/test 23/13/17 distinct related map instances.
Validation learned69 vs82 best fixed, enabled; held-out selected140
vs142 best fixed and217 append, all15/17 supported maps recovered.
35.48% fewer symbolic substitutions vs append, 1.41% vs best fixed.
Exact scheduling median 0.714ms vs32.110ms exhaustive in 5 paired
runs (approximately45x). Search work not end-to-end execution.
Repeated memory record avoids atomic replacement only when already
most recent and identical; scope includes new DP source. Unit test
with mocked os.replace passed; full local process regression timed
out after six fresh/recalled pairs, CI reruns. No general neural
or independent-domain learning claim. 27/64 prior rubric retained.
