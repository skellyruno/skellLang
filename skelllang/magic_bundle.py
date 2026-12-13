"""Generate a portable Magic library with separate scalar/SSE2/AVX2 objects.

Explicit build artifact; generated sources can disclose the original algorithms.
CPU selection occurs in prepare(), not in the audio callback.
"""
from __future__ import annotations
import argparse
from pathlib import Path
from . import SkellLangError
from . import rune_ir, rune_magic
from .codex import symbol
from .native_controls import read_source

PARTS=("kernel.hpp","dispatch.hpp","scalar.cpp","baseline.cpp","avx2.cpp","dispatch.cpp")

def compile_bundle(source):
    m=rune_ir.verify(rune_ir.parse(source))
    kernel=rune_magic.emit(m)
    kernel=kernel.replace("namespace skelly_magic {","namespace SKELLY_MAGIC_NAMESPACE {")
    kernel=kernel.replace("} // namespace skelly_magic","} // namespace SKELLY_MAGIC_NAMESPACE")
    kernel=kernel.replace("#if !defined(SKELLY_RUNE_SCALAR) && defined(__AVX2__)","#if !defined(SKELLY_RUNE_SCALAR) && !defined(SKELLY_MAGIC_BASELINE) && defined(__AVX2__)")
    exports=[]
    prepared=[]
    for key in m.exports:
        f=next(f for f in m.functions if f.name==key)
        name=symbol(key)
        extra=[symbol(k) for k,_ in f.inputs[1:]]
        args=", ".join(["float* samples","std::size_t frames"]+["float "+k for k in extra])
        types=", ".join(["float*","std::size_t"]+["float"]*len(extra))
        values=", ".join(["samples","frames"]+extra)
        exports.append((name,args,types,values))
        if rune_magic.schedule(m,key) is not None:prepared.append((name,extra))
    h=["#pragma once","#include <cstddef>","#include <memory>","#include <array>","#include <cstdint>","#include <cstring>","#include <utility>","namespace skelly_magic_auto {",
       "enum class Policy { automatic, baseline, scalar };",
       "enum class Architecture { scalar, sse2, avx2 };",
       "struct Plan final {","    Architecture architecture=Architecture::scalar;"]
    for name,_,types,_ in exports:
        h.append(f"    bool (*{name})({types}) noexcept=nullptr;")
    h+=["};","// Prepare off the audio callback; immutable Plan can be copied by value.",
        "Plan prepare(Policy policy=Policy::automatic) noexcept;",
        "bool avx2Available() noexcept;",
        "// Construction/destruction off-callback; caller synchronizes control changes.",
        "template<class... Args> class PreparedHandle final {",
        "    using Destroy=void(*)(void*) noexcept;",
        "    using Configure=bool(*)(void*,Args...) noexcept;",
        "    using Process=bool(*)(const void*,float*,std::size_t) noexcept;",
        "    using Automated=bool(*)(void*,float*,std::size_t,Args...) noexcept;",
        "public:",
        "    PreparedHandle(Architecture arch,void* state,Destroy destroy,Configure config,Process process,Automated automated) noexcept",
        "        : state_(state,destroy),config_(config),process_(process),automated_(automated),arch_(arch) {}",
        "    PreparedHandle(PreparedHandle&&) noexcept=default;",
        "    PreparedHandle& operator=(PreparedHandle&&) noexcept=default;",
        "    PreparedHandle(const PreparedHandle&)=delete;",
        "    PreparedHandle& operator=(const PreparedHandle&)=delete;",
        "    explicit operator bool() const noexcept {return bool(state_);}",
        "    Architecture architecture() const noexcept {return arch_;}",
        "    bool configure(Args... args) noexcept {return state_ && config_(state_.get(),args...);}",
        "    bool process(float* samples,std::size_t frames) const noexcept {return state_ && process_(state_.get(),samples,frames);}",
        "    bool processAutomated(float* samples,std::size_t frames,Args... args) noexcept {",
        "        return state_ && automated_(state_.get(),samples,frames,args...);",
        "    }",
        "private:",
        "    std::unique_ptr<void,Destroy> state_;",
        "    Configure config_; Process process_; Automated automated_;",
        "    Architecture arch_;",
        "};"]
    for name,extra in prepared:
        h+=["using Prepared_"+name+" = PreparedHandle<"+", ".join("float" for _ in extra)+">;",
            "Prepared_"+name+" prepare_"+name+"(Policy policy=Policy::automatic) noexcept;"]
    h += [
        "// Optional adaptive entry point: raw on changed controls, prepared after a repeated tuple.",
        "// State is instance-local; construct/destroy off callback and synchronize callers.",
        "template<class... Args> class AdaptiveHandle final {",
        "    using Raw=bool(*)(float*,std::size_t,Args...) noexcept;",
        "    using Key=std::array<std::uint32_t,sizeof...(Args)>;",
        "    static std::uint32_t bits(float x) noexcept {std::uint32_t b; std::memcpy(&b,&x,4);return b;}",
        "public:",
        "    AdaptiveHandle(Raw raw,PreparedHandle<Args...>&& prepared) noexcept",
        "        : raw_(raw),prepared_(std::move(prepared)) {}",
        "    AdaptiveHandle(AdaptiveHandle&&) noexcept=default;",
        "    AdaptiveHandle& operator=(AdaptiveHandle&&) noexcept=default;",
        "    AdaptiveHandle(const AdaptiveHandle&)=delete;",
        "    AdaptiveHandle& operator=(const AdaptiveHandle&)=delete;",
        "    explicit operator bool() const noexcept {return raw_ && bool(prepared_);}",
        "    Architecture architecture() const noexcept {return prepared_.architecture();}",
        "    bool usingPrepared() const noexcept {return ready_ && bool(prepared_);}",
        "    bool process(float* samples,std::size_t frames,Args... args) noexcept {",
        "        if(!raw_ || !prepared_ || (!samples && frames))return false;",
        "        const Key key{{bits(args)...}};",
        "        if(!seen_ || key!=last_){",
        "            if(!raw_(samples,frames,args...))return false;",
        "            last_=key;seen_=true;ready_=false;return true;",
        "        }",
        "        if(!ready_){if(!prepared_.configure(args...))return false;ready_=true;}",
        "        return prepared_.process(samples,frames);",
        "    }",
        "private:",
        "    Raw raw_; PreparedHandle<Args...> prepared_; Key last_{};",
        "    bool seen_=false,ready_=false;",
        "};"]
    for name,extra in prepared:
        h+=["using Adaptive_"+name+" = AdaptiveHandle<"+", ".join("float" for _ in extra)+">;",
            "inline Adaptive_"+name+" prepare_adaptive_"+name+"(Policy policy=Policy::automatic) noexcept {",
            "    return {prepare(policy)."+name+",prepare_"+name+"(policy)};",
            "}"]
    h+=["}",""]
    files={"kernel.hpp":kernel,"dispatch.hpp":"\n".join(h)}
    for arch in ("scalar","baseline","avx2"):
        body=['#include "dispatch.hpp"','#include <new>']
        if arch=="scalar":body+=["#define SKELLY_RUNE_SCALAR 1"]
        if arch=="baseline":body+=["#define SKELLY_MAGIC_BASELINE 1"]
        if arch=="avx2":body+=["#if !defined(__AVX2__)","#error AVX2 object must use an AVX2 compiler target","#endif"]
        body+=["#define SKELLY_MAGIC_NAMESPACE skelly_magic_"+arch,'#include "kernel.hpp"',"namespace skelly_magic_auto::detail {"]
        if arch=="baseline":
            body+=["Architecture baselineArchitecture() noexcept { return skelly_magic_baseline::lanes==4?Architecture::sse2:Architecture::scalar; }"]
        for name,args,_,values in exports:
            body.append(f"bool {arch}_{name}({args}) noexcept {{ return skelly_magic_{arch}::{name}({values}); }}")
        for name,extra in prepared:
            cls="skelly_magic_"+arch+"::Prepared_"+name
            params=", ".join("float "+k for k in extra)
            args=", ".join(extra)
            suffix=", "+params if params else ""
            arch_value={"scalar":"Architecture::scalar","baseline":"baselineArchitecture()","avx2":"Architecture::avx2"}[arch]
            body += [
                "Prepared_"+name+" "+arch+"_prepare_"+name+"() noexcept {",
                "    using State="+cls+";",
                "    return {"+arch_value+",new(std::nothrow) State{},",
                "        +[](void* p) noexcept {delete static_cast<State*>(p);},",
                "        +[](void* p"+suffix+") noexcept {return static_cast<State*>(p)->configure("+args+");},",
                "        +[](const void* p,float* samples,std::size_t frames) noexcept {return static_cast<const State*>(p)->process(samples,frames);},",
                "        +[](void* p,float* samples,std::size_t frames"+suffix+") noexcept {",
                "            if(!samples && frames)return false;",
                "            auto* s=static_cast<State*>(p);",
                "            return s->configure("+args+") && s->process(samples,frames);",
                "        }};",
                "}"]
        files[arch+".cpp"]="\n".join(body+["}",""])
    d=['#include "dispatch.hpp"',
       "#if defined(__AVX__) || defined(__AVX2__)","#error Compile dispatcher without AVX flags","#endif",
       "#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))","#include <intrin.h>","#endif",
       "namespace skelly_magic_auto {","namespace detail {","Architecture baselineArchitecture() noexcept;"]
    for arch in ("scalar","baseline","avx2"):
        if arch=="avx2":d.append("#ifdef SKELLY_MAGIC_HAS_AVX2")
        for name,args,_,_ in exports:d.append(f"bool {arch}_{name}({args}) noexcept;")
        for name,_ in prepared:d.append("Prepared_"+name+" "+arch+"_prepare_"+name+"() noexcept;")
        if arch=="avx2":d.append("#endif")
    d+=["}","bool avx2Available() noexcept {","#ifndef SKELLY_MAGIC_HAS_AVX2","    return false;",
        "#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))",
        "    int info[4]={}; __cpuid(info,0); if(info[0]<7)return false;",
        "    __cpuid(info,1);",
        "    if((info[2] & ((1<<27)|(1<<28)))!=((1<<27)|(1<<28)))return false;",
        "    if((_xgetbv(0)&6)!=6)return false;",
        "    __cpuidex(info,7,0); return (info[1]&(1<<5))!=0;",
        "#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))",
        '    __builtin_cpu_init(); return __builtin_cpu_supports("avx2")!=0;',
        "#else","    return false;","#endif","}",
        "Plan prepare(Policy policy) noexcept {","    using namespace detail;",
        "    if(policy==Policy::scalar) return {Architecture::scalar, "+", ".join("scalar_"+x[0] for x in exports)+"};",
        "#ifdef SKELLY_MAGIC_HAS_AVX2",
        "    if(policy==Policy::automatic && avx2Available()) return {Architecture::avx2, "+", ".join("avx2_"+x[0] for x in exports)+"};",
        "#endif",
        "    return {baselineArchitecture(), "+", ".join("baseline_"+x[0] for x in exports)+"};",
        "}"]
    for name,_ in prepared:
        d += ["Prepared_"+name+" prepare_"+name+"(Policy policy) noexcept {",
              "    using namespace detail;",
              "    if(policy==Policy::scalar)return scalar_prepare_"+name+"();",
              "#ifdef SKELLY_MAGIC_HAS_AVX2",
              "    if(policy==Policy::automatic && avx2Available())return avx2_prepare_"+name+"();",
              "#endif",
              "    return baseline_prepare_"+name+"();","}"]
    d+=["}",""]
    files["dispatch.cpp"]="\n".join(d)
    return files

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--existing-directory",action="store_true",help="Use an existing directory; never overwrite a file")
    a=p.parse_args()
    try:
        files=compile_bundle(read_source(a.source))
        if a.existing_directory:
            if not a.output.is_dir(): raise SkellLangError("output directory must exist")
        else:a.output.mkdir()
        if any((a.output/k).exists() or (a.output/k).is_symlink() for k in files):
            raise SkellLangError("bundle destination contains an existing generated file")
        for k,v in files.items():
            with (a.output/k).open("x",encoding="utf-8",newline="\n") as f:f.write(v)
    except (SkellLangError,OSError,UnicodeError) as exc:p.exit(1,f"Skell Magic bundle: {exc}\n")
if __name__=="__main__":main()
