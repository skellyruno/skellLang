# Skell Rune 1 — numeric IR and WebAssembly target

Rune is an experimental pure numeric kernel profile, not a replacement for Codex 1/2. Its frozen typed expression/function nodes are shared by the C++17, JavaScript and direct WASM MVP emitters. It accepts both skell function and the music-linked skell recipe spelling. Builtins abs and root have defined finite-number behavior. No imports, linear memory, host I/O, strings, object lifetimes, threads or arbitrary code execution in the kernel. At most 32 functions, 8 inputs, 32 locals per function and bounded expanded expression cost. Calls only to earlier declarations; no recursion.

The optimizer folds finite constant expressions and selects statically known conditional branches. It does not reassociate floating-point arithmetic or discard evaluated locals that could trap. The backend checks finite inputs/results and preserves short-circuit control flow. Native uses double; JS uses Number; WASM uses f64/i32. WASM truth arguments are checked after host coercion, not a substitute for a typed JS host boundary.

Commands:
- python -m skelllang.rune examples/SkellRune.skell Rune.wasm
- python -m skelllang.rune examples/SkellRune.skell Rune.hpp --target cpp
- python -m skelllang.rune examples/SkellRune.skell Rune.mjs --target web
- python -m skelllang.rune examples/SkellRune.skell Rune.json --target ir
- --no-opt disables constant folding.

CI executes native C++ and actual WASM/JS modules, compares optimized/unoptimized targets, checks traps and deterministic emission. No measured speedup claim; byte-size evidence is separate from execution timing. This is the first shared typed IR subset; full Codex/Soul statements, ownership and application runtime still use existing backends. Never use generated throwing kernels on a real-time audio callback without a distinct qualified profile. Rune authenticated source compilation, standard library expansion and browser application integration remain future work.
