"""Fused, straight-line float32 block compiler.

Explicit audio ABI, not Rune's checked binary64 semantics. Nonfinite samples
and results become +0; finite scalar parameters are required before any write.
Intermediate arithmetic uses ordinary IEEE float32, no FMA/reassociation.
"""
import struct
import json
from dataclasses import asdict
from . import SkellLangError
from .codex import symbol

OPS={"add":"+","sub":"-","mul":"*"}
def literal(value):
    v=struct.unpack("!f",struct.pack("!f",value))[0]
    return repr(v)+"f"

def validate_module(module):
    def validate(e):
        if e.kind!="number" or e.op not in ("const","local","call","neg","abs",*OPS):
            raise SkellLangError("Magic requires straight-line numeric add/sub/mul/abs/neg")
        for a in e.args:validate(a)
    for f in module.functions:
        if f.result!="number" or not f.inputs or any(t!="number" for _,t in f.inputs):
            raise SkellLangError("Magic requires at least one numeric input and numeric result")
        for _,e in f.locals:validate(e)
        validate(f.returns)
    return module

def manifest(module):
    validate_module(module)
    exports=[]
    for name in module.exports:
        f=next(f for f in module.functions if f.name==name)
        exports.append({"name":name,"buffer":f.inputs[0][0],
                        "scalar_parameters":[k for k,_ in f.inputs[1:]],
                        "abi":"in-place-f32","nonfinite_input":"zero","nonfinite_output":"zero"})
    return json.dumps({"schema":"skelly-magic-ir-1","lane_widths":[1,4,8],
                       "fp_contract":"no-contraction","exports":exports,
                       "module":asdict(module)},indent=2,sort_keys=True,allow_nan=False)+"\n"

def emit(module):
    validate_module(module)
    lines=["// Generated Skell Magic: fused float32 block kernels",
           "#pragma once","#include <cmath>","#include <cstddef>","#include <limits>",
           "#if !defined(SKELLY_RUNE_SCALAR) && defined(__AVX2__)",
           "#include <immintrin.h>","#define SKELLY_MAGIC_LANES 8",
           "#elif !defined(SKELLY_RUNE_SCALAR) && (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))",
           "#include <emmintrin.h>","#define SKELLY_MAGIC_LANES 4","#else","#define SKELLY_MAGIC_LANES 1","#endif",
           "namespace skelly_magic {",
           "static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);",
           "inline constexpr std::size_t lanes=SKELLY_MAGIC_LANES;",
           "inline constexpr bool accelerated=lanes>1;",
           "namespace detail {","struct Scalar {","    using V=float;",
           "    static V splat(float x) noexcept {return x;}",
           "    static V clean(V x) noexcept {return std::isfinite(x)?x:0.f;}",
           "    static V neg(V x) noexcept {return -x;}",
           "    static V abs(V x) noexcept {return std::abs(x);}"]
    for op,sign in OPS.items():lines.append(f"    static V {op}(V a,V b) noexcept {{return a{sign}b;}}")
    lines+=["};","#if SKELLY_MAGIC_LANES == 8","struct Simd {","    using V=__m256;",
            "    static V load(const float* x) noexcept {return _mm256_loadu_ps(x);}",
            "    static void store(float* x,V v) noexcept {_mm256_storeu_ps(x,v);}",
            "    static V splat(float x) noexcept {return _mm256_set1_ps(x);}",
            "    static V abs(V x) noexcept {return _mm256_andnot_ps(splat(-0.f),x);}",
            "    static V neg(V x) noexcept {return _mm256_xor_ps(splat(-0.f),x);}",
            "    static V clean(V x) noexcept {return _mm256_and_ps(x,_mm256_cmp_ps(abs(x),splat(std::numeric_limits<float>::max()),_CMP_LE_OQ));}"]
    for op in OPS:lines.append(f"    static V {op}(V a,V b) noexcept {{return _mm256_{op}_ps(a,b);}}")
    lines+=["};","#elif SKELLY_MAGIC_LANES == 4","struct Simd {","    using V=__m128;",
            "    static V load(const float* x) noexcept {return _mm_loadu_ps(x);}",
            "    static void store(float* x,V v) noexcept {_mm_storeu_ps(x,v);}",
            "    static V splat(float x) noexcept {return _mm_set1_ps(x);}",
            "    static V abs(V x) noexcept {return _mm_andnot_ps(splat(-0.f),x);}",
            "    static V neg(V x) noexcept {return _mm_xor_ps(splat(-0.f),x);}",
            "    static V clean(V x) noexcept {return _mm_and_ps(x,_mm_cmple_ps(abs(x),splat(std::numeric_limits<float>::max())));}"]
    for op in OPS:lines.append(f"    static V {op}(V a,V b) noexcept {{return _mm_{op}_ps(a,b);}}")
    lines+=["};","#endif"]
    def expr(e):
        if e.op=="const":return "O::splat("+literal(e.value)+")"
        if e.op=="local":return symbol(e.value)
        args=", ".join(expr(a) for a in e.args)
        if e.op=="call":return "impl_"+symbol(e.value)+"<O>("+args+")"
        return "O::"+e.op+"("+args+")"
    for f in module.functions:
        args=", ".join("[[maybe_unused]] typename O::V "+symbol(k) for k,_ in f.inputs)
        lines.append("template<class O> inline typename O::V impl_"+symbol(f.name)+"("+args+") noexcept {")
        for k,e in f.locals:lines.append("    [[maybe_unused]] const auto "+symbol(k)+" = "+expr(e)+";")
        lines.extend(["    return "+expr(f.returns)+";","}"])
    lines.append("} // namespace detail")
    for name in module.exports:
        f=next(f for f in module.functions if f.name==name)
        rest=[symbol(k) for k,_ in f.inputs[1:]]
        args=["float* samples","std::size_t frames"]+["float "+k for k in rest]
        lines.append("inline bool "+symbol(name)+"("+", ".join(args)+") noexcept {")
        invalid=["(!samples && frames)"]+["!std::isfinite("+k+")" for k in rest]
        lines+=["    if ("+" || ".join(invalid)+") return false;",
                "    std::size_t i=0;","#if SKELLY_MAGIC_LANES > 1","    using O=detail::Simd;"]
        for j,k in enumerate(rest):lines.append(f"    const auto p{j}=O::splat({k});")
        vecargs=", ".join(["O::clean(O::load(samples+i))"]+[f"p{j}" for j in range(len(rest))])
        lines+=["    for(;frames-i>=lanes;i+=lanes){",
                "        const auto v=detail::impl_"+symbol(name)+"<O>("+vecargs+");",
                "        O::store(samples+i,O::clean(v));","    }","#endif",
                "    using S=detail::Scalar;"]
        scalarargs=", ".join(["S::clean(samples[i])"]+rest)
        lines+=["    for(;i<frames;++i) samples[i]=S::clean(detail::impl_"+symbol(name)+"<S>("+scalarargs+"));",
                "    return true;","}"]
    return "\n".join(lines+["} // namespace skelly_magic","#undef SKELLY_MAGIC_LANES",""])
