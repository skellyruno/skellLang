# Phase XLIV — Evolution candidate selection and affine structural shortcuts

Parent 64c69eaa75af3e02660cb06dc8d77fcea121f848. No new milestone credit.
Existing compiler defaults unchanged. SkellMind/SkellAI added as separate long-term roadmap.

Awaken Evolution: opt-in supervised feature subset search from existing ridge weights,
retained sufficient statistics and external validation rows. Deterministic ranked prefixes
of sizes 1,2,4,...,d and three relative ridge values. Retain baseline if no eligible candidate;
require each class in each of two alternating stratified validation halves to match or beat
baseline count. Original model remains intact; projected models require the returned indices
for future inference (checkpoint contains only model, not mapping). No nonlinear feature
invention, neural self-redesign or automatic deployment. The caller must keep a truly independent
test set, verify semantics and store the feature mapping. Do not use test results to select.

Local GCC 14.2 O2 warnings-as-errors and Clang ASan/UBSan: six native test programs each passed,
including previous continual and GF2 tests, 3072 synthetic held-out classifications matched
baseline, 32 to 1 features on 12 intentionally sparse tasks, 216 candidates evaluated.
Original public continual audit retained 1229 prediction parity with pooled NumPy refits.
Public feature search: exploratory v1 seeds 4160-4162, pooled held-out counts 1496/1599 both
baseline and selected, 225/243 aggregate feature slots. Revised two-half gate seeds 4170-4172:
1491/1599 both, 234/243 slots. Iris 95 vs 94/114; Wine 132 vs 133/135; Digits 1264 vs 1264/1350.
Two Iris splits lost one prediction, one Iris and one Wine split gained one. Digits did not
compress. Split seeds reuse public datasets, not independent datasets. Preserve failures;
no general improvement, statistical significance or universal accuracy claim. v1 exploratory
results are retained in proof kit, final public audit script reproduces v2.

Genesis: exact identity and constant operator masks for prepared AffineJump. Selected constant
power commutes with other powers of the same map and fixes its result, enabling immediate return;
identity powers omitted. 16576 extra comparisons against full prepared power traversal, plus
original independent row oracle 12288 full-width jumps, 199680 basis/zero cases, 1536 sequential.
Two local GCC O3 -march=native runs on AMD EPYC 9V74, 4096 full-u64 pairs, alternating order,
1 warm-up and 9 measured rounds, equal checksums. Median ns/call (full traversal vs shortcut):
identity 1704.3/1.0564 and 1808.98/0.826416; nilpotent shift with bias 1913.72/10.0518 and
1955.18/5.42334; dense random 6672.03/6896.76 and 7235.65/7124.18. Preparation excluded,
shared host not pinned; strong same-plan traversal comparator, not hand-specialized identity
or constant C++ (which can be equally fast). Dense maps show no consistent speed gain.

Full Windows/Linux CI pending for XLIV. No self-hosting, native compiler lowering, general
neural self-improvement, OS or general AI implementation claim. Quick4 and master directive
Library retrieval unsuccessful; existing repository rules preserved. Direct git DNS blocked.
