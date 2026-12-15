# Phase XXXV — weighted periodic residual discovery

Base b910934fb08a3884cb2b9fcdcfabfc38da86cdd5. Source compiler
unchanged; local compiler from the previously verified Phase XXXII
Linux artifact 16928862014. No production migration.

For h=(T-aI)x, prove T^p h=h and a^p h=h over Z/(2^32).
For n=q*p+r, T^n x = a^n*x + q*a^r*B+C_r,
B=sum_{j=0}^{p-1} a^(p-1-j)T^j h and C_r=sum_{j=0}^{r-1}
a^(r-1-j)T^j h. Since a^p fixes every T^j h, splitting into
complete blocks and tail proves the identity. Independent checker
uses separate polynomial representation and replay. No sample fitting
or approximate floating-point reassociation. Bounded periods 1,2,4,8
and existing grammar/source budgets. Existing unweighted method
unchanged; weighted mode explicit and final CLI fallback. Do not
infer new learned policy; legacy v1/v2/v3 profile ordering unchanged.

Local actual Skell compiler/Clang/Node: seven new maps including
signed oscillation and modular nonlinear residuals, each rejected by
the old periodic method. Both scalar and table emitters each passed
7168 sequential, 14336 full-range matrix-reference, 14336 composition
and 2240 Wasm words = 38080, plus 210 invalid-input traps each.
Independent altered certificates and four unsupported maps rejected.
Original table suite passed 46240 exact checks and 240 traps; prior
five-method scheduling regression unchanged, learned split not promoted.
CLI actual compiler check passes.

Performance: AMD EPYC 9V74 x64, Clang17 O3 -march=native -ffp-contract=off,
257 inputs, 3 warmups and 9 rotated rounds, direct-call per-case
comparison and checksum equality. Two unpinned runs on shared CPU,
1024-step example x'=3*x+2^29*y,y'=y+1:
initial Skell loop/right/weighted scalar/weighted table/matched C++
table 214.911965/50.656615/12.431420/6.873541/6.225681 ns.
Repeat 126.943093/41.609922/12.382782/6.863327/6.205739 ns.
Table 6.06-7.37x faster than previous general generated right;
18.50-31.27x vs sequential Skell. C++ matched method remains faster
at 1024. Timing variation significant, short workload may prefer loop.
No universal language speedup claim. New full CI pending.

Reproduce:
python tests/native/qualify_weighted.py /path/to/skell
python tests/native/qualify_weighted.py /path/to/skell --table
PYTHONPATH=. python benchmarks/bench_weighted.py /path/to/skell

Quick4 offline kit not recovered. No fresh neural, crypto, distributed,
self-host or GPU performance claim in this pass.
