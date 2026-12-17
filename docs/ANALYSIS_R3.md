# SkellLang analysis consolidation — R3 DEV

Base: SkellLang PR #8 at ad547fd03ad59106eedc389f83d6ea6df3800035.
R2 CI run 49773355353 completed successfully. Original private decompiler
checkpoint 3355597835d1d00af58b62f4af292db4d3030e35 remains unchanged.

## Scope
- Single immutable PE snapshot, original PE section reader reused. ELF32/64
  little/big-endian bounded header/table-range inventory. Extended ELF numbering
  unsupported. Other formats remain header candidates only.
- Reconcile three reported aggregate PE metadata fields against a fresh
  observation; matching source digest alone never proves report semantics.
- Create-only content-addressed evidence archive; fresh observation required,
  archive corruption refused. It is not a trusted computation cache. Use a
  trusted local directory; concurrent/adversarial filesystem mutation is not
  qualified.
- Owned native-control manifest v1/v2 round-trip via existing compiler parser,
  strict field checks and compile-output equality tests. Not machine-code lifting.
- RFC 5869 known-answer and independent HMAC derivation check; test-only public
  synthetic envelope values and single-bit corruption rejection. No real keys,
  protection bypass, or private data. Full cipher tests pending exact-commit CI.

## Local evidence
25/25 R2 + R3 inventory/report/ELF/archive unit tests passed. Standalone
RFC 5869 case 1 passed against installed cryptography 46.0.4. Full native
control and SkellCipher integration tests authored, syntax checked, not locally
executed because repository checkout is unavailable (GitHub DNS failure).
Existing owned PE fixture matched two sections, one executable section
(objdump independent section check); ELF64 relocatable C object matched
readelf header (x86-64, little-endian, nine sections, zero program headers).
Separately compiled owned C arithmetic fixture matched 4096 independent
Python expected values, not decompiled code or a native SKL round-trip.

AMD EPYC 9V74, Python 3.13, 21 paired warm-cache trials with a 16 MiB zero
overlay on owned 2048-byte PE. Initial median R2 composed 37.595701 ms vs
R3 21.043901 ms, CPU 37.586156 vs 21.033472 ms. Reproducible script replay
34.139256 vs 17.091197 ms wall, CPU 34.126299 vs 17.080446 ms. Exact five
compared fields match on every replay. No competitor or decompilation speed
claim; timings vary. Source hashes of local modified modules/tests/benchmark
matched remote blobs. Prior REA/Craft Anything/Ghidra/Reccmp research not
repeated; private reports not transferred.

## Reproduce (full SkellLang checkout)
python -m unittest discover -s tests -v
python -m skelllang.analysis_evidence OWNED_PE
python -m skelllang.analysis_evidence OWNED_PE --report ORIGINAL_INVENTORY_JSON --archive TRUSTED_LOCAL_DIR
PYTHONPATH=. python benchmarks/analysis_inventory.py OWNED_PE

## Remaining
Full migration, native typed machine-code lifting, independent functional
recovery and compiler machine-code roundtrip, comparative decompiler benchmarks,
hardware-specific execution, SkellMind semantic reasoning, validated persistent
compute cache, full cryptographic vector corpus and external review remain open.
Use only owned or explicitly authorized fixtures. RFC 5869:
https://www.rfc-editor.org/rfc/rfc5869 ; Wycheproof:
https://github.com/C2SP/wycheproof (reviewed, not imported or run).
Do not merge unverified work or remove original repository.
