"""Bounded straight-line call fusion and conservative finite-range proofs.

Only used by the opt-in FLASH backend. The original verified scalar function
is always available for inputs outside the guarded domain.
"""
from dataclasses import replace
import math
import struct
from .typed_ir import Expr

ARITHMETIC=frozenset(("add","sub","mul","div","neg","abs","root"))
SAFE=frozenset(("add","sub","mul","neg","abs"))
MAX_NODES=512
MAX_LOCALS=128


def fuse(f, functions, *, eliminate_duplicates=True):
    """Inline numeric calls once per occurrence, keeping eager local evaluation."""
    if f.result!="number" or any(t!="number" for _,t in f.inputs):
        return None
    locals_=[]
    computed={}
    nodes=0
    def save(e):
        # All operands are immutable SSA locals or literals. Use the exact
        # binary64 bits, not float equality (which conflates +/- zero).
        signature=(e.op,tuple((a.op,struct.pack(">d",a.value) if a.op=="const" else a.value)
                              for a in e.args))
        if eliminate_duplicates and signature in computed:
            return computed[signature]
        if len(locals_)>=MAX_LOCALS:
            raise ValueError("fusion budget")
        key="__flash"+str(len(locals_))
        locals_.append((key,e))
        result=Expr("local","number",value=key)
        computed[signature]=result
        return result
    def expand(e,scope,depth=0):
        nonlocal nodes
        nodes+=1
        if nodes>MAX_NODES or depth>64 or e.kind!="number":
            raise ValueError("fusion budget or type")
        if e.op=="const":return e
        if e.op=="local":return scope[e.value]
        if e.op not in ARITHMETIC and e.op!="call":
            raise ValueError("unsupported fusion")
        args=tuple(expand(a,scope,depth+1) for a in e.args)
        if e.op=="call":
            callee=functions[e.value]
            if callee.result!="number" or any(t!="number" for _,t in callee.inputs):
                raise ValueError("unsupported call")
            sub={key:a for (key,_),a in zip(callee.inputs,args)}
            for key,value in callee.locals:
                sub[key]=expand(value,sub,depth+1)
            return expand(callee.returns,sub,depth+1)
        # Each potentially trapping operation is retained, even if unused.
        return save(replace(e,args=args))
    try:
        scope={key:Expr("local","number",value=key) for key,_ in f.inputs}
        for key,e in f.locals:scope[key]=expand(e,scope)
        result=expand(f.returns,scope)
        return replace(f,locals=tuple(locals_),returns=result)
    except ValueError:
        return None


def finite_bound(f):
    """Prove that |input| <= 2**128 implies every operation is finite.

    Track an inclusive power-of-two magnitude bound. For rounding near
    subnormal values round the bound up to the smallest positive float.
    Restrict to +, -, *, negation and abs; division/root require checks.
    No assumptions about user data are made without the runtime guard.
    """
    scope={key:128 for key,_ in f.inputs}
    def bound(e):
        if e.op=="const":
            return max(-1074,math.frexp(abs(e.value))[1])
        if e.op=="local":return scope[e.value]
        if e.op not in SAFE:raise ValueError("not provable")
        args=[bound(a) for a in e.args]
        result=(max(args)+1 if e.op in ("add","sub") else
                sum(args) if e.op=="mul" else args[0])
        result=max(-1074,result)
        if result>1023:raise ValueError("overflow cannot be ruled out")
        return result
    try:
        for key,e in f.locals:scope[key]=bound(e)
        bound(f.returns)
    except ValueError:
        return None
    return math.ldexp(1.0,128)
