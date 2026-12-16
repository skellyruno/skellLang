# Phase XLVIII — fixed-count specialization

Parent cafdd6ea58cdb95975db860da1402c85b0aff4b1; XLVII CI 49737595479 passed 10/10.
Compose selected affine powers once to obtain a single affine operator.
Apply via one small byte lookup table, with identity and constant shortcuts.
Opt-in API; repeated fixed iteration count only. No JIT or compiler default changes.
GCC and Clang ASan/UBSan passed 32896 exact cases over 16 maps and 8 counts
each, all basis inputs and held-out states against qualified AffineJump.
A further 8192 benchmark inputs match prior prepared traversal.
Two GCC O3 runs on shared Xeon Platinum 8573C, 8192 states, alternating
order, 1 warmup and 9 measured rounds; equal checksum 15170352745751080902.
Median ns/state prior vs specialized 571.33/3.85828 and 483.083/1.96582.
Setup 898.793 and 766.017 us; specialized object 16912 bytes.
Fixed count and already-prepared base plan; setup excluded, not a general
language speed claim or advantage over equivalent C++ specialization.
Full CI pending. Existing milestone ledger unchanged.
