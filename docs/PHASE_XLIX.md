# Phase XLIX — bounded direct integer code generation

Parent 0fb2f4ee895022cd581aa4286814c33cb501e024. Add standalone x86-64 leaf-function byte emitter for an explicit
allowlist of unsigned modular 64-bit arithmetic operations on one input.
No arbitrary assembly, external calls, branches, memory operands or syscalls.
Synthesis composes maximal affine stretches (add, sub, mul) and preserves XOR
boundaries. Source/optimized interpreter and actual generated function checked
on 128 programs x 256 random values: 32768 exact cases. 8192 input operations
reduced to 2304 synthesized operations. GCC and Clang ASan/UBSan passed locally.
Clang function-type sanitizer excluded for the generated machine-code boundary
(no compiler-generated metadata); other ASan/UBSan checks enabled.
Tests allocate RW then RX, never RWX; Windows ABI path pending CI.
This is opt-in runtime research, not general SkellLang compilation or self-hosting.
No performance timing claim. No milestone inflation; existing paths unchanged.
