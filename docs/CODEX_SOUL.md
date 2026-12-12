# Codex 2 — Flesh, Skeleton, Soul

Codex 1 remains supported. Codex 2 adds a typed semantic layer over the same expression checker and C++/JavaScript backends. No extra runtime interpreter. See examples/CodexSoul.skell.

- Flesh: basic primitive values, functions, branches, bounded loops, print.
- Skeleton: a typed record with named bones, private-to-the-language pulse methods, sigil contracts checked at compile time, synchronous typed echoes delivered to a matching pulse. A contract is not runtime access control.
- Soul: an explicit entry body with console or sealed capability. Sealed forbids print in source; this is a language check, not an OS sandbox. `seal name = value` is immutable.
- Vessel: affine ownership of a skeleton. Native uses unique_ptr/move/reset; JS uses explicit reference invalidation. No copying or aliasing through the source language. Transfer/bury retire the old name permanently, including in later statements. Lifetime transitions are restricted to the top-level soul, so no uncertain branch ownership. JS reclamation is garbage-collected, not deterministic.
- Fracture: explicit text error; `skell attempt` / `mend fracture` catches only the language's explicit fracture, not unrelated runtime exceptions. No arbitrary native exceptions are swallowed. Echo delivery is synchronous, not a thread or queue.

Compile with `python -m skelllang.codex examples/CodexSoul.skell Soul.cpp` or `--target web` with an .mjs destination. Encrypted Codex compilation accepts version 2 through the existing authenticated path. Generated C++ and JS contain source-derived details; keep private output protected.

Remaining: namespaced modules, package distribution and resolver integration for encrypted dependency graphs, richer data types, generic contracts, typed return values from pulses, advanced ownership across control flow, native concurrent phantoms, FFI, real-time profile verification, OS capability isolation and browser integration. No claim of production security, full memory safety, performance gain or uncrackability. Codex 2 desktop/web profiles allocate and may throw; use Skelly Signal for bounded audio processing.

## Crypt and Relic

A Crypt is a separate declaration-only source unit. Import using `relic vitality seal <SHA256>`. The caller must provide an explicit source resolver (CLI `--relic-root`). The linker verifies exact bytes before parsing, restricts dependency depth/count/size, rejects conflicting identities and path traversal, and emits hash provenance. Declarations share the existing symbol namespace; no implicit package downloads or external execution. Pinning detects unexpected content changes but does not authenticate an author; signed registry and key trust remain future work. The local directory is trusted input. Encrypted single-file Codex 2 works; authenticated imports currently fail closed unless an authorized resolver is separately integrated. A sealed native soul does not print uncaught error messages; the JavaScript caller can still receive a thrown error. This is not a sandbox.
