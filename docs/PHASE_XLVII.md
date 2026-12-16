# Phase XLVII — adaptive affine selection and Windows regression candidate

Parent 94e464da92527cd06756cbfd2d60a0f183f353b3. XLVI run 49735744556: Windows NativeAffineTable failed,
Linux and other independent jobs passed, release-replay skipped.
Likely cause: vector geometric growth beyond the asserted 64-table capacity
on MSVC; exact-size resize from the number of distinct nontrivial powers
removes geometric growth. Windows confirmation pending; no bypassed tests.

AdaptiveAffine uses caller-provided table payload budget and expected
reuse threshold; select previous traversal when insufficient. No automatic
hardware calibration or timing promise; memory overhead outside tables excluded.
Local GCC: original 149504 exact comparisons passed. New 12288 comparisons
of selected and fallback paths passed GCC and Clang ASan/UBSan.
No compiler default changes, self-hosting or new ledger milestone claim.
