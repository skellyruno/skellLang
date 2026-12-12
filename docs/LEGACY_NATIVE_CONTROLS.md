# Legacy native control declarations v1

Opt-in compiler for existing plugin contracts that distinguish physical quantization from host-visible step count. It emits exact decimal C++ float literals and explicit IDs, including reserved bypass IDs. No v1/v2 output changes. It does not change existing runtime mappings or implement a new DSP compiler.

`parameter KEY ID TITLE UNIT MIN MAX INTERVAL DEFAULT CENTRE MAPPING HOST_STEPS FLAGS`

Supported mappings: linear physical interval; skewed with legacy centre and physical interval; exponential frequency; binary toggle. For the first three, host steps must be zero (legacy continuous host presentation); toggle has one. Flags automate/bypass. Enumerated choice labels and separate string/state contracts remain future work.

Build adapter must define LegacyControl, LegacyMapping, LegacyFlags and preserve its original arithmetic and presentation. Run binary metadata and audio/state parity before shipping. CLI never overwrites a destination; build systems should remove only their generated output before regenerating. No encrypted inputs accepted through this plaintext path.

Run `python -m skelllang.legacy_controls source.skell output.inc`; use `--check --against prior.skell` to reject breaking contract changes. New controls may append; existing physical mapping, keys, IDs, units and flags must remain stable.
