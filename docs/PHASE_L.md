# Phase L — bounded source and forward control flow

Parent ce6a153220fe3e22ca8e5b5e0357ac67565c4a60; XLIX run 49746669290 passed 10/10.
Add a strict research textual instruction subset with two unsigned 64-bit inputs,
add/multiply/XOR, second-input add/XOR, forward-only zero branches, and implicit return.
Two-pass x64 relative branch patching with explicit System V and Windows ABI.
128 program instances, 32768 actual x64 calls and independent formula comparisons;
half of input cases deliberately take the zero branch. Malformed input rejected.
Local GCC and Clang ASan/UBSan pass; function-type sanitizer excluded at generated
entry (no compiler metadata). RW -> RX test mapping; no arbitrary opcodes or memory
instructions. Not production .skell source lowering, general-purpose compiler,
self-hosting, or security audit. Full CI pending. No milestone credit claimed.
