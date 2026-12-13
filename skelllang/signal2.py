"""Signal 2: typed, bounded stateful DSP graph and C++17 emitter."""
from __future__ import annotations
import argparse
from dataclasses import dataclass, asdict
from decimal import Decimal, ROUND_CEILING
import json
from pathlib import Path
import re
import shlex
from . import SkellLangError, talk, native_controls as native

MAX_RATE=384000
MAX_CELLS=262144
LIMITS={"gain":((0,4),),"soften":((0,16),),"lowpass":((20,20000),),
        "highpass":((20,20000),),"blend":((0,1),),"delay":((1,250),(-.95,.95)),
        "envelope":((.1,1000),(.1,3000))}

@dataclass(frozen=True)
class Control:
    key:str
    low:str
    high:str
    default:str
    host_id:int

@dataclass(frozen=True)
class Stage:
    op:str
    controls:tuple[int,...]
    capacity:int=0

@dataclass(frozen=True)
class Graph:
    name:str
    channels:int
    controls:tuple[Control,...]
    stages:tuple[Stage,...]
    delay_cells:int

def parse(source,controls):
    if len(source.encode("utf-8"))>8192: raise SkellLangError("Signal 2 exceeds 8 KiB")
    p=talk.read_talk(controls)
    if p.target!="native": raise SkellLangError("Signal 2 requires native Talk controls")
    specs=native.parse_controls(p.lowered)[1]
    keys={c.key:i for i,c in enumerate(specs)}
    rows=[]
    for n,line in enumerate(source.splitlines(),1):
        try: w=shlex.split(line,comments=True)
        except ValueError: raise SkellLangError(f"line {n}: invalid quoting") from None
        if w: rows.append((n,w))
    if not 5<=len(rows)<=20: raise SkellLangError("Signal 2 needs 1 to 16 stages")
    h=rows[0][1]
    if len(h)!=4 or h[:3]!=["skelly","signal","2"] or not re.fullmatch("[a-z][a-z0-9_]{0,31}",h[3]) or "__" in h[3]:
        raise SkellLangError("begin with skelly signal 2 NAME")
    layout=rows[1][1]
    if layout not in (["listen","mono"],["listen","stereo"]): raise SkellLangError("listen mono or stereo")
    channels=1 if layout[1]=="mono" else 2
    if rows[-2][1]!=["send",layout[1]] or rows[-1][1]!=["awaken"]: raise SkellLangError("finish with matching send and awaken")
    stages=[]
    cells=0
    for n,w in rows[2:-2]:
        if len(w) not in (4,6) or w[0]!="through" or w[2]!="with" or w[1] not in LIMITS or (len(w)==6 and w[4]!="and"):
            raise SkellLangError(f"line {n}: invalid stage")
        op=w[1]
        names=w[3::2]
        bounds=LIMITS[op]
        if len(names)!=len(bounds): raise SkellLangError(f"line {n}: wrong number of controls")
        ix=[]
        for key,(lo,hi) in zip(names,bounds):
            if key not in keys: raise SkellLangError(f"line {n}: unknown control")
            i=keys[key];c=specs[i]
            if c.flags!="automate" or c.steps or key in p.physical_steps or Decimal(c.low)<Decimal(str(lo)) or Decimal(c.high)>Decimal(str(hi)):
                raise SkellLangError(f"line {n}: unsupported control range or mapping")
            ix.append(i)
        cap=0
        if op=="delay":
            cap=int((Decimal(specs[ix[0]].high)*MAX_RATE/1000).to_integral_value(rounding=ROUND_CEILING))+2
            cells+=channels*cap
            if cells>MAX_CELLS: raise SkellLangError("Signal 2 delay storage budget exceeded")
        stages.append(Stage(op,tuple(ix),cap))
    if {i for s in stages for i in s.controls}!=set(range(len(specs))):
        raise SkellLangError("every Signal 2 control must be connected")
    return Graph(h[3],channels,tuple(Control(c.key,c.low,c.high,c.initial,c.id) for c in specs),tuple(stages),cells)

def manifest(graph):
    return json.dumps({"schema":"skelly-signal-ir-2",**asdict(graph)},sort_keys=True,indent=2)+"\n"

