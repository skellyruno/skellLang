# Rune 2 and realtime target

Rune 1 remains supported. Rune 2 uses its own bounded lexer and typed precedence parser, directly emitting the shared numeric IR. Conditional syntax is `when condition then value otherwise alternative` with lazy evaluation and matching branch types. No Python AST is used for Rune 2 expressions. Both profiles retain the original bounded declaration parser.

The optional `--target realtime` emits C++17 status-returning kernels in skelly_rune_rt. Exported functions return bool and receive caller-owned output by reference; failure leaves output unchanged. Internal status propagates through ordered expressions and lazy branches. Finite inputs/results are checked, division by zero and negative roots rejected. No exceptions, heap allocation, locks, I/O or interpreter in emitted kernels. Requires normal IEEE floating point (not fast-math, not unmasked hardware FP traps). This is a constrained numeric profile, not proof of a host deadline or full Codex migration.

The optimizer simplifies constant short-circuit prefixes without removing earlier evaluated operations that might fail. Native tests compare optimized/unoptimized kernels over 16,386 combinations with exceptions disabled. Separate JS/WASM tests exercise the same source. Native plugin adoption remains opt-in; existing SIMD and host processing paths are untouched.
