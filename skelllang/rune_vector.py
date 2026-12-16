"""Two-lane numeric Rune backend with SSE2 and an exact scalar fallback.

Only straight-line number functions (including calls to earlier numeric functions)
are accepted. No speculative evaluation of branches, truth values or division.
Both output lanes remain unchanged on failure. No allocations or exceptions.
"""
from . import SkellLangError
from .codex import symbol

OPS={"add":"+","sub":"-","mul":"*"}
INTRINSICS={"add":"_mm_add_pd","sub":"_mm_sub_pd","mul":"_mm_mul_pd"}

def emit(module):
    def supported(e):
        if e.kind!="number" or e.op not in ("const","local","call","neg","abs",*OPS):
            raise SkellLangError("vector target requires straight-line numeric add/sub/mul/abs/neg kernels")
        for a in e.args: supported(a)
    for f in module.functions:
        if f.result!="number" or any(t!="number" for _,t in f.inputs):
            raise SkellLangError("vector target requires number inputs and result")
        for _,e in f.locals: supported(e)
        supported(f.returns)
    lines=["// Generated Rune vector: two independent IEEE binary64 lanes.",
           "#pragma once","#include <array>","#include <cmath>","#include <limits>",
           "#if !defined(SKELLY_RUNE_SCALAR) && (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))",
           "#include <emmintrin.h>","#define SKELLY_RUNE_VECTOR_SSE2 1",
           "#else","#define SKELLY_RUNE_VECTOR_SSE2 0","#endif",
           "namespace skelly_rune_vector {","using Pair = std::array<double, 2>;",
           "inline constexpr bool accelerated = SKELLY_RUNE_VECTOR_SSE2 != 0;",
           "namespace detail {","#if SKELLY_RUNE_VECTOR_SSE2",
           "using Vec = __m128d;",
           "inline Vec load(const Pair& p) noexcept { return _mm_loadu_pd(p.data()); }",
           "inline Pair save(Vec v) noexcept { Pair p{}; _mm_storeu_pd(p.data(),v); return p; }",
           "inline Vec splat(double x) noexcept { return _mm_set1_pd(x); }",
           "inline Vec neg(Vec v) noexcept { return _mm_xor_pd(v,splat(-0.0)); }",
           "inline Vec abs(Vec v) noexcept { return _mm_andnot_pd(splat(-0.0),v); }",
           "inline bool finite(Vec v) noexcept { return _mm_movemask_pd(_mm_cmple_pd(abs(v),splat(std::numeric_limits<double>::max()))) == 3; }"]
    for op,intr in INTRINSICS.items():
        lines.append(f"inline Vec {op}(Vec a,Vec b) noexcept {{ return {intr}(a,b); }}")
    lines += ["#else","using Vec = Pair;",
              "inline Vec load(const Pair& p) noexcept { return p; }",
              "inline Pair save(Vec v) noexcept { return v; }",
              "inline Vec splat(double x) noexcept { return {x,x}; }",
              "inline Vec neg(Vec v) noexcept { return {-v[0],-v[1]}; }",
              "inline Vec abs(Vec v) noexcept { return {std::abs(v[0]),std::abs(v[1])}; }",
              "inline bool finite(Vec v) noexcept { return std::isfinite(v[0]) && std::isfinite(v[1]); }"]
    for op,sign in OPS.items():
        lines.append(f"inline Vec {op}(Vec a,Vec b) noexcept {{ return {{a[0]{sign}b[0],a[1]{sign}b[1]}}; }}")
    lines+=["#endif"]
    for f in module.functions:
        args=", ".join("Vec "+symbol(k) for k,_ in f.inputs)
        lines.append("inline Vec impl_"+symbol(f.name)+"(bool& ok"+(", "+args if args else "")+") noexcept {")
        lines.append("    if (!ok) return splat(0.0);")
        for k,_ in f.inputs:
            lines.append("    if (!finite("+symbol(k)+")) { ok=false; return splat(0.0); }")
        counter=0
        def expr(e):
            nonlocal counter
            if e.op=="const": return "splat("+repr(e.value)+")"
            if e.op=="local": return symbol(e.value)
            a=[expr(x) for x in e.args]
            counter+=1
            n="v_"+str(counter)
            if e.op=="call":
                value="impl_"+symbol(e.value)+"(ok"+(", "+", ".join(a) if a else "")+")"
            else:
                value=e.op+"("+", ".join(a)+")"
            lines.append("    const Vec "+n+" = "+value+";")
            lines.append("    if (!ok || !finite("+n+")) { ok=false; return splat(0.0); }")
            return n
        for k,e in f.locals:
            a=expr(e)
            lines.append("    [[maybe_unused]] const Vec "+symbol(k)+" = "+a+";")
        a=expr(f.returns)
        lines.extend(["    return "+a+";","}"])
    lines.append("} // namespace detail")
    for key in module.exports:
        f=next(f for f in module.functions if f.name==key)
        args=["const Pair& "+symbol(k) for k,_ in f.inputs]+["Pair& output"]
        values=", ".join("detail::load("+symbol(k)+")" for k,_ in f.inputs)
        lines.extend(["inline bool "+symbol(key)+"("+", ".join(args)+") noexcept {",
                      "    bool ok=true;",
                      "    const auto result=detail::impl_"+symbol(key)+"(ok"+(", "+values if values else "")+");",
                      "    if (!ok) return false;",
                      "    output=detail::save(result); return true;","}"])
    return "\n".join(lines+["} // namespace skelly_rune_vector","#undef SKELLY_RUNE_VECTOR_SSE2",""])
