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
def symbol(name):
    if not NAME.fullmatch(name):
        raise SkellLangError("names must start with a lowercase letter; use up to 32 letters, digits or underscores")
    return "sk_" + name

class Compiler:
    def __init__(self):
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
                    if len(n.value)>200 or any(not 32<=ord(c)<=126 for c in n.value):
                        self.fail("text must contain up to 200 printable ASCII characters")
                    return "std::string("+json.dumps(n.value)+")", "text"
            if isinstance(n,ast.Name):
                if n.id in ("true","false"):
                    return n.id,"truth"
                if scope.get(n.id) in TYPES:
                    return symbol(n.id),scope[n.id]
            if isinstance(n,ast.Attribute) and isinstance(n.value,ast.Name):
                record=scope.get(n.value.id)
                if record in self.records and n.attr in self.records[record]:
                    return symbol(n.value.id)+"."+symbol(n.attr),self.records[record][n.attr]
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
                        return "rt::divide("+a+", "+b+")","number"
                    ops={ast.Add:"+",ast.Sub:"-",ast.Mult:"*"}
                    if type(n.op) in ops:
                        return "rt::finite("+a+" "+ops[type(n.op)]+" "+b+")","number"
                if ta==tb=="text" and isinstance(n.op,ast.Add):
                    return "rt::join("+a+", "+b+")","text"
            if isinstance(n,ast.Compare) and len(n.ops)==1:
                a,ta=emit(n.left)
                b,tb=emit(n.comparators[0])
                ops={ast.Eq:"==",ast.NotEq:"!=",ast.Lt:"<",ast.LtE:"<=",ast.Gt:">",ast.GtE:">="}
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
        output.append(TYPES[kind]+" "+name+" = "+value+";")
        scope[key]=kind

    def feed(self,line):
        if self.ended: self.fail("nothing follows awaken")
        if self.block:
            kind,key,data=self.block
            if line=="skell end":
                if kind=="skeleton":
                    if not data: self.fail("skeleton needs at least one bone")
                    self.records[key]={k:t for k,(_,t) in data.items()}
                    self.declarations.append("struct "+symbol(key)+" {\n"+"\n".join(
                        "    "+TYPES[t]+" "+symbol(k)+" = "+v+";" for k,(v,t) in data.items())+"\n};")
                else:
                    args,scope,statements,result,returned=data
                    if not returned: self.fail("function needs skell return")
                    self.functions[key]=(tuple(t for _,t in args),result)
                    self.declarations.append(TYPES[result]+" "+symbol(key)+"("+", ".join(
                        TYPES[t]+" "+symbol(a) for a,t in args)+") {\n"+"\n".join("    "+s for s in statements)+"\n}")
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
            self.main.append(symbol(record)+" "+name+"{};")
            self.names[key]=record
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
            self.main.append("std::cout << "+v+" << '\\n';")
        elif line=="awaken":
            self.ended=True
        else: self.fail("unknown sentence; use skeleton, skell function, skell let, skell raise, skell carve, skell print or awaken")

def compile_codex(source):
    if len(source.encode("utf-8"))>32768: raise SkellLangError("Codex source exceeds 32 KiB")
    rows=[(i,l.strip()) for i,l in enumerate(source.splitlines(),1) if l.strip() and not l.lstrip().startswith("#")]
    if not rows or rows[0][1]!="skelly codex 1": raise SkellLangError("begin with skelly codex 1")
    if len(rows)>256: raise SkellLangError("Codex supports at most 256 sentences")
    c=Compiler()
    for c.line,line in rows[1:]: c.feed(line)
    if c.block or not c.ended: c.fail("close every block with skell end, then awaken")
    return "\n".join(["// Generated Skelly Codex 1", "#include <cmath>", "#include <iostream>",
        "#include <stdexcept>", "#include <string>", "namespace rt {",
        "inline double finite(double x) { if (!std::isfinite(x)) throw std::runtime_error(\"numeric overflow\"); return x; }",
        "inline double divide(double a,double b) { if(b==0.0) throw std::runtime_error(\"division by zero\"); return finite(a/b); }",
        "inline std::string join(const std::string& a,const std::string& b) { if(a.size()+b.size()>4096) throw std::runtime_error(\"text limit\"); return a+b; }",
        "}", "namespace codex {", *c.declarations, "int run() {",
        *["    "+s for s in c.main], "    return 0;", "}", "}",
        "int main() { try { std::cout << std::boolalpha; return codex::run(); } catch(const std::exception& e) { std::cerr << e.what() << '\\n'; return 1; } }", ""])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path,nargs="?")
    p.add_argument("--check",action="store_true")
    a=p.parse_args()
    try:
        result=compile_codex(read_source(a.source))
        if not a.check:
            if a.output is None: raise SkellLangError("output required unless --check")
            with a.output.open("x",encoding="utf-8",newline="\n") as f: f.write(result)
    except (SkellLangError,OSError,UnicodeError) as exc:
        p.exit(1,f"Skelly Codex: {exc}\n")
if __name__=="__main__": main()
