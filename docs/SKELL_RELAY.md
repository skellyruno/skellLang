# Skell Relay 1 — experimental AI interoperability

Relay is an optional data-only JSON profile, independent of SkellLang source syntax and SkellCipher source-file encryption. It is easy for LLMs and conventional tools to generate and validate. Its messages are untrusted data, never instructions granting privileges.

Example:
```json
{"v":1,"kind":"request","id":"m1","reply_to":null,"operation":"audio.analyze","payload":{"frames":512}}
```

Kinds: request, result, error, event. Results/errors require a reply reference; requests/events require null. IDs, operations and payload keys are bounded ASCII identifiers. Payloads allow null, booleans, signed safe-range JSON integers, UTF-8 strings, arrays and objects, with size/depth limits. Fractional values can be exchanged as decimal strings under an application schema. The wire is ordinary UTF-8 JSON, not a claim of RFC 8785 canonicalization. Reject duplicates and unknown top-level fields. No automatic tool execution or parsing of source code.

## Pairwise PSK prototype

Install the existing cipher extra. The Python RelaySession library uses the existing cryptography provider's AES-256-GCM and HKDF-SHA256. Each message has a fresh random salt and nonce; key derivation and authenticated metadata bind the protocol version, externally provisioned fresh session ID and ordered endpoint identities. An encrypted 64-bit sequence prevents duplicates/reordering within an active session. Reject bad frames before advancing the receive counter. No plaintext fallback. No keys or real conversations in repository tests.

This is NOT a standardized transport protocol, production-ready cryptography, forward secrecy, post-quantum key exchange, persistent replay protection or a multi-party identity system. Both peers share the key and could impersonate one another. Metadata such as message length, network traffic and timing is not hidden. The endpoint must provision a dedicated random 256-bit key and fresh 32-byte session identifier over an already authenticated secure channel, create exactly one session per endpoint, and replace the session on reconnect/restart. Do not persist or clone the state, reuse session IDs, expose keys to models, or share a session across threads. Python cannot guarantee memory zeroization. Use test data only until independent review.

## Production architecture

Prefer reviewed standardized transports rather than expanding the custom PSK framing into production key exchange. Evaluate RFC 9180 HPKE for public-key envelopes, RFC 9420 MLS for authenticated group sessions, and NIST FIPS 203 ML-KEM (with an independently reviewed hybrid protocol and approved combiner where appropriate). Require identity verification, authorization allowlists, resource/time budgets, prompt-injection resistance, authenticated negotiation, revocation, forward secrecy, key rotation and verified recovery. Separate tool execution policy from decoding and encryption. Never silently downgrade or fall back to plaintext. No unbreakable or FIPS-validated product claim.

No audio callback, DSP compiler, plugin identity, existing SkellCipher format or key vault changes in this milestone.

Aggregate validation limits input to 2048 payload values and 16 KiB of combined UTF-8 text/key bytes before serialization, in addition to the final serialized message cap. Shared nested Python containers cannot amplify into unbounded serialization work. Deeply nested and repeated structures have regression tests.
