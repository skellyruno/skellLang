"""Explicit short-lived plaintext compiler session for multi-target builds.

No global cache, disk cache, automatic encrypted-source retention or tool execution.
The caller owns this object; close it when finished. Python cannot promise wiping
source-derived values from memory. Do not use for secret/encrypted source.
"""
from . import SkellLangError, rune_ir
from .rune import _emit_verified

ORDERED = frozenset(("kernel-f32","kernel-f64","kernel-f32x4","kernel-f32-array",
                     "kernel-llvm-f64","magic-f32","magic-ir"))
TARGETS = ORDERED | frozenset(("wasm","wasm-batch","wasm-simd","wasm-flash","wasm-simd-baseline","cpp","web","ir","realtime","vector","audio-f32"))


class RuneBuildSession:
    def __init__(self, source):
        self._module = rune_ir.verify(rune_ir.parse(source))
        self._optimized = None
        self._outputs = {}

    def compile(self, target="wasm", optimize=True):
        if self._module is None:
            raise SkellLangError("Compiler session closed")
        if type(target) is not str or target not in TARGETS or type(optimize) is not bool:
            raise SkellLangError("Invalid compiler target or optimization mode")
        key = (target, False if target in ORDERED else optimize)
        if key not in self._outputs:
            if optimize and target not in ORDERED and self._optimized is None:
                self._optimized = rune_ir.verify(rune_ir.optimize(self._module))
            result = _emit_verified(self._module,target,optimize,optimized=self._optimized)
            # Bound memory for unusually large generated outputs.
            if len(result) <= 262144:
                self._outputs[key] = result
            return result
        return self._outputs[key]

    def close(self):
        self._outputs.clear()
        self._module = self._optimized = None

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()
