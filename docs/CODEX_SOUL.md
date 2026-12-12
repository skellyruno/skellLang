# Codex 2 — Flesh, Skeleton, Soul

Codex 1 remains supported. Codex 2 adds a typed semantic layer over the same expression checker and C++/JavaScript backends. No extra runtime interpreter. See examples/CodexSoul.skell.

- Flesh: basic primitive values, functions, branches, bounded loops, print.
- Skeleton: a typed record with named bones, private-to-the-language pulse methods, sigil contracts checked at compile time, synchronous typed echoes delivered to a matching pulse. A contract is not runtime access control.
- Soul: an explicit entry body with console or sealed capability. Sealed forbids print in source; this is a language check, not an OS sandbox. `seal name = value` is immutable.
- Vessel: affine ownership of a skeleton. Native uses unique_ptr/move/reset; JS uses explicit reference invalidation. No copying or aliasing through the source language. Transfer/bury retire the old name permanently, including in later statements. Lifetime transitions are restricted to the top-level soul, so no uncertain branch ownership. JS reclamation is garbage-collected, not deterministic.
- Fracture: explicit text error; `skell attempt` / `mend fracture` catches only the language's explicit fracture, not unrelated runtime exceptions. No arbitrary native exceptions are swallowed. Echo delivery is synchronous, not a thread or queue.

Compile with `python -m skelllang.codex examples/CodexSoul.skell Soul.cpp` or `--target web` with an .mjs destination. Encrypted Codex compilation accepts version 2 through the existing authenticated path. Generated C++ and JS contain source-derived details; keep private output protected.

Remaining: general-purpose module and package linking (crypt/relic), richer data types, generic contracts, typed return values from pulses, advanced ownership across control flow, native concurrent phantoms, FFI, real-time profile verification, OS capability isolation and browser integration. No claim of production security, full memory safety, performance gain or uncrackability. Codex 2 desktop/web profiles allocate and may throw; use Skelly Signal for bounded audio processing.
