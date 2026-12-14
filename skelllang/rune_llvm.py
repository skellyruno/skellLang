"""Direct LLVM SSA emitter for opt-in ordered binary64 Rune kernels.

This is not the checked Rune number ABI: IEEE values propagate as in
kernel-f64. No C++ intermediate, fast-math, JIT or executable-memory manager.
"""
import struct
from . import SkellLangError
from .codex import symbol
from .rune_ir import verify

OPS = {"add": "fadd", "sub": "fsub", "mul": "fmul", "div": "fdiv"}


def emit(module):
    verify(module)
    lines = ["; SkellLang ordered binary64 LLVM IR",
             "declare double @llvm.fabs.f64(double)", ""]
    for f in module.functions:
        if f.result != "number" or any(t != "number" for _, t in f.inputs):
            raise SkellLangError("LLVM ordered kernel requires numeric inputs and output")
        scope = {key: "%a" + str(i) for i, (key, _) in enumerate(f.inputs)}
        params = ", ".join("double " + v for v in scope.values())
        linkage = "" if f.name in module.exports else "internal "
        lines.extend(["define " + linkage + "double @" + symbol(f.name) + "(" + params + ") {", "entry:"])
        counter = 0

        def instruction(rhs):
            nonlocal counter
            dest = "%v" + str(counter)
            counter += 1
            lines.append("  " + dest + " = " + rhs)
            return dest

        def expr(e):
            if e.kind != "number":
                raise SkellLangError("LLVM ordered kernel requires numeric expressions")
            if e.op == "const":
                return "0x" + struct.pack(">d", e.value).hex().upper()
            if e.op == "local":
                return scope[e.value]
            if e.op not in OPS and e.op not in ("neg", "abs", "call"):
                raise SkellLangError("Unsupported LLVM ordered operation")
            a = [expr(x) for x in e.args]
            if e.op in OPS:
                return instruction(OPS[e.op] + " double " + ", ".join(a))
            if e.op == "neg":
                return instruction("fneg double " + a[0])
            if e.op == "abs":
                return instruction("call double @llvm.fabs.f64(double " + a[0] + ")")
            return instruction("call double @" + symbol(e.value) + "(" +
                               ", ".join("double " + x for x in a) + ")")

        for key, value in f.locals:
            scope[key] = expr(value)
        result = expr(f.returns)
        lines.extend(["  ret double " + result, "}", ""])
    return "\n".join(lines)
