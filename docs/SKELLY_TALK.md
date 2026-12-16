# Skelly Talk 1 — speak the instrument

Skelly Talk is the readable SkellLang authoring front end, not a replacement for the stable native compiler contracts. It intentionally uses one sentence per control, no braces or semicolons, and real audio vocabulary. The compiler remains strict, deterministic and statically validated.

```text
skelly talk 1 native
dial drive as "Drive" from 0 to 100 wake 20 seal 101 unit "%"
switch bypass as "Bypass" wake off seal 102 host bypass
meter peak as "Output Peak" from 0 to 1 wake 0 seal 103
choose mode as "Mode" wake "Classic" seal 104 options "Classic" "Crystal"
```

- **dial**: continuous parameter; **wake**: default; **seal**: immutable numeric host ID; **as**: display label. Optional **unit**, **bend** (normalized power mapping), **steps** (host-visible normalized steps), or **snap** (physical interval; not combined with steps). Native snap emits a separate constant for the adapter to consume. A C# title is permitted.
- **switch**: on/off. **host bypass** marks host bypass.
- **meter**: read-only continuous control.
- **choose**: ordered named choices; options must be last. Emits the native control and a C++ string table; the adapter must consume the labels before claiming host presentation support.
- **sweep**: existing exponential physical-frequency mapping in legacy mode.
- Legacy **dial** uses **snap** for physical quantization and optional **center** for the original skew centre. This deliberately distinguishes physical interval and host steps.

`python -m skelllang.talk example.skell output.inc` compiles. `--check --against previous.skell` rejects changes to existing host contracts; `--lower` emits canonical declarations only when no choice labels or physical snap metadata would be lost; otherwise it refuses. Full C++ output retains those metadata.

For migrations, keep canonical files as immutable regression references. The compiler emits identical C++ for equivalent native/legacy declarations without choices. It never overwrites files and refuses encrypted plaintext inputs. No arbitrary expressions, DSP execution, general-purpose code or UI rendering are implemented by this front end. SkellCipher support for this new dialect requires explicit separately audited integration.
