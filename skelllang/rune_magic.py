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


class PlanLimit(Exception):
    pass

def schedule(module,export):
    """Ordered f32 DAG. CSE keys preserve operand order and signed zero."""
    functions={f.name:f for f in module.functions}
    nodes=[]
    index={}
    calls={}
    def intern(op,args=(),value=None,varying=False):
        key=(op,args,value)
        if key not in index:
            if len(nodes)>=8192:raise PlanLimit()
            index[key]=len(nodes)
            nodes.append((op,args,value,varying))
        return index[key]
    def invoke(f,values):
        key=(f.name,values)
        if key in calls:return calls[key]
        if len(calls)>=8192:raise PlanLimit()
        scope=dict(zip((k for k,_ in f.inputs),values))
        def visit(e):
            if e.op=="local":return scope[e.value]
            if e.op=="const":return intern("const",value=struct.pack("!d",e.value))
            args=tuple(visit(a) for a in e.args)
            if e.op=="call":return invoke(functions[e.value],args)
            return intern(e.op,args,varying=any(nodes[i][3] for i in args))
        for name,e in f.locals:scope[name]=visit(e)
        result=visit(f.returns)
        calls[key]=result
        return result
    f=functions[export]
    try:
        inputs=tuple(intern("input",value=i,varying=i==0) for i in range(len(f.inputs)))
        result=invoke(f,inputs)
    except (PlanLimit,RecursionError):
        return None
    live=set()
    stack=[result]
    while stack:
        i=stack.pop()
        if i not in live:
            live.add(i)
            stack.extend(nodes[i][1])
    return nodes,sorted(live),result

def plan_stats(plan):
    if plan is None:return {"mode":"reference-budget-fallback"}
    nodes,live,_=plan
    ops=[nodes[i] for i in live if nodes[i][0] not in ("input","const")]
    return {"mode":"scheduled","invariant_operations":sum(not n[3] for n in ops),
            "per_sample_operations":sum(n[3] for n in ops),"live_nodes":len(live)}

def emit_scheduled(f,plan):
    nodes,live,result=plan
    names=[symbol(k) for k,_ in f.inputs[1:]]
    invariant={}
    scalar={}
    vec={}
    lines=["    using S=detail::Scalar;"]
    def calculation(op,args,kind):
        return kind+"::"+op+"("+", ".join(args)+")"
    for i in live:
        op,args,value,varying=nodes[i]
        if varying:continue
        if op=="const":invariant[i]=literal(struct.unpack("!d",value)[0])
        elif op=="input":invariant[i]=names[value-1]
        else:
            name="magic_inv_"+str(i)
            lines.append("    const float "+name+" = "+calculation(op,[invariant[j] for j in args],"S")+";")
            invariant[i]=name
    lines+=["    std::size_t i=0;","#if SKELLY_MAGIC_LANES > 1","    using O=detail::Simd;"]
    # Broadcast only values consumed by varying nodes (or constant output).
    needed={j for i in live if nodes[i][3] for j in nodes[i][1] if not nodes[j][3]}
    if not nodes[result][3]:needed.add(result)
    for j in sorted(needed):
        name="magic_broadcast_"+str(j)
        lines.append("    const auto "+name+" = O::splat("+invariant[j]+");")
        vec[j]=name
    lines.append("    for(;frames-i>=lanes;i+=lanes){")
    for j in live:
        op,args,_,varying=nodes[j]
        if not varying:continue
        name="magic_v_"+str(j)
        value="O::clean(O::load(samples+i))" if op=="input" else calculation(op,[vec[k] for k in args],"O")
        lines.append("        const auto "+name+" = "+value+";")
        vec[j]=name
    lines+=["        O::store(samples+i,O::clean("+vec[result]+"));","    }","#endif","    for(;i<frames;++i){"]
    scalar.update(invariant)
    for j in live:
        op,args,_,varying=nodes[j]
        if not varying:continue
        name="magic_s_"+str(j)
        value="S::clean(samples[i])" if op=="input" else calculation(op,[scalar[k] for k in args],"S")
        lines.append("        const float "+name+" = "+value+";")
        scalar[j]=name
    lines+=["        samples[i]=S::clean("+scalar[result]+");","    }","    return true;","}"]
    return lines

