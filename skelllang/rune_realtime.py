"""Rune realtime: non-throwing C++17 numeric kernels with transactional outputs."""
from .codex import symbol
TYPES={"number":"double","truth":"bool"}
OPS={"add":"+","sub":"-","mul":"*","div":"/","eq":"==","ne":"!=",
     "lt":"<","le":"<=","gt":">","ge":">="}

def emit(module):
    lines=["// Generated Skell Rune realtime; caller-owned output.",
           "#pragma once","#include <cmath>","namespace skelly_rune_rt {","namespace detail {",
           "inline double checked_div(double a, double b, bool& status) noexcept {",
           "    if (b == 0.0) { status = false; return 0.0; }",
           "    const double v = a / b;",
           "    if (!std::isfinite(v)) { status = false; return 0.0; }",
           "    return v;",
           "}"]
    for f in module.functions:
        args=[TYPES[t]+" "+symbol(k) for k,t in f.inputs]
        lines.append("inline "+TYPES[f.result]+" impl_"+symbol(f.name)+"(bool& status"+
                     (", "+", ".join(args) if args else "")+") noexcept {")
        def put(s,indent=1): lines.append("    "*indent+s)
        def fail_if(condition,indent):
            put("if ("+condition+") { status = false; return {}; }",indent)
        put("if (!status) return {};")
        for k,t in f.inputs:
            if t=="number": fail_if("!std::isfinite("+symbol(k)+")",1)
            else: put("(void)"+symbol(k)+";")
        counter=0
        def temp():
            nonlocal counter
            counter+=1
            return "rune_tmp_"+str(counter)
        def expression(e,indent=1):
            if e.op=="const":
                return ("true" if e.value else "false") if e.kind=="truth" else repr(e.value)
            if e.op=="local": return symbol(e.value)
            if e.op=="choose":
                condition=expression(e.args[0],indent)
                result=temp()
                put(TYPES[e.kind]+" "+result+"{};",indent)
                put("if ("+condition+") {",indent)
                a=expression(e.args[1],indent+1)
                put(result+" = "+a+";",indent+1)
                put("} else {",indent)
                b=expression(e.args[2],indent+1)
                put(result+" = "+b+";",indent+1)
                put("}",indent)
                return result
            if e.op in ("and","or"):
                result=temp()
                a=expression(e.args[0],indent)
                put("bool "+result+" = "+a+";",indent)
                for child in e.args[1:]:
                    put("if ("+("!" if e.op=="or" else "")+result+") {",indent)
                    b=expression(child,indent+1)
                    put(result+" = "+b+";",indent+1)
                    put("}",indent)
                return result
            a=[expression(child,indent) for child in e.args]
            result=temp()
            if e.op=="call":
                value="impl_"+symbol(e.value)+"(status"+(", "+", ".join(a) if a else "")+")"
            elif e.op in ("not","neg"):
                value="("+("!" if e.op=="not" else "-")+"("+a[0]+"))"
            elif e.op in ("abs","root"):
                if e.op=="root": fail_if(a[0]+" < 0.0",indent)
                value=("std::abs" if e.op=="abs" else "std::sqrt")+"("+a[0]+")"
            else:
                if e.op=="div":
                    value="checked_div("+", ".join(a)+", status)"
                else:
                    value="("+a[0]+" "+OPS[e.op]+" "+a[1]+")"
            put("const "+TYPES[e.kind]+" "+result+" = "+value+";",indent)
            if e.op in ("call","div"): put("if (!status) return {};",indent)
            if e.op in ("add","sub","mul","root"):
                fail_if("!std::isfinite("+result+")",indent)
            return result
        for k,e in f.locals:
            a=expression(e)
            put("[[maybe_unused]] const "+TYPES[e.kind]+" "+symbol(k)+" = "+a+";")
        result=expression(f.returns)
        put("return "+result+";")
        lines.append("}")
    lines.append("} // namespace detail")
    by_name={f.name:f for f in module.functions}
    for name in module.exports:
        f=by_name[name]
        args=[TYPES[t]+" "+symbol(k) for k,t in f.inputs]
        args.append(TYPES[f.result]+"& rune_out")
        values=", ".join(symbol(k) for k,_ in f.inputs)
        lines.extend(["inline bool "+symbol(name)+"("+", ".join(args)+") noexcept {",
                      "    bool status = true;",
                      "    const auto result = detail::impl_"+symbol(name)+"(status"+(", "+values if values else "")+");",
                      "    if (!status) return false;",
                      "    rune_out = result;",
                      "    return true;","}"])
    return "\n".join(lines+["} // namespace skelly_rune_rt",""])
