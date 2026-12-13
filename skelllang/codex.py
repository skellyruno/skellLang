"""Skelly Codex 1: a bounded, statically checked C++17 source compiler."""
from __future__ import annotations
import argparse
import ast
import json
import re
from pathlib import Path
from . import SkellLangError
from .native_controls import read_source

NAME = re.compile(r"[a-z][a-zA-Z0-9_]{0,31}")
NUMBER = re.compile(r"(?:[0-9]{1,9}(?:\.[0-9]{1,9})?|\.[0-9]{1,9})")
TYPES = {"number": "double", "truth": "bool", "text": "std::string"}
# Stable scalar policy, independent of the interpreter's Unicode database age.
# Forward-compatible code points are allowed; reject controls, surrogates,
# noncharacters, invisible direction/format controls and line separators.
def allowed_text_char(char):
    n = ord(char)
    return not (
        n < 0x20 or 0x7f <= n <= 0x9f or 0xd800 <= n <= 0xdfff
        or 0xfdd0 <= n <= 0xfdef or (n & 0xffff) in (0xfffe, 0xffff)
        or n in (0x00ad, 0x061c, 0x180e, 0x2028, 0x2029, 0xfeff)
        or 0x200b <= n <= 0x200f or 0x202a <= n <= 0x202e
        or 0x2060 <= n <= 0x206f or 0xfff9 <= n <= 0xfffb
        or 0xe0000 <= n <= 0xe007f
    )

def symbol(name):
    if not NAME.fullmatch(name) or "__" in name:
        raise SkellLangError("names must start with a lowercase letter; use up to 32 letters, digits or underscores")
    return "sk_" + name

