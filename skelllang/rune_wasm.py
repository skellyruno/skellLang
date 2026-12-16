"""Direct WebAssembly MVP binary emitter for typed Rune numeric IR."""
import struct
import sys

TYPE={"number":0x7c,"truth":0x7f}
F64={"add":0xa0,"sub":0xa1,"mul":0xa2,"div":0xa3,"eq":0x61,"ne":0x62,
     "lt":0x63,"gt":0x64,"le":0x65,"ge":0x66,"neg":0x9a,"abs":0x99,"root":0x9f}

def u(n):
    out=bytearray()
    while n>=128:
        out.append((n&127)|128)
        n>>=7
    out.append(n)
    return bytes(out)

def vec(items):
    return u(len(items))+b"".join(items)

def section(tag,data): return bytes([tag])+u(len(data))+data
def f64(x): return b"\x44"+struct.pack("<d",x)
def get(i): return b"\x20"+u(i)
def call(i): return b"\x10"+u(i)

def emit(module, *, optimize=False, batch=False, simd=False, flash=False):
    from . import rune_wasm_simd, rune_flash
    # Retain only reachable functions in their original order.
    functions=module.functions
    if optimize:
        needed=set(module.exports)
        def visit(e):
            if e.op=='call': needed.add(e.value)
            for a in e.args: visit(a)
        for f in reversed(functions):
            if f.name in needed:
                for _,e in f.locals: visit(e)
                visit(f.returns)
        functions=tuple(f for f in functions if f.name in needed)
    # Internal finite checker: abs(x) <= max-f64, otherwise trap.
    signature=lambda args,result:b"\x60"+vec([bytes([TYPE[t]]) for t in args])+vec([bytes([TYPE[result]])])
    types=[signature(("number",),"number")]
    type_indices=[0]
    def add_type(sig):
        if optimize and sig in types: return types.index(sig)
        types.append(sig)
        return len(types)-1
    bodies=[]
    check=b"\x00"+get(0)+b"\x99"+f64(sys.float_info.max)+b"\x65\x04\x40\x05\x00\x0b"+get(0)+b"\x0b"
    bodies.append(u(len(check))+check)
    indices={f.name:i+1 for i,f in enumerate(functions)}
    for f in functions:
        type_indices.append(add_type(signature(tuple(t for _,t in f.inputs),f.result)))
        locals_={k:i for i,(k,_) in enumerate(f.inputs)}
        local_types=[]
        for k,e in f.locals:
            locals_[k]=len(locals_)
            local_types.append(b"\x01"+bytes([TYPE[e.kind]]))
        def expr(e):
            if e.op=="const":
                return b"\x41"+bytes([int(e.value)]) if e.kind=="truth" else f64(e.value)
            if e.op=="local": return get(locals_[e.value])
            if e.op=="call": return b"".join(expr(a) for a in e.args)+call(indices[e.value])
            if e.op=="choose":
                a,b,c=e.args
                return expr(a)+b"\x04"+bytes([TYPE[e.kind]])+expr(b)+b"\x05"+expr(c)+b"\x0b"
            if e.op in ("and","or"):
                def chain(args):
                    if len(args)==1: return expr(args[0])
                    yes,no=(chain(args[1:]),b"\x41\x00") if e.op=="and" else (b"\x41\x01",chain(args[1:]))
                    return expr(args[0])+b"\x04\x7f"+yes+b"\x05"+no+b"\x0b"
                return chain(e.args)
            if e.op=="not": return expr(e.args[0])+b"\x45"
            op=(0x46 if e.op=="eq" else 0x47) if e.op in ("eq","ne") and e.args[0].kind=="truth" else F64[e.op]
            result=b"".join(expr(a) for a in e.args)+bytes([op])
            return result+call(0) if e.op in ("add","sub","mul","div","root") else result
        code=vec(local_types)
        for i,(_,t) in enumerate(f.inputs):
            # Internal calls receive only checked typed values.
            if optimize and f.name not in module.exports: continue
            if t=="number": code+=get(i)+call(0)+b"\x1a"
            else:
                # Require canonical truth 0/1 after host ABI coercion.
                code+=get(i)+b"\x41\x01\x4b\x04\x40\x00\x0b"
        for k,e in f.locals: code+=expr(e)+b"\x21"+u(locals_[k])
        code+=expr(f.returns)+b"\x0b"
        bodies.append(u(len(code))+code)
    exports=[]
    for key in module.exports:
        n=key.encode("ascii")
        exports.append(u(len(n))+n+b"\x00"+u(indices[key]))
    memory=b""
    if batch:
        # Fixed 1 MiB arena; planar inputs followed by output.
        pages=16
        memory=section(5,vec([b"\x01"+u(pages)+u(pages)]))
        name=b"batch.memory"
        exports.append(u(len(name))+name+b"\x02\x00")
        for f in functions:
            arity=len(f.inputs)
            if f.name not in module.exports or not arity or f.result!="number" or any(t!="number" for _,t in f.inputs):
                continue
            idx=len(bodies)
            type_indices.append(add_type(b"\x60\x01\x7f\x00"))
            def iconst(n):
                raw=u(n)
                if raw[-1]&64:raw=raw[:-1]+bytes([raw[-1]|128,0])
                return b"\x41"+raw
            limit=pages*65536//(8*(arity+1))
            def address(plane):
                return get(0)+iconst(plane)+b"\x6c"+get(1)+b"\x6a"+iconst(3)+b"\x74"
            declarations,pairs=b"\x01\x01\x7f",b""
            candidate=f
            if flash:
                candidate=rune_flash.fuse(f,{fn.name:fn for fn in functions}) or f
            if simd and rune_wasm_simd.eligible(candidate):
                bound=rune_flash.finite_bound(candidate) if flash else None
                declarations,pairs=rune_wasm_simd.pair_loop(candidate,u,get,iconst,address,bound=bound)
            # Bounds before all memory operations, even the vector path.
            code=declarations+get(0)+iconst(limit)+b"\x4b\x04\x40\x00\x0b"
            code+=pairs
            code+=b"\x02\x40\x03\x40"+get(1)+get(0)+b"\x4f\x0d\x01"
            code+=address(arity)
            for plane in range(arity):
                code+=address(plane)+b"\x2b\x03\x00"
            code+=call(indices[f.name])+b"\x39\x03\x00"
            code+=get(1)+iconst(1)+b"\x6a\x21\x01\x0c\x00\x0b\x0b\x0b"
            bodies.append(u(len(code))+code)
            name=("batch."+f.name).encode("ascii")
            exports.append(u(len(name))+name+b"\x00"+u(idx))
    return (b"\x00asm\x01\x00\x00\x00"+section(1,vec(types))
            +section(3,vec([u(i) for i in type_indices]))+memory
            +section(7,vec(exports))+section(10,vec(bodies)))
