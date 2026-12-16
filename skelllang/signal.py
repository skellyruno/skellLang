"""Skelly Signal 1: statically compiled, bounded real-time audio chains."""
from __future__ import annotations
import argparse
from decimal import Decimal
import re
import shlex
from pathlib import Path
from . import SkellLangError
from . import talk, native_controls as native

LIMITS={"gain":("0","4"),"soften":("0","16"),"lowpass":("20","20000"),"blend":("0","1")}
def literal(s):
    return s+("f" if "." in s else ".0f")

def compile_signal(source,controls):
    p=talk.read_talk(controls)
    if p.target!="native": raise SkellLangError("signal needs native controls")
    specs=native.parse_controls(p.lowered)[1]
    indices={c.key:i for i,c in enumerate(specs)}
    if len(source.encode("utf-8"))>8192: raise SkellLangError("signal exceeds 8 KiB")
    rows=[]
    for n,line in enumerate(source.splitlines(),1):
        try: parts=shlex.split(line,comments=True)
        except ValueError as exc: raise SkellLangError(f"line {n}: invalid quote") from exc
        if parts: rows.append((n,parts))
    if not 5<=len(rows)<=20: raise SkellLangError("signal needs 1 to 16 stages")
    if len(rows[0][1])!=2 or rows[0][1][0]!="summon" or not re.fullmatch(r"[A-Za-z][A-Za-z0-9 _-]{0,63}",rows[0][1][1]):
        raise SkellLangError("begin with summon and instrument name")
    layout=rows[1][1]
    if layout not in (["listen","mono"],["listen","stereo"]): raise SkellLangError("listen mono or listen stereo")
    if rows[-2][1]!=["send",layout[1]] or rows[-1][1]!=["awaken"]: raise SkellLangError("finish with matching send layout and awaken")
    stages=[]
    for n,words in rows[2:-2]:
        if len(words)!=4 or words[0]!="through" or words[2]!="with":
            raise SkellLangError(f"line {n}: through EFFECT with CONTROL")
        op,key=words[1],words[3]
        if op not in LIMITS or key not in indices: raise SkellLangError(f"line {n}: unknown effect or control")
        c=specs[indices[key]]
        lo,hi=map(Decimal,LIMITS[op])
        if c.flags!="automate" or c.steps or key in p.physical_steps or Decimal(c.low)<lo or Decimal(c.high)>hi:
            raise SkellLangError(f"line {n}: {op} needs a continuous automated dial within {lo} to {hi}")
        stages.append((op,indices[key]))
    channels=1 if layout[1]=="mono" else 2
    lines=["// Generated Skelly Signal 1; no interpreter.",
           "#pragma once","#include <algorithm>","#include <array>","#include <cmath>",
           "#include <cstddef>","#include <limits>","namespace skelly_signal {",
           f"inline constexpr std::size_t channels = {channels};",
           f"inline constexpr std::size_t control_count = {len(specs)};",
           f"inline constexpr std::size_t stage_count = {len(stages)};",
           "class Engine final {","public:",
           "    using Values = std::array<float, control_count>;",
           "    // Caller owns thread synchronization. No concurrent configure/process.",
           "    bool configure(double rate, const Values& values) noexcept {",
           "        if (!std::isfinite(rate) || rate < 8000.0 || rate > 384000.0) return false;",
           "        std::array<double,stage_count> next{};"]
    for j,(op,i) in enumerate(stages):
        c=specs[i]
        lines += [f"        const double v{j} = values[{i}];",
                  f"        if (!std::isfinite(v{j}) || v{j} < {literal(c.low)} || v{j} > {literal(c.high)}) return false;"]
        val=f"v{j}" if op!="lowpass" else f"-std::expm1(-6.2831853071795864769 * std::min(v{j}, 0.49 * rate) / rate)"
        lines.append(f"        next[{j}] = {val};")
    lines += ["        coefficients_ = next;",
              "        if (rate_ != rate) reset();",
              "        rate_ = rate; ready_ = true; return true;",
              "    }",
              "    void reset() noexcept { for (auto& s: state_) s.fill(0.0); }",
              "    float process(float input, std::size_t channel) noexcept {",
              "        if (channel >= channels || !std::isfinite(input)) return 0.f;",
              "        if (!ready_) return input;",
              "        [[maybe_unused]] const double dry = input;",
              "        double x = input;"]
    for j,(op,i) in enumerate(stages):
        c=f"coefficients_[{j}]"
        if op=="gain": lines.append(f"        x *= {c};")
        elif op=="soften": lines.append(f"        x /= 1.0 + {c} * std::abs(x);")
        elif op=="blend": lines.append(f"        x = dry + {c} * (x-dry);")
        elif op=="lowpass": lines.extend([
            f"        auto& s{j} = state_[channel][{j}];",
            f"        s{j} += {c} * (x-s{j});",
            f"        if (std::abs(s{j}) < 1e-30) s{j} = 0.0;",
            f"        x = s{j};"])
    lines += ["        constexpr double max = std::numeric_limits<float>::max();",
              "        return static_cast<float>(std::clamp(x,-max,max));",
              "    }","private:",
              "    std::array<double,stage_count> coefficients_{};",
              "    std::array<std::array<double,stage_count>,channels> state_{};",
              "    double rate_ = 0.0; bool ready_ = false;",
              "};","} // namespace skelly_signal",""]
    return "\n".join(lines)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("controls",type=Path)
    p.add_argument("output",type=Path,nargs="?")
    p.add_argument("--check",action="store_true")
    a=p.parse_args()
    try:
        result=compile_signal(native.read_source(a.source),native.read_source(a.controls))
        if not a.check:
            if a.output is None: raise SkellLangError("output required unless --check")
            with a.output.open("x",encoding="utf-8",newline="\n") as f: f.write(result)
    except (SkellLangError,OSError,UnicodeError) as exc:
        p.exit(1,f"Skelly Signal: {exc}\n")
if __name__=="__main__": main()
