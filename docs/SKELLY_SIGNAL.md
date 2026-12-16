# Skelly Signal 1

A separate audio profile with the same sentence-based authoring style. It emits an unrolled C++17 engine, not a runtime script interpreter. The experimental operators are linear gain, rational softening, one-pole lowpass and input/output blend. These are first building blocks, not analog models.

Compile:
`python -m skelllang.signal examples/Nocturne.signal.skell examples/Nocturne.controls.skell Signal.inc`

The compiler accepts at most sixteen stages and checks continuous automated controls against operator-specific physical ranges. Configuration computes filter coefficients, rejects invalid values before publication, and resets state on rate change. Processing uses fixed arrays and double intermediates; no allocation, I/O, locks or exceptions. Invalid samples produce zero. No concurrent configure/process; caller owns synchronization. Parameter smoothing, SIMD optimization, host integration, actual audio quality and performance qualification remain pending.

Codex is a separate desktop profile and is not safe inside an audio callback. SkellCipher authenticated compilation now supports both Codex and Talk; Signal's two-source encrypted build integration is not yet implemented. This extends the existing AES-GCM envelope without changing its cryptography or introducing a proprietary cipher. Use authorized vault-backed keys and private build infrastructure. Generated C++ can contain private intellectual property; never publish it or log it automatically.
