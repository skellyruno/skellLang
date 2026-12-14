# SkellLang handoff — 2026-12-14 🩻

Continue on feat/legacy-native-controls-20261212, [draft PR 7](https://github.com/skellyruno/skellLang/pull/7).
Fetch the live head before edits. Read AGENTS.md and SkellWorld/AGENTS.md.
Keep main untouched. The latest fully CI-qualified checkpoint is
e01de8f2f3b7ca570417a78fe9747f8190a16506 ([7/7 jobs](https://github.com/skellyruno/skellLang/actions/runs/49228725048)).
First check the new head's Actions run, especially the new software Vulkan
qualification, before treating the final batch optimization as cross-platform verified.

## Shipped on the draft branch

See [native packages](docs/NATIVE_PACKAGES.md) for examples and limits and
[linked programs](docs/LINKED_RUNE.md) for the previous milestone.
The native compiler now supports eager immutable local records, number/truth
generic specialization, local manifests and signature checks, JSON inspect,
WASM debug names, a generated loopback Node service and adaptive browser batches.
Stage two used the SkellLang scanner to reproduce its own LLVM and a linked
example byte-for-byte. The rest of the compiler still uses C++.

The latest change moves the CPU map loop inside WASM with private growable
memory capped at 8 MiB. It returns owned copies and preserves checked traps.
Windows Release CTest passed 5/5 and check_batch_module.mjs passed on this
change. The previous checkpoint passed local Python 168/173 with five platform
skips, Credential Manager recovery, five Forge parity cases and Chrome service
interactions at 360 and 1280 pixels. Chrome exposed no GPU adapter.
Local wgpu installation failed DNS resolution. A separate loopback timing
attempt got EACCES, so no HTTP latency claim. Service correctness tests passed.

## Reproduce and continue

Compile examples/SkellyComputeMath.skell to a fresh .mjs with each compiler.
Run node benchmarks/owned_batch.mjs OLD.mjs NEW.mjs. Windows Ryzen 5 3450U,
Node 24.22.1, median of 21 after three warmups, validated checked square.
For 1048576 doubles JS / e01de8f / final CPU batch took 8.84 / 54.43 / 6.44 ms.
For 1024 doubles the same order took 0.0345 / 0.0833 / 0.0498 ms.
These timings exclude startup and do not measure GPU performance.

Next verify final CI, then hardware WebGPU parity, loss recovery and crossover.
Extend dynamic ownership and strings into Rune proper (currently host batches
and service records), expand generic constraints and dependency versioning,
move the scanner driver and parser into Rune, and add stepping and source maps.
The generated server is local development only. Authentication, durable storage,
security review, full self-hosting and production release approval remain open.

## Follow-up after the a3b4a33 checkpoint

The exact checkpoint passed all seven jobs: https://github.com/skellyruno/skellLang/actions/runs/49229489896, including software Vulkan WGSL parity. The follow-up adds proven binary64 SIMD pairs to owned WASM batches, scalar deoptimization and portable instantiation fallback; WebGPU device-loss and rejected-pipeline recovery tests. New revision must pass CI before qualification. No change to approved audio, source compatibility, or production branch. No measured improvement claimed for this follow-up until benchmarks finish.
