# Phase XLII — bounded continual migration (candidate)

Parent d9e34453d259702da2c9bc61f92e772636201c18. Existing Phase XLI draft retained. No milestone promotion here.
New immutable class expansion appends zero historical target columns, preserving
old indices. Bounded diagonal affine feature changes use G'=A G A^T and
B'=A B on augmented moments; refit under the same ridge in new coordinates.
No historical samples needed. Caller owns class and feature semantics and
must transform future inputs consistently. Conservative |scale|*100+|shift|
<=100 keeps the original feature domain. Refit need not preserve old
predictions under changed regularization coordinates. Failed migration leaves
the original object intact. No arbitrary neural feature learning or forgetting.
Checkpoint v1 preserved; additional necessary first moment, class energy,
and Cauchy bounds reject inconsistent statistics, not all corrupt states.
Not an authenticity check or privacy guarantee; trusted bounded input only.

Local GCC C++17 O2 -Wall -Wextra -Werror -ffp-contract=off and Clang
ASan/UBSan: both passed 15 shape/class combinations (up to 128 features),
1920 held-out prediction comparisons against pooled refits, exact dyadic
weight parity and continued learning after checkpoint, non-dyadic error
<1e-8, invalid migration and three impossible checkpoint fixtures.
Full integration and Windows CI pending. No performance claim.
Quick4 and master directive Library recovery unsuccessful; repository AGENTS
and SkellWorld rules retrieved. Direct git DNS unavailable; connector used.
