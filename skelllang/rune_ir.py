"""Rune 1: typed target-independent, bounded numeric expression IR."""
from __future__ import annotations
import ast
from dataclasses import dataclass, asdict, replace
import json
import math
import struct
import re
from . import SkellLangError
from .codex import NUMBER, symbol

KINDS=("number","truth")
BUILTINS={"abs":("number",),"root":("number",)}
OPS={ast.Add:"add",ast.Sub:"sub",ast.Mult:"mul",ast.Div:"div",
     ast.Eq:"eq",ast.NotEq:"ne",ast.Lt:"lt",ast.LtE:"le",ast.Gt:"gt",ast.GtE:"ge"}

from .typed_ir import Expr

@dataclass(frozen=True)
class Function:
    name: str
    inputs: tuple[tuple[str,str],...]
    result: str
    locals: tuple[tuple[str,Expr],...]
    returns: Expr

@dataclass(frozen=True)
class Module:
    functions: tuple[Function,...]
    exports: tuple[str,...]

def parse(source):
    from .kult import lower
    source=lower(source)
    if len(source.encode("utf-8"))>32768: raise SkellLangError("Rune source exceeds 32 KiB")
    rows=[(i,l.strip()) for i,l in enumerate(source.splitlines(),1) if l.strip() and not l.lstrip().startswith("#")]
    if not rows or rows[0][1] not in ("skelly rune 1","skelly rune 2") or len(rows)>256:
        raise SkellLangError("begin with skelly rune 1 or 2; maximum 256 sentences")
    rune2=rows[0][1]=="skelly rune 2"
    funcs={}
    costs={}
    exports=[]
    active=None
    ended=False
    line=1
    def fail(message): raise SkellLangError(f"line {line}: {message}")
    def name(key):
        symbol(key)
        if key in KINDS or key in BUILTINS or key in ("true","false") or (rune2 and key in ("when","then","otherwise","and","or","not")): fail("reserved Rune name")
        return key
    def expression(src,scope):
        if len(src)>512: fail("expression exceeds limit")
        if rune2:
            from .rune_parser import parse_expression
            return parse_expression(src,scope,funcs,fail)
        try: tree=ast.parse(src,mode="eval").body
        except (SyntaxError,ValueError,RecursionError): fail("invalid Rune expression")
        if sum(1 for _ in ast.walk(tree))>64: fail("expression exceeds node budget")
        def visit(n):
            if isinstance(n,ast.Constant) and type(n.value) in (int,float):
                token=ast.get_source_segment(src,n)
                if not token or not NUMBER.fullmatch(token): fail("invalid decimal")
                return Expr("const","number",value=float(token))
            if isinstance(n,ast.Name):
                if n.id in ("true","false"): return Expr("const","truth",value=n.id=="true")
                if n.id in scope: return Expr("local",scope[n.id],value=n.id)
            if isinstance(n,ast.UnaryOp):
                a=visit(n.operand)
                if isinstance(n.op,ast.Not) and a.kind=="truth": return Expr("not","truth",(a,))
                if isinstance(n.op,(ast.UAdd,ast.USub)) and a.kind=="number":
                    return a if isinstance(n.op,ast.UAdd) else Expr("neg","number",(a,))
            if isinstance(n,ast.BinOp) and type(n.op) in (ast.Add,ast.Sub,ast.Mult,ast.Div):
                a,b=visit(n.left),visit(n.right)
                if a.kind==b.kind=="number": return Expr(OPS[type(n.op)],"number",(a,b))
            if isinstance(n,ast.Compare) and len(n.ops)==1 and type(n.ops[0]) in OPS:
                a,b=visit(n.left),visit(n.comparators[0])
                op=OPS[type(n.ops[0])]
                if a.kind==b.kind and (a.kind=="number" or op in ("eq","ne")):
                    return Expr(op,"truth",(a,b))
            if isinstance(n,ast.BoolOp):
                args=tuple(visit(x) for x in n.values)
                if all(x.kind=="truth" for x in args):
                    return Expr("and" if isinstance(n.op,ast.And) else "or","truth",args)
            if isinstance(n,ast.IfExp):
                cond,a,b=visit(n.test),visit(n.body),visit(n.orelse)
                if cond.kind=="truth" and a.kind==b.kind: return Expr("choose",a.kind,(cond,a,b))
            if isinstance(n,ast.Call) and isinstance(n.func,ast.Name) and not n.keywords:
                key=n.func.id
                args=tuple(visit(x) for x in n.args)
                kinds=tuple(x.kind for x in args)
                if key in BUILTINS and kinds==BUILTINS[key]:
                    return Expr(key,"number",args)
                if key in funcs and kinds==tuple(t for _,t in funcs[key].inputs):
                    return Expr("call",funcs[key].result,args,key)
            fail("unknown expression or type mismatch")
        return visit(tree)
    def cost(e):
        return 1+sum(cost(a) for a in e.args)+(costs[e.value] if e.op=="call" else 0)
    for line,s in rows[1:]:
        if ended: fail("nothing follows awaken")
        if active is not None:
            key,inputs,result,scope,locals_,ret=active
            if s=="skell end":
                if ret is None: fail("function needs return")
                work=sum(cost(e) for _,e in locals_)+cost(ret)
                if work>100000: fail("expanded function work budget exceeded")
                costs[key]=work
                funcs[key]=Function(key,inputs,result,tuple(locals_),ret)
                active=None
            elif ret is not None: fail("return must end function")
            elif s.startswith("skell let "):
                m=re.fullmatch(r"skell let (\w+)(?: as (number|truth))? = (.+)",s)
                if not m: fail("invalid local")
                k,annotation,expr=m.groups()
                if annotation and not rune2: fail("typed locals require Rune 2")
                name(k)
                if k in scope or k in funcs or len(locals_)>=32: fail("duplicate or too many locals")
                e=expression(expr,scope)
                if annotation and annotation!=e.kind: fail("local type mismatch for "+k)
                scope[k]=e.kind
                locals_.append((k,e))
            elif s.startswith("skell return "):
                e=expression(s[len("skell return "):],scope)
                if e.kind!=result: fail("return type mismatch")
                active[5]=e
            else: fail("function supports skell let, skell return and skell end")
            continue
        m=re.fullmatch(r"skell (?:function|recipe) (\w+)(?: with (.+?))? yields (number|truth)",s)
        if m:
            key,raw,result=m.groups()
            name(key)
            if key in funcs or len(funcs)>=32: fail("duplicate or too many functions")
            inputs=[]
            if raw:
                for p in raw.split(","):
                    parts=p.strip().split(" as ")
                    if len(parts)!=2 or parts[1] not in KINDS: fail("parameter NAME as number or truth")
                    k,t=parts
                    name(k)
                    if k in funcs or any(a==k for a,_ in inputs): fail("duplicate or shadowing input")
                    inputs.append((k,t))
            if len(inputs)>8: fail("maximum eight inputs")
            active=[key,tuple(inputs),result,dict(inputs),[],None]
        elif s.startswith("reveal "):
            k=s[7:]
            if k not in funcs or k in exports: fail("reveal requires a unique declared function")
            exports.append(k)
        elif s=="awaken": ended=True
        else: fail("expected skell function, reveal or awaken")
    if active or not ended or not exports: fail("close functions, reveal at least one and awaken")
    return Module(tuple(funcs.values()),tuple(exports))