class Compiler:
    def __init__(self, target):
        self.web = target == "web"
        self.flow = []
        self.loop_id = 0
        self.records, self.functions, self.names = {}, {}, {}
        self.declarations, self.main = [], []
        self.block = None
        self.line = 0
        self.ended = False

    def fail(self, message):
        raise SkellLangError(f"line {self.line}: {message}")

    def fresh(self, key, scope):
        out = symbol(key)
        if key in scope or key in self.records or key in self.functions or key in TYPES or key in ("true", "false"):
            self.fail(f"'{key}' is already declared or reserved")
        return out

    def member(self, name, field):
        return symbol(name)+"."+symbol(field)

    def indexed(self,name,index,scope):
        self.fail("indexed collections require a live Codex 2 Vault")

    def expression(self, source, scope, calls=True):
        if len(source) > 512:
            self.fail("expression too long; split it with skell let")
        try:
            tree = ast.parse(source, mode="eval").body
        except (SyntaxError, ValueError, RecursionError):
            self.fail("invalid expression")
        if sum(1 for _ in ast.walk(tree)) > 64:
            self.fail("expression too complex")
        def emit(n):
            if isinstance(n, ast.Constant):
                if type(n.value) in (int,float):
                    token = ast.get_source_segment(source,n)
                    if token is None or not NUMBER.fullmatch(token):
                        self.fail("use a decimal number with up to nine digits per part")
                    return (token if "." in token else token+".0"), "number"
                if isinstance(n.value,str):
                    if len(n.value)>200 or any(not allowed_text_char(c) for c in n.value):
                        self.fail("text must contain up to 200 permitted Unicode scalar values")
                    if self.web:
                        return json.dumps(n.value), "text"
                    # ASCII-only generated C++, with exact UTF-8 bytes on every compiler.
                    encoded = "".join("\\x%02x" % b for b in n.value.encode("utf-8"))
                    return 'std::string("' + encoded + '")', "text"
            if isinstance(n,ast.Name):
                if n.id in ("true","false"):
                    return n.id,"truth"
                if scope.get(n.id) in TYPES:
                    return symbol(n.id),scope[n.id]
            if isinstance(n,ast.Subscript) and isinstance(n.value,ast.Name):
                index,kind=emit(n.slice)
                if kind!="number": self.fail("Vault index must be a number")
                return self.indexed(n.value.id,index,scope)
            if isinstance(n,ast.Attribute) and isinstance(n.value,ast.Name):
                record=scope.get(n.value.id)
                if record in self.records and n.attr in self.records[record]:
                    return self.member(n.value.id,n.attr),self.records[record][n.attr]
            if isinstance(n,ast.UnaryOp):
                value,kind=emit(n.operand)
                if isinstance(n.op,(ast.UAdd,ast.USub)) and kind=="number":
                    return "("+("+" if isinstance(n.op,ast.UAdd) else "-")+value+")",kind
                if isinstance(n.op,ast.Not) and kind=="truth":
                    return "(!"+value+")",kind
            if isinstance(n,ast.BinOp):
                a,ta=emit(n.left)
                b,tb=emit(n.right)
                if ta==tb=="number":
                    if isinstance(n.op,ast.Div):
                        return ("rt.divide(" if self.web else "rt::divide(")+a+", "+b+")","number"
                    ops={ast.Add:"+",ast.Sub:"-",ast.Mult:"*"}
                    if type(n.op) in ops:
                        return ("rt.finite(" if self.web else "rt::finite(")+a+" "+ops[type(n.op)]+" "+b+")","number"
                if ta==tb=="text" and isinstance(n.op,ast.Add):
                    return ("rt.join(" if self.web else "rt::join(")+a+", "+b+")","text"
            if isinstance(n,ast.Compare) and len(n.ops)==1:
                a,ta=emit(n.left)
                b,tb=emit(n.comparators[0])
                ops={ast.Eq:"==",ast.NotEq:"!=",ast.Lt:"<",ast.LtE:"<=",ast.Gt:">",ast.GtE:">="}
                if self.web: ops.update({ast.Eq:"===",ast.NotEq:"!=="})
                if ta==tb and type(n.ops[0]) in ops and (ta=="number" or isinstance(n.ops[0],(ast.Eq,ast.NotEq))):
                    return "("+a+" "+ops[type(n.ops[0])]+" "+b+")","truth"
            if isinstance(n,ast.BoolOp):
                values=[emit(x) for x in n.values]
                if all(t=="truth" for _,t in values):
                    return "("+(" && " if isinstance(n.op,ast.And) else " || ").join(v for v,_ in values)+")","truth"
            if calls and isinstance(n,ast.Call) and isinstance(n.func,ast.Name) and n.func.id in self.functions:
                inputs,result=self.functions[n.func.id]
                values=[emit(x) for x in n.args]
                if n.keywords or tuple(t for _,t in values)!=inputs:
                    self.fail("function input count or type does not match")
                return symbol(n.func.id)+"("+", ".join(v for v,_ in values)+")",result
            self.fail("unsupported expression or unknown name; check types and earlier declarations")
        return emit(tree)

    def let(self,line,scope,output,calls=True):
        m=re.fullmatch(r"skell let (\w+) = (.+)",line)
        if not m: self.fail("write skell let NAME = EXPRESSION")
        key,expr=m.groups()
        name=self.fresh(key,scope)
        value,kind=self.expression(expr,scope,calls)
        output.append(("let" if self.web else TYPES[kind])+" "+name+" = "+value+";")
        scope[key]=kind

    def feed(self,line):
        if self.ended: self.fail("nothing follows awaken")
        if self.block:
            kind,key,data=self.block
            if line=="skell end":
                if kind=="skeleton":
                    if not data: self.fail("skeleton needs at least one bone")
                    self.records[key]={k:t for k,(_,t) in data.items()}
                    if self.web:
                        self.declarations.append("class "+symbol(key)+" { constructor() {\n"+"\n".join(
                            "    this."+symbol(k)+" = "+v+";" for k,(v,t) in data.items())+"\n} }")
                    else:
                        self.declarations.append("struct "+symbol(key)+" {\n"+"\n".join(
                            "    "+TYPES[t]+" "+symbol(k)+" = "+v+";" for k,(v,t) in data.items())+"\n};")
                else:
                    args,scope,statements,result,returned=data
                    if not returned: self.fail("function needs skell return")
                    self.functions[key]=(tuple(t for _,t in args),result)
                    prefix = "function" if self.web else TYPES[result]
                    arguments = ", ".join(symbol(a) if self.web else TYPES[t]+" "+symbol(a) for a,t in args)
                    self.declarations.append(prefix+" "+symbol(key)+"("+arguments+") {\n"+"\n".join("    "+s for s in statements)+"\n}")
                self.block=None
                return
            if kind=="skeleton":
                m=re.fullmatch(r"bone (\w+) wakes (.+)",line)
                if not m: self.fail("use bone NAME wakes EXPRESSION")
                bone,value=m.groups()
                symbol(bone)
                if bone in data or len(data)>=32: self.fail("duplicate bone or too many bones")
                data[bone]=self.expression(value,{},False)
                return
            args,scope,statements,result,returned=data
            if returned: self.fail("skell return must be followed by skell end")
            if line.startswith("skell let "):
                self.let(line,scope,statements,False)
            elif line.startswith("skell return "):
                value,t=self.expression(line[len("skell return "):],scope,False)
                if t!=result: self.fail("return type does not match function result")
                statements.append("return "+value+";")
                data[4]=True
            else: self.fail("inside a function use skell let, skell return or skell end")
            return
        if line == "skell end":
            if not self.flow: self.fail("no open block to close")
            self.names = self.flow.pop()[1]
            self.main.append("}")
            return
        if line == "skell otherwise":
            if not self.flow or self.flow[-1][0] != "when" or self.flow[-1][2]:
                self.fail("skell otherwise requires an open skell when without an otherwise")
            self.flow[-1][2] = True
            self.names = self.flow[-1][1].copy()
            self.main.append("} else {")
            return
        if line.startswith("skell when "):
            if len(self.flow) >= 8: self.fail("at most eight nested blocks")
            cond,kind=self.expression(line[len("skell when "):],self.names)
            if kind!="truth": self.fail("skell when requires a truth expression")
            self.flow.append(["when",self.names,False])
            self.names=self.names.copy()
            self.main.append("if ("+cond+") {")
            return
        if line.startswith("skell repeat "):
            count=line[len("skell repeat "):]
            if not re.fullmatch(r"[0-9]{1,5}",count) or not 1<=int(count)<=10000:
                self.fail("skell repeat needs a literal count between 1 and 10000")
            if len(self.flow)>=8 or any(f[0]=="repeat" for f in self.flow):
                self.fail("nested repeats are not supported in Codex 1")
            self.loop_id+=1
            index="skelly_loop_"+str(self.loop_id)
            self.flow.append(["repeat",self.names,False])
            self.names=self.names.copy()
            self.main.append("for ("+("let" if self.web else "int")+" "+index+"=0; "+index+"<"+str(int(count))+"; ++"+index+") {")
            return
        if self.flow and (line.startswith("skeleton ") or line.startswith("skell function ")):
            self.fail("declare skeletons and functions outside control-flow blocks")
        if line.startswith("skeleton "):
            key=line[len("skeleton "):].strip()
            self.fresh(key,self.names)
            self.block=("skeleton",key,{})
        elif line.startswith("skell function "):
            m=re.fullmatch(r"skell function (\w+)(?: with (.+?))?(?: yields (number|truth|text))?",line)
            if not m: self.fail("write skell function NAME with INPUT, INPUT yields TYPE")
            key,inputs,result=m.groups()
            self.fresh(key,self.names)
            args=[]
            if inputs:
                for entry in inputs.split(","):
                    parts=entry.strip().split(" as ")
                    if len(parts)>2 or (len(parts)==2 and parts[1] not in TYPES):
                        self.fail("function input type must be number, truth or text")
                    args.append((parts[0],parts[1] if len(parts)==2 else "number"))
            scope={}
            if len(args)>8: self.fail("up to eight inputs allowed")
            for a,t in args:
                self.fresh(a,scope)
                scope[a]=t
            self.block=("function",key,[args,scope,[],result or "number",False])
        elif line.startswith("skell let "):
            self.let(line,self.names,self.main)
        elif line.startswith("skell raise "):
            m=re.fullmatch(r"skell raise (\w+) from (\w+)",line)
            if not m: self.fail("write skell raise NAME from SKELETON")
            key,record=m.groups()
            name=self.fresh(key,self.names)
            if record not in self.records: self.fail("unknown skeleton")
            self.main.append("let "+name+" = new "+symbol(record)+"();" if self.web else symbol(record)+" "+name+"{};")
            self.names[key]=record
        elif line.startswith("skell set "):
            m=re.fullmatch(r"skell set (\w+) = (.+)",line)
            if not m: self.fail("write skell set NAME = EXPRESSION")
            key,value=m.groups()
            v,t=self.expression(value,self.names)
            if self.names.get(key)!=t or t not in TYPES: self.fail("set requires an existing value of the same type")
            self.main.append(symbol(key)+" = "+v+";")
        elif line.startswith("skell carve "):
            m=re.fullmatch(r"skell carve (\w+)\.(\w+) = (.+)",line)
            if not m: self.fail("write skell carve NAME.BONE = EXPRESSION")
            key,bone,value=m.groups()
            if self.names.get(key) not in self.records or bone not in self.records[self.names[key]]:
                self.fail("unknown skeleton bone")
            v,t=self.expression(value,self.names)
            if t!=self.records[self.names[key]][bone]: self.fail("bone type cannot change")
            self.main.append(symbol(key)+"."+symbol(bone)+" = "+v+";")
        elif line.startswith("skell print "):
            v,t=self.expression(line[len("skell print "):],self.names)
            self.main.append("print("+v+");" if self.web else "std::cout << "+v+" << '\\n';")
        elif line=="awaken":
            if self.flow: self.fail("close control-flow blocks before awaken")
            self.ended=True
        else: self.fail("unknown sentence; use skeleton, skell function, skell let, skell raise, skell carve, skell print or awaken")

