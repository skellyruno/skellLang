# Linked Rune 2 programs

Run these commands from the repository root with the standalone compiler.

```
skell check examples/collections/main.skell --module examples/collections/math.skell
skell compile examples/collections/main.skell mix.wasm --module examples/collections/math.skell
skell compile examples/collections/main.skell mix.ll --module examples/collections/math.skell
```

Append up to eight plaintext .skell dependencies, prerequisites first, after
all other options. This also works for build and for the math input of web
--wasm. Each file is a complete module. Each can call recipes revealed by
earlier files. The final artifact exposes only the root reveal list. Private
recipes remain callable within their defining module. All recipe names must
be unique across the link, including private names. There is no implicit
filesystem search. Missing, cyclic or forward references fail resolution.
The combined sources share 32 KiB and 32 recipes. The compiler still
checks every input even if optimization removes a recipe.

## Fixed collections

```
skell recipe mix with x as number yields number
skell let values as numbers = [x, combine(x, 3), x*x]
skell return values[1]+values[2]-values[0]
skell end
```

The native compiler gives each element a local slot. Initializers run once
in order before the name becomes visible, so an unused element can still
trap. Use canonical zero-based integer indices such as values[0]. Variables,
negative indices, leading zeros and out-of-range accesses are rejected.
A literal is nonempty, at most 512 characters and shares the existing
32-slot local budget. Elements are immutable numbers with recipe-local
lifetime. No heap, mutable references or array ABI are needed. These
extensions currently require the native driver. The Python frontend does
not yet accept collection declarations or link dependencies.

## Bootstrap scanner

Compile examples/RuneLexer.skell and call scan(mode, current, ahead)
with integer byte codes and -1 at EOF. Start with mode 0. Positive results
consume the current byte and supply the next mode. Zero ends a token
without consuming the current byte. Emit the span unless the last mode
was 6 (whitespace), reset to 0 and retry the byte. A negative result
rejects the stream. At EOF stop after finishing the last token. Keep
the 128-token limit in the host. See tests/native/bootstrap.cpp for
the driver and differential tests. The compiler still uses its native
lexer. The SkellLang scanner covers expression tokens, including indexed
identifiers, and leaves statement parsing and buffer management to the host.

## Runtime and web

Direct recursive dispatch on the executing pool now throws a logic error
before taking the submission mutex. Avoid cyclic waits between separate
pools. Generated websites skip redundant state writes and repeat calculations
when the source value changes. Tests cover repeated inputs, traps and reset.

## Local compiler benchmark

Against 13bebc5, benchmarks/incremental.cpp on Windows x64 Ryzen 5 3450U,
MSVC 19.51 /O2 /fp:strict, with 30 parsed recipes and four jobs, measured
1183.5 to 697.7 microseconds uncached and 100.8 to 99.55 microseconds
warm. Six runs per build in ABBA order, median of run medians, 101 emissions
per mode per run. Every output matched serial IR within its build. The
uncached path now generates proven bodies and bulk kernels in independent
worker slots after ordered range proofs. Treat warm timing as inconclusive.
These figures exclude parsing, process launch, linking and execution.
