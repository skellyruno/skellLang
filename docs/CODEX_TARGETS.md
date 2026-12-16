# Codex target profiles

The same typed Skelly Codex source can now compile to native C++17 or a JavaScript ES module. Both use the same parser and type checker; no Python or source evaluation at runtime.

```text
skell repeat 3
    skell carve hero.health = strike(hero.health, 15)
skell end
skell when hero.health > 0 and hero.active
    skell print hero.name + " LIVES"
skell otherwise
    skell print "SIGNAL LOST"
skell end
```

`skell set` updates an existing primitive with the same type. Local declarations are scoped to a block. Repeats are bounded by a literal count, cannot nest, and may not declare new functions or skeletons. Functions remain typed leaves. Unicode scalar string literals are supported under a fixed validation policy that rejects controls, surrogates, noncharacters and listed invisible directional/format controls; identifiers remain ASCII. The policy is independent of the Python Unicode database version. C++ emits exact UTF-8 bytes, JavaScript emits escaped text. Numeric formatting across targets is not standardized yet.

`python -m skelllang.codex examples/CodexGame.skell game.cpp` emits native C++.

`python -m skelllang.codex examples/CodexGame.skell game.mjs --target web` emits a standalone module that exports `awaken(print)`. Pass a function for output; it is not a DOM or game engine. The Node regression executes identical source semantics. Browser DOM, rendering, events, mobile and game APIs, packages, modules and WASM are not implemented yet. Never embed generated source into HTML script text; load it as a separate module. Do not put secrets or proprietary server logic in browser downloads.
