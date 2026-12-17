# R17 — mixed-ISA lowering correction
R16 parent fa51c8feb98af533c60c1fb341765bc8ac3e4553; CI 49795476399 passed.
Reproduced Clang 17 Cannot select X86ISD::CMPM v4i1 using actual R15 CLI artifact
16998305542, SHA256 d5400efaedf670276451a831c8f8b6a9e55f16f181e2ae7d34a00d9e66730835.
Original IR failed at -march=x86-64-v3. Prefer-vector-width=512 alone failed.
Adding AVX-512VL (without DQ/BW/CD) resolved lowering at baseline and v3.
Disassembly confirmed zmm operations. The actual authoritative native emitter
now declares +avx,+avx2,+avx512f,+avx512vl on its explicit _avx512 symbol.
Compatibility: this experimental opt-in variant requires VL as well as F;
caller must check OS-enabled AVX/AVX2/F/VL and all global target requirements.
Do not call it on F-only CPUs; use generic/AVX2 as appropriate. No default ABI change.
New CTest gate fails on old CLI and passed 276 bitwise cases locally using the
old CLI plus an explicitly labeled one-attribute emitted-IR diagnostic wrapper.
That is NOT a rebuilt patched compiler. Exact source rebuild and CI gate pending.
No automatic dispatcher, universal throughput claim, production plugin migration
or arbitrary binary semantic recovery. Keep draft.