def compile_codex(source, target="cpp", relics=None):
    if target not in ("cpp","web"): raise SkellLangError("target must be cpp or web")
    if len(source.encode("utf-8"))>32768: raise SkellLangError("Codex source exceeds 32 KiB")
    rows=[(i,l.strip()) for i,l in enumerate(source.splitlines(),1) if l.strip() and not l.lstrip().startswith("#")]
    if rows and rows[0][1]=="skelly codex 2":
        from .soul import compile_soul
        return compile_soul(rows,target,relics)
    if not rows or rows[0][1]!="skelly codex 1": raise SkellLangError("begin with skelly codex 1 or 2")
    if len(rows)>256: raise SkellLangError("Codex supports at most 256 sentences")
    c=Compiler(target)
    for c.line,line in rows[1:]: c.feed(line)
    if c.block or c.flow or not c.ended: c.fail("close every block with skell end, then awaken")
    return render(c)

def render(c,version=1,quiet=False,relics=(),parallel=False):
    provenance = ["// Relic " + name + " SHA-256 " + digest for name,digest in relics]
    if c.web:
        return "\n".join([f"// Generated Skelly Codex {version} — JavaScript module", *provenance,
            "const rt = Object.freeze({",
            "  finite(x) { if (!Number.isFinite(x)) throw new Error('numeric overflow'); return x; },",
            "  divide(a,b) { if (b===0) throw new Error('division by zero'); return rt.finite(a/b); },",
            "  join(a,b) { const s=a+b; if (new TextEncoder().encode(s).length>4096) throw new Error('text limit'); return s; }",
            "});", *c.declarations, "export function awaken(print=console.log) {",
            *["    "+x for x in c.main], "}", ""])
    return "\n".join([f"// Generated Skelly Codex {version}", *provenance, "#include <cmath>", "#include <iostream>", "#include <memory>", "#include <utility>", *(["#include <array>"] if getattr(c,"vault_budget",0) else []), *(["#include <future>"] if parallel else []),
        "#include <stdexcept>", "#include <string>", "namespace rt {",
        "inline double finite(double x) { if (!std::isfinite(x)) throw std::runtime_error(\"numeric overflow\"); return x; }",
        "inline double divide(double a,double b) { if(b==0.0) throw std::runtime_error(\"division by zero\"); return finite(a/b); }",
        "inline std::string join(const std::string& a,const std::string& b) { if(a.size()+b.size()>4096) throw std::runtime_error(\"text limit\"); return a+b; }",
        "}", "namespace codex {", *c.declarations, "int run() {",
        *["    "+s for s in c.main], "    return 0;", "}", "}",
        ("int main() { try { return codex::run(); } catch(const std::exception&) { return 1; } }" if quiet else
         "int main() { try { std::cout << std::boolalpha; return codex::run(); } catch(const std::exception& e) { std::cerr << e.what() << '\\n'; return 1; } }"), ""])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path,nargs="?")
    p.add_argument("--check",action="store_true")
    p.add_argument("--target",choices=("cpp","web"),default="cpp")
    p.add_argument("--relic-root",type=Path,help="Explicit trusted directory containing pinned Crypt source")
    p.add_argument("--manifest",action="store_true",help="Emit Codex 2 typed contract manifest instead of code")
    a=p.parse_args()
    try:
        from .relic import directory_resolver
        resolver = directory_resolver(a.relic_root) if a.relic_root is not None else None
        source=read_source(a.source)
        if a.manifest:
            if len(source.encode("utf-8"))>32768: raise SkellLangError("Codex source exceeds 32 KiB")
            rows=[(i,l.strip()) for i,l in enumerate(source.splitlines(),1) if l.strip() and not l.lstrip().startswith("#")]
            if not rows or rows[0][1]!="skelly codex 2": raise SkellLangError("manifest requires Codex 2")
            from .soul import manifest_soul
            result=json.dumps(manifest_soul(rows,a.target,resolver),indent=2,sort_keys=True)+"\n"
        else:
            result=compile_codex(source,a.target,resolver)
        if not a.check:
            if a.output is None: raise SkellLangError("output required unless --check")
            with a.output.open("x",encoding="utf-8",newline="\n") as f: f.write(result)
    except (SkellLangError,OSError,UnicodeError) as exc:
        p.exit(1,f"Skelly Codex: {exc}\n")
if __name__=="__main__": main()
