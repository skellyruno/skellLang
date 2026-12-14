# Security and cryptology challenge curriculum

SkellCipher source v1 already uses AES-256-GCM and HKDF-SHA256 through the
cryptography provider. Keep the established envelope, authentication,
authorized key resolver, explicit encrypted compiler path and compatibility.
Do not introduce a new production cipher or claim security from obscurity,
benchmark speed, or passing tests. Source encryption is not a sandbox.

## Current qualification
- Public AES-256-GCM known-answer check; synthetic source-envelope bit
  mutation and truncation sweep; authenticated maximum source size.
- Reject oversized body before key resolution or cryptographic work.
- Existing rotation, recovery, wrong key, metadata, corruption and
  Windows Credential Manager gates remain.
- Header identifiers are untrusted until authentication; resolver must
  independently authorize candidate keys and limit expensive lookups.
- No private keys, real credentials, private source or real targets in
  security fixtures. Tests are local, authorized and reproducible.

## Next challenges
1. Cryptographic correctness: NIST public validation vectors, HKDF,
   AEAD, signature verification and protocol negative cases.
2. Cryptographic agility: vetted provider support for ML-KEM (FIPS 203),
   ML-DSA (FIPS 204), SLH-DSA (FIPS 205), explicit version negotiation
   and independent interoperability. Never silently downgrade.
3. Secure execution: least privilege, explicit capabilities, memory and
   CPU limits, isolated native execution; WASM isolation requires a
   restricted host and resource controls.
4. Authorized cryptanalysis: public research challenge vectors and
   deliberately weak synthetic ciphers; study mathematical assumptions,
   reproducibility, defensive fixes and responsible disclosure.
5. Side-channel testing: constant-time provider primitives, timing
   distribution and compiler inspection; statistical non-detection
   is not proof. Existing BigUInt is NOT secret-safe.
6. Security engineering: fuzz parser and encrypted formats, sanitizer
   coverage, supply-chain integrity, secret handling, independent audit.
7. Benchmarks: throughput, latency, memory and cold start using equivalent
   algorithms, key sizes and providers. Never weaken security for speed.

References:
- https://csrc.nist.gov/Projects/Post-Quantum-Cryptography
- https://csrc.nist.gov/pubs/fips/203/final
- https://csrc.nist.gov/pubs/fips/204/final
- https://csrc.nist.gov/pubs/fips/205/final

No post-quantum implementation or independent cryptographic audit is
claimed by this milestone.