def emit_prepared(f,plan):
    """Precompute invariant scalar and SIMD values on control changes.

    No changes to the legacy block function or its floating-point semantics.
    The class is ISA-local; never pass its layout across compiled ISA objects.
    """
    nodes,live,result=plan
    names=[symbol(k) for k,_ in f.inputs[1:]]
    needed={j for i in live if nodes[i][3] for j in nodes[i][1] if not nodes[j][3]}
    if not nodes[result][3]:needed.add(result)
    inv={}
    scalar={}
    vec={}
    def calc(op,args,kind):return kind+"::"+op+"("+", ".join(args)+")"
    lines=["// Prepare only on the owning thread or before publishing an immutable copy.",
           "class Prepared_"+symbol(f.name)+" final {","    using S=detail::Scalar;",
           "#if SKELLY_MAGIC_LANES > 1","    using O=detail::Simd;","#endif",
           "public:",
           "    bool configure("+", ".join("float "+k for k in names)+") noexcept {"]
    if names:lines.append("        if ("+" || ".join("!std::isfinite("+k+")" for k in names)+") return false;")
    for i in live:
        op,args,value,varying=nodes[i]
        if varying:continue
        if op=="const":inv[i]=literal(struct.unpack("!d",value)[0])
        elif op=="input":inv[i]=names[value-1]
        else:
            var="inv_"+str(i)
            lines.append("        const float "+var+" = "+calc(op,[inv[j] for j in args],"S")+";")
            inv[i]=var
    for slot,j in enumerate(sorted(needed),1):
        name="scalar_["+str(slot)+"]"
        value=inv[j] if nodes[result][3] else "S::clean("+inv[j]+")"
        lines.append("        "+name+" = "+value+";")
        scalar[j]=name
    lines.append("#if SKELLY_MAGIC_LANES > 1")
    for j in sorted(needed):
        name="vector_"+str(j)+"_"
        lines.append("        "+name+" = O::splat("+scalar[j]+");")
        vec[j]=name
    lines+=["#endif","        scalar_[0]=1.f; return true;","    }",
            "    bool process(float* samples,std::size_t frames) const noexcept {",
            "        if (scalar_[0]==0.f || (!samples && frames)) return false;",
            "        std::size_t i=0;",
            "#if SKELLY_MAGIC_LANES > 1",
            "        for(;frames-i>=lanes;i+=lanes){"]
    for j in live:
        op,args,_,varying=nodes[j]
        if not varying:continue
        name="v_"+str(j)
        value="O::clean(O::load(samples+i))" if op=="input" else calc(op,[vec[k] for k in args],"O")
        lines.append("            const auto "+name+" = "+value+";")
        vec[j]=name
    out=vec[result]
    if nodes[result][3]:out="O::clean("+out+")"
    lines+=["            O::store(samples+i,"+out+");","        }","#endif",
            "        for(;i<frames;++i){"]
    for j in live:
        op,args,_,varying=nodes[j]
        if not varying:continue
        name="s_"+str(j)
        value="S::clean(samples[i])" if op=="input" else calc(op,[scalar[k] for k in args],"S")
        lines.append("            const float "+name+" = "+value+";")
        scalar[j]=name
    out=scalar[result]
    if nodes[result][3]:out="S::clean("+out+")"
    lines+=["            samples[i]="+out+";","        }","        return true;","    }","private:",
            "#if SKELLY_MAGIC_LANES > 1"]
    for j in sorted(needed):lines.append("    O::V vector_"+str(j)+"_{};")
    # Store readiness and scalar constants in complete SIMD-width rows. No
    # implicit alignment padding, no warning suppression, no heap storage.
    count=len(needed)+1
    lines+=["#endif",f"    float scalar_[(({count}+lanes-1)/lanes)*lanes]{{}};","};"]
    return lines

def manifest(module):
    validate_module(module)
    exports=[]
    for name in module.exports:
        f=next(f for f in module.functions if f.name==name)
        exports.append({"name":name,"buffer":f.inputs[0][0],
                        "scalar_parameters":[k for k,_ in f.inputs[1:]],
                        "abi":"in-place-f32","prepared":schedule(module,name) is not None,"nonfinite_input":"zero","nonfinite_output":"zero"})
    return json.dumps({"schema":"skelly-magic-ir-1","lane_widths":[1,4,8],
                       "fp_contract":"no-contraction","schedule_policy":"reference-msvc-simd; scheduled-otherwise; bounded-fallback","exports":exports,
                       "module":asdict(module),"optimization":{k:plan_stats(schedule(module,k)) for k in module.exports}},indent=2,sort_keys=True,allow_nan=False)+"\n"

def emit(module, *, scheduled=None):
    # Explicit True/False remains available for A/B regression tests.
    # Default: use scheduled scalar; retain the established MSVC SIMD emitter
    # until the measured short-block regression has been resolved.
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
        lines+=["    if ("+" || ".join(invalid)+") return false;","    if (frames==0) return true;"]
        plan=schedule(module,name) if scheduled is not False else None
        guarded=plan is not None and scheduled is None
        if plan is not None:
            if not guarded:
                lines.extend(emit_scheduled(f,plan))
                continue
            lines+=["#if !defined(_MSC_VER) || SKELLY_MAGIC_LANES == 1",*emit_scheduled(f,plan)[:-1],"#else"]
        lines+=["    std::size_t i=0;","#if SKELLY_MAGIC_LANES > 1","    using O=detail::Simd;"]
        for j,k in enumerate(rest):lines.append(f"    const auto p{j}=O::splat({k});")
        vecargs=", ".join(["O::clean(O::load(samples+i))"]+[f"p{j}" for j in range(len(rest))])
        lines+=["    for(;frames-i>=lanes;i+=lanes){",
                "        const auto v=detail::impl_"+symbol(name)+"<O>("+vecargs+");",
                "        O::store(samples+i,O::clean(v));","    }","#endif",
                "    using S=detail::Scalar;"]
        scalarargs=", ".join(["S::clean(samples[i])"]+rest)
        lines+=["    for(;i<frames;++i) samples[i]=S::clean(detail::impl_"+symbol(name)+"<S>("+scalarargs+"));",
                "    return true;"]
        if guarded:lines.append("#endif")
        lines.append("}")
    # Prepared API is additive and deliberately absent from the explicit reference.
    if scheduled is not False:
        for name in module.exports:
            f=next(f for f in module.functions if f.name==name)
            plan=schedule(module,name)
            if plan is not None:lines.extend(emit_prepared(f,plan))
    return "\n".join(lines+["} // namespace skelly_magic","#undef SKELLY_MAGIC_LANES",""])
