# Skelly Codex — the language beneath Skelly Talk

Run a plaintext program from the repository root with Python and Node.js
on PATH. This uses the existing web backend and runs the module from memory.

```sh
python -m skelllang.codex examples/CodexChoices.skell --run
```

Use `--check` instead to validate without executing. The existing output
path form still emits C++ by default.

## Conditional expressions

Codex 1 and 2 support Rune-style choices inside expressions.

```text
skell let average = when count > 0 then total / count otherwise 0
skell print when count == 0 then "empty" otherwise "ready"
```

The condition must be truth. Both arms must be the same scalar type
(number, truth or text). The compiler checks both arms, but only the
chosen arm runs. Parenthesize the choice when using it inside arithmetic.
See [CodexChoices.skell](../examples/CodexChoices.skell) for nested choices
and a guarded division that runs on native C++ and web targets.

**Public syntax. Private source protection. Native execution.**

Codex 1 is an experimental statically checked general-purpose foundation. Its familiar arithmetic and own vocabulary deliberately avoid glyph puzzles that make code hard to maintain.

- `skeleton` declares a reusable data shape; `bone` declares typed members by initial value.
- `skell function ... with ... yields ...` declares a typed, nonrecursive leaf function.
- `skell let` declares a local value; `skell raise` instantiates a skeleton; `skell carve` updates a typed bone.
- `skell print` writes to the console; `skell return` returns a value; `skell end` closes a declaration; `awaken` closes the program.
- Primitive types: number, truth, text; arithmetic, comparisons, boolean expressions and bounded text concatenation. Numeric overflow/division by zero report an error. Source and expression limits protect compilation.

Compile with `python -m skelllang.codex examples/Codex.skell Codex.cpp`; build with any conforming C++17 compiler. The generated desktop code may allocate and throw; it is **not** the audio callback subset. No file, network, shell, dynamic evaluation, recursion or loops yet.

Future profiles: audio (bounded real-time DSP), application, game, web (WASM/JS output). These are architecture directions, not implemented backends. Keep the IR typed and versioned before adding targets.

Security is separate from syntax. SkellCipher must use reviewed authenticated encryption and protected keys, with separate authorized compilation. No claim of AI-proof or uncrackable binaries; endpoint compromise and reverse engineering remain possible. Never ship encryption keys, private plaintext or privileged secrets in an application or browser. Codex plaintext CLI refuses encrypted files. Cipher integration for this grammar awaits audit.
