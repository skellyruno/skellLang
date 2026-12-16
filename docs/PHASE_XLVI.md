# Phase XLVI — prepared affine execution

Parent 2badb6950188a9d665afc079bef41e46fb9af635; XLV CI 49726455653 passed 10/10.
Opt-in AffineTable caches exact byte-wise column contributions per unique
GF(2) power; retains identity and constant shortcuts. No compiler default
change. Up to 1 MiB table payload plus existing plan; preparation allocates.
GCC O3 warnings-as-errors and Clang ASan/UBSan each passed 149504 exact
comparisons with the previously qualified AffineJump. 32 map instances,
all basis and zero inputs for each of 64 powers, 16384 full-count cases.
Xeon Platinum 8573C shared host, 4096 pairs, one warmup and nine alternating
rounds. Same dense map and inputs, equal checksum 4696447967096051534.
Run1 median ns 15250.5 vs 740.86, setup 3229.06 us.
Run2 median ns 10555.9 vs 562.101, setup 2498.09 us.
Both table allocations 1048576 bytes (payload capacity only).
About 18.8–20.6x steady-state improvement over previous prepared traversal;
setup and cache pressure excluded. Not a general language benchmark,
nor stronger than hand-optimized equivalent lookup algorithms.
Use only for repeated workloads with sufficient budget; no automatic
selection or hard realtime certification. Full CI pending.
No new milestone credit. Master Directive and Quick4 archive not recovered;
repository rules followed. No main edits.