def verify(module):
    """Independently check the typed IR at the backend boundary."""
    def require(ok):
        if not ok: raise SkellLangError("invalid typed Rune IR")
    require(isinstance(module,Module) and 1<=len(module.functions)<=32)
    known={}
    costs={}
    def check(e,scope,depth=0):
        require(isinstance(e,Expr) and e.kind in KINDS and depth<=64)
        args=e.args
        require(isinstance(args,tuple))
        total=1
        if e.op=="const":
            require(not args and ((e.kind=="number" and type(e.value) is float and math.isfinite(e.value)) or
                                  (e.kind=="truth" and type(e.value) is bool)))
        elif e.op=="local":
            require(not args and isinstance(e.value,str) and scope.get(e.value)==e.kind)
        else:
            for a in args:
                total+=check(a,scope,depth+1)
                require(total<=100000)
            kinds=tuple(a.kind for a in args)
            if e.op=="call":
                require(isinstance(e.value,str) and e.value in known)
                target=known[e.value]
                require(kinds==tuple(t for _,t in target.inputs) and e.kind==target.result)
            else:
                require(e.value is None)
                if e.op in ("add","sub","mul","div"):
                    require(kinds==("number","number") and e.kind=="number")
                elif e.op in ("neg","abs","root"):
                    require(kinds==("number",) and e.kind=="number")
                elif e.op=="not":
                    require(kinds==("truth",) and e.kind=="truth")
                elif e.op in ("and","or"):
                    require(len(args)>=2 and all(t=="truth" for t in kinds) and e.kind=="truth")
                elif e.op in ("eq","ne","lt","le","gt","ge"):
                    require(len(args)==2 and kinds[0]==kinds[1] and e.kind=="truth" and
                            (kinds[0]=="number" or e.op in ("eq","ne")))
                elif e.op=="choose":
                    require(kinds==("truth",e.kind,e.kind))
                else: require(False)
        total+=costs[e.value] if e.op=="call" else 0
        require(total<=100000)
        return total
    for f in module.functions:
        require(isinstance(f,Function) and f.name not in known and f.result in KINDS and
                len(f.inputs)<=8 and len(f.locals)<=32)
        symbol(f.name)
        scope={}
        for key,kind in f.inputs:
            symbol(key); require(key not in scope and kind in KINDS)
            scope[key]=kind
        total=0
        for key,e in f.locals:
            symbol(key); require(key not in scope)
            total+=check(e,scope)
            scope[key]=e.kind
        total+=check(f.returns,scope)
        require(f.returns.kind==f.result and total<=100000)
        known[f.name]=f
        costs[f.name]=total
    require(bool(module.exports) and len(set(module.exports))==len(module.exports) and
            all(k in known for k in module.exports))
    return module

