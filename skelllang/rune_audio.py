"""Proof-restricted audio-f32 block specialization.

Unlike Rune's default binary64 checked expression contract, this opt-in host ABI
implements the native float32 gain contract: nonfinite input samples become +0,
finite factor required, IEEE multiplication (including overflow), in-place
blocks. No widening/narrowing or generic runtime expression evaluation.
"""
from . import SkellLangError
from .codex import symbol

def emit(module):
    # This lowering is only valid for exactly one f32 multiply of the sample
    # and scalar factor. Reject any additional computation or hidden trap.
    for f in module.functions:
        if (f.result!="number" or len(f.inputs)!=2 or f.locals or
            tuple(t for _,t in f.inputs)!=("number","number") or
            f.returns.op!="mul" or
            len(f.returns.args)!=2 or
            any(a.op!="local" or a.kind!="number" for a in f.returns.args) or
            {a.value for a in f.returns.args}!={k for k,_ in f.inputs}):
            raise SkellLangError("audio-f32 requires an exact two-input numeric gain multiply")
    lines=["// Generated Rune audio-f32 gain specialization.",
           "#pragma once","#include <cmath>","#include <cstddef>","#include <limits>",
           "#if !defined(SKELLY_RUNE_SCALAR) && (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))",
           "#include <emmintrin.h>","#define SKELLY_AUDIO_SSE2 1","#else","#define SKELLY_AUDIO_SSE2 0","#endif",
           "namespace skelly_rune_audio {",
           "static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);",
           "inline constexpr bool accelerated = SKELLY_AUDIO_SSE2 != 0;"]
    for name in module.exports:
        lines += [
            "inline bool "+symbol(name)+"(float* samples,std::size_t frames,float factor) noexcept {",
            "    if (!std::isfinite(factor) || (!samples && frames)) return false;",
            "    std::size_t i=0;",
            "#if SKELLY_AUDIO_SSE2",
            "    const __m128 gain=_mm_set1_ps(factor);",
            "    const __m128 limit=_mm_set1_ps(std::numeric_limits<float>::max());",
            "    const __m128 sign=_mm_set1_ps(-0.0f);",
            "    for(;frames-i>=4;i+=4){",
            "        const __m128 input=_mm_loadu_ps(samples+i);",
            "        const __m128 finite=_mm_cmple_ps(_mm_andnot_ps(sign,input),limit);",
            "        _mm_storeu_ps(samples+i,_mm_mul_ps(_mm_and_ps(input,finite),gain));",
            "    }",
            "#endif",
            "    for(;i<frames;++i) samples[i]=(std::isfinite(samples[i])?samples[i]:0.0f)*factor;",
            "    return true;",
            "}"]
    return "\n".join(lines+["} // namespace skelly_rune_audio","#undef SKELLY_AUDIO_SSE2",""])
