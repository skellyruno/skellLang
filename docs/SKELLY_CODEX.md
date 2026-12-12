# Skelly Codex — the language beneath Skelly Talk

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