def optimize(module):
    """Fold finite constants and statically selected branches; never erase traps."""
    constants={}
    def fold(e):
        if e.op=="local" and e.value in constants: return constants[e.value]
        if e.op=="choose":
            cond=fold(e.args[0])
            if cond.op=="const": return fold(e.args[1] if cond.value else e.args[2])
        if e.op in ("and","or"):
            # Preserve order and earlier traps, discarding only unreachable operands.
            kept=[]
            identity=e.op=="and"
            for a in e.args:
                a=fold(a)
                if a.op=="const":
                    if a.value==identity: continue
                    kept.append(a)
                    break
                kept.append(a)
            if not kept: return Expr("const","truth",value=identity)
            if len(kept)==1: return kept[0]
            return replace(e,args=tuple(kept))
        args=tuple(fold(a) for a in e.args)
        e=replace(e,args=args)
        if not args or any(a.op!="const" for a in args) or e.op=="call": return e
        v=[a.value for a in args]
        try:
            f={"add":lambda:v[0]+v[1],"sub":lambda:v[0]-v[1],"mul":lambda:v[0]*v[1],
               "div":lambda:v[0]/v[1],"neg":lambda:-v[0],"abs":lambda:abs(v[0]),
               "root":lambda:math.sqrt(v[0]),"not":lambda:not v[0],
               "eq":lambda:v[0]==v[1],"ne":lambda:v[0]!=v[1],"lt":lambda:v[0]<v[1],
               "le":lambda:v[0]<=v[1],"gt":lambda:v[0]>v[1],"ge":lambda:v[0]>=v[1],
               "and":lambda:all(v),"or":lambda:any(v)}.get(e.op)
            if f is None: return e
            result=f()
            if e.kind=="number" and not math.isfinite(result): return e
            return Expr("const",e.kind,value=result)
        except (ValueError,ZeroDivisionError,OverflowError): return e
    optimized=[]
    for f in module.functions:
        constants.clear()
        locals_=[]
        for k,e in f.locals:
            e=fold(e)
            locals_.append((k,e))
            if e.op=="const": constants[k]=e
        result=fold(f.returns)
        used=set()
        def collect(e):
            if e.op=="local": used.add(e.value)
            for a in e.args: collect(a)
        collect(result)
        kept=[]
        for k,e in reversed(locals_):
            # Literal assignments cannot trap; other unused expressions can.
            if e.op=="const" and k not in used: continue
            kept.append((k,e))
            collect(e)
        optimized.append(replace(f,locals=tuple(reversed(kept)),returns=result))
    return eliminate_duplicate_expressions(Module(tuple(optimized),module.exports))


