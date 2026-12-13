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

def emit(module):
    # Internal finite checker: abs(x) <= max-f64, otherwise trap.
    signature=lambda args,result:b"\x60"+vec([bytes([TYPE[t]]) for t in args])+vec([bytes([TYPE[result]])])
    types=[signature(("number",),"number")]
    bodies=[]
    check=b"\x00"+get(0)+b"\x99"+f64(sys.float_info.max)+b"\x65\x04\x40\x05\x00\x0b"+get(0)+b"\x0b"
    bodies.append(u(len(check))+check)
    indices={f.name:i+1 for i,f in enumerate(module.functions)}
    for f in module.functions:
        types.append(signature(tuple(t for _,t in f.inputs),f.result))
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
    return (b"\x00asm\x01\x00\x00\x00"+section(1,vec(types))
            +section(3,vec([u(i) for i in range(len(types))]))
            +section(7,vec(exports))+section(10,vec(bodies)))