def emit(g):
    n=len(g.stages)
    lines=["// Generated Skelly Signal 2 — bounded state and automation.",
           "#pragma once","#include <algorithm>","#include <array>","#include <cmath>",
           "#include <cstddef>","#include <limits>",
           "namespace skelly_signal2_"+g.name+" {","class Engine final {","public:",
           f"    static constexpr std::size_t channels = {g.channels}, control_count = {len(g.controls)}, stages = {n}, delay_cells = {g.delay_cells};",
           "    using Values = std::array<float,control_count>;",
           "    using Params = std::array<std::array<double,2>,stages>;",
           "    // Call configure/reset off the audio callback; caller synchronizes.",
           "    bool configure(double rate,const Values& values) noexcept {",
           "        if (!std::isfinite(rate) || rate<8000.0 || rate>384000.0) return false;",
           "        Params next{};"]
    for i,c in enumerate(g.controls):
        lines.append(f"        if (!std::isfinite(values[{i}]) || values[{i}] < static_cast<float>({c.low}) || values[{i}] > static_cast<float>({c.high})) return false;")
    for j,s in enumerate(g.stages):
        for k,i in enumerate(s.controls):
            v=f"static_cast<double>(values[{i}])"
            if s.op in ("lowpass","highpass"): v=f"-std::expm1(-6.2831853071795864769 * std::min({v},0.49*rate)/rate)"
            elif s.op=="envelope": v=f"-std::expm1(-1000.0/({v}*rate))"
            elif s.op=="delay" and k==0: v=f"{v}*rate/1000.0"
            lines.append(f"        next[{j}][{k}] = {v};")
    lines+=["        const bool fresh = !ready_ || rate_ != rate;",
            "        target_ = next;",
            "        moving_ = current_ != target_;",
            "        if (!moving_) current_=target_;",
            "        smoothing_ = -std::expm1(-1000.0/(5.0*rate));",
            "        rate_ = rate; ready_ = true;",
            "        if (fresh) reset();",
            "        return true;",
            "    }",
            "    void reset() noexcept {",
            "        current_ = target_; moving_=false;",
            "        for(auto& s: history_) s.fill(0.0);"]
    for j,s in enumerate(g.stages):
        if s.capacity: lines += [f"        for(auto& row: ring_{j}_) row.fill(0.f);",f"        position_{j}_.fill(0);"]
    lines+=["    }",
            "    // Caller owns non-overlapping planes of at least frames samples.",
            "    bool process(float* const* planes,std::size_t count,std::size_t frames) noexcept {",
            "        if (count!=channels || !ready_) return false;",
            "        if (frames==0) return true;",
            "        if (!planes) return false;",
            "        for(std::size_t c=0;c<channels;++c) {",
            "            if(!planes[c]) return false;",
            "            for(std::size_t p=0;p<c;++p) if(planes[c]==planes[p]) return false;",
            "        }",
            "        for(std::size_t i=0;i<frames;++i) {",
            "            if(moving_) {",
            "                bool pending=false;",
            "                for(std::size_t j=0;j<stages;++j) for(std::size_t k=0;k<2;++k) {",
            "                    auto& v=current_[j][k]; const double t=target_[j][k];",
            "                    v += smoothing_*(t-v);",
            "                    if(std::abs(t-v)<1e-12) v=t;",
            "                    else pending=true;",
            "                }",
            "                moving_=pending;",
            "            }",
            "            for(std::size_t c=0;c<channels;++c) {",
            "                const double dry=std::isfinite(planes[c][i])?planes[c][i]:0.0;",
            "                double x=dry;"]
    for j,s in enumerate(g.stages):
        a=f"current_[{j}][0]";b=f"current_[{j}][1]";h=f"history_[c][{j}]"
        if s.op=="gain": lines.append(f"                x *= {a};")
        elif s.op=="soften": lines.append(f"                x /= 1.0+{a}*std::abs(x);")
        elif s.op=="blend": lines.append(f"                x = dry+{a}*(x-dry);")
        elif s.op in ("lowpass","highpass"):
            lines += [f"                {h} += {a}*(x-{h});",
                      f"                if(std::abs({h})<1e-30) {h}=0.0;",
                      f"                x = {'x-' if s.op=='highpass' else ''}{h};"]
        elif s.op=="envelope":
            lines += [f"                {{ const double v=std::abs(x);",
                      f"                  {h} += (v>{h}?{a}:{b})*(v-{h});",
                      f"                  if(std::abs({h})<1e-30) {h}=0.0;",
                      f"                  x={h}; }}"]
        elif s.op=="delay":
            cap=s.capacity
            lines += [f"                {{ auto& ring=ring_{j}_[c]; auto& pos=position_{j}_[c];",
                      f"                  const double d=std::clamp({a},1.0,{cap-2}.0);",
                      f"                  const auto whole=static_cast<std::size_t>(d);",
                      f"                  const double f=d-static_cast<double>(whole);",
                      f"                  const auto p=pos>=whole?pos-whole:pos+{cap}-whole;",
                      f"                  const double first=ring[p], second=ring[p?p-1:{cap}-1];",
                      f"                  const double y=first+f*(second-first);",
                      f"                  ring[pos]=sample(x+{b}*y);",
                      f"                  if(++pos=={cap}) pos=0;",
                      "                  x=y; }"]
    lines+=["                planes[c][i]=sample(x);",
            "            }","        }","        return true;","    }",
            "private:",
            "    static float sample(double x) noexcept {",
            "        constexpr double limit=std::numeric_limits<float>::max();",
            "        if(!std::isfinite(x)||std::abs(x)<1e-30) return 0.f;",
            "        return static_cast<float>(std::clamp(x,-limit,limit));",
            "    }",
            "    Params current_{},target_{};",
            "    std::array<std::array<double,stages>,channels> history_{};",
            "    double rate_=0.0,smoothing_=0.0; bool ready_=false,moving_=false;"]
    for j,s in enumerate(g.stages):
        if s.capacity: lines += [f"    std::array<std::array<float,{s.capacity}>,channels> ring_{j}_{{}};",f"    std::array<std::size_t,channels> position_{j}_{{}};"]
    return "\n".join(lines+["};","} // namespace skelly_signal2_"+g.name,""])

def compile_signal(source,controls):
    return emit(parse(source,controls))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("controls",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--manifest",action="store_true")
    a=p.parse_args()
    try:
        g=parse(native.read_source(a.source),native.read_source(a.controls))
        with a.output.open("x",encoding="utf-8",newline="\n") as f:
            f.write(manifest(g) if a.manifest else emit(g))
    except (SkellLangError,OSError,UnicodeError) as exc:p.exit(1,f"Skelly Signal 2: {exc}\n")
if __name__=="__main__":main()