def eliminate_duplicate_expressions(module):
    """Reuse already-evaluated pure numeric expressions across eager locals.

    Never move computations across branches or discard their first evaluation.
    Exact floating-point literal bits distinguish signed zeros.
    """
    pure=frozenset(("const","local","add","sub","mul","div","neg","abs","root"))
    result=[]
    for f in module.functions:
        known={}
        aliases={}
        def key(e):
            if e.kind!="number" or e.op not in pure:return None
            if e.op=="const":return ("const",struct.pack(">d",e.value))
            if e.op=="local":return ("local",e.value)
            children=tuple(key(a) for a in e.args)
            return None if any(k is None for k in children) else (e.op,children)
        def reuse(e):
            if e.op=="local" and e.value in aliases:return aliases[e.value]
            if e.args:e=replace(e,args=tuple(reuse(a) for a in e.args))
            k=key(e)
            return known.get(k,e) if k is not None else e
        kept=[]
        for name,e in f.locals:
            e=reuse(e)
            if e.op=="local":
                aliases[name]=e
                continue
            kept.append((name,e))
            k=key(e)
            if k is not None and e.op!="const":
                known[k]=Expr("local",e.kind,value=name)
        result.append(replace(f,locals=tuple(kept),returns=reuse(f.returns)))
    return Module(tuple(result),module.exports)


def manifest(module):
    return json.dumps({"schema":"skelly-rune-ir-1",**asdict(module)},sort_keys=True,indent=2,allow_nan=False)+"\n"

def emit_text(module,web):
    def expr(e):
        a=[expr(x) for x in e.args]
        if e.op=="const":
            return ("true" if e.value else "false") if e.kind=="truth" else repr(e.value)
        if e.op=="local": return symbol(e.value)
        if e.op=="call": return symbol(e.value)+"("+", ".join(a)+")"
        if e.op=="choose": return "("+a[0]+" ? "+a[1]+" : "+a[2]+")"
        if e.op in ("and","or"): return "("+(" && " if e.op=="and" else " || ").join(a)+")"
        if e.op in ("not","neg"): return "("+("!" if e.op=="not" else "-")+"("+a[0]+"))"
        op={"add":"+","sub":"-","mul":"*","div":"/","eq":"===" if web else "==","ne":"!==" if web else "!=",
            "lt":"<","le":"<=","gt":">","ge":">="}.get(e.op)
        if e.op in ("abs","root"): return ("Math.abs" if web and e.op=="abs" else "std::abs" if e.op=="abs" else "rune_root")+"("+a[0]+")"
        if e.op=="div": return "rune_div("+", ".join(a)+")"
        out="("+a[0]+" "+op+" "+a[1]+")"
        return "rune_finite("+out+")" if e.kind=="number" else out
    if web:
        lines=["// Generated Rune 1","function rune_finite(x) { if (!Number.isFinite(x)) throw new RangeError('nonfinite number'); return x; }",
               "function rune_div(a,b) { return rune_finite(a/b); }","function rune_root(a) { return rune_finite(Math.sqrt(a)); }"]
    else:
        lines=["// Generated Rune 1","#pragma once","#include <cmath>","#include <stdexcept>","namespace skelly_rune {",
               "inline double rune_finite(double x) { if (!std::isfinite(x)) throw std::range_error(\"nonfinite number\"); return x; }",
               "inline double rune_div(double a,double b) { if (b==0) throw std::range_error(\"division by zero\"); return rune_finite(a/b); }",
               "inline double rune_root(double a) { return rune_finite(std::sqrt(a)); }"]
    typ={"number":"double","truth":"bool"}
    for f in module.functions:
        args=", ".join(symbol(k) if web else typ[t]+" "+symbol(k) for k,t in f.inputs)
        prefix="function " if web else "inline "+typ[f.result]+" "
        lines.append(prefix+symbol(f.name)+"("+args+") {")
        for k,t in f.inputs:
            if t=="number": lines.append("  rune_finite("+symbol(k)+");")
            elif web: lines.append("  if (typeof "+symbol(k)+" !== 'boolean') throw new TypeError('truth input');")
        for k,e in f.locals:
            lines.append("  "+("const" if web else "const "+typ[e.kind])+" "+symbol(k)+" = "+expr(e)+";")
        lines.extend(["  return "+expr(f.returns)+";","}"])
    if web:
        lines.append("export {"+", ".join(symbol(k)+" as "+k for k in module.exports)+"};")
    else: lines.append("} // namespace skelly_rune")
    return "\n".join(lines)+"\n"
