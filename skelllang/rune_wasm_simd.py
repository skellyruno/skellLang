"""Strict checked f64x2 bulk codegen (WebAssembly SIMD 1.0).

Only straight-line, numeric expression trees qualify. Unsupported functions
retain scalar batch execution. Each pair checks all inputs and intermediate
arithmetic results before storing. A trap invalidates the entire host result.
"""
import struct
import sys

OPS={"add":0xf0,"sub":0xf1,"mul":0xf2,"div":0xf3,
     "abs":0xec,"neg":0xed,"root":0xef}
CHECKED={"add","sub","mul","div","root"}


def eligible(f):
    def numeric(e):
        return e.kind=="number" and e.op in ({"const","local"}|OPS.keys()) and all(numeric(a) for a in e.args)
    return (f.result=="number" and all(t=="number" for _,t in f.inputs)
            and all(numeric(e) for _,e in f.locals) and numeric(f.returns))


def pair_loop(f, u, get, iconst, address, *, bound=None):
    """Return local declaration vector and a loop leaving index at scalar tail."""
    def op(n):return b"\xfd"+u(n)
    def set_(n):return b"\x21"+u(n)
    def tee(n):return b"\x22"+u(n)
    def constant(x):return op(12)+struct.pack("<dd",x,x)
    arity=len(f.inputs)
    first_vec=2+arity
    scope={key:first_vec+i for i,(key,_) in enumerate(f.inputs)}
    for key,_ in f.locals:scope[key]=first_vec+len(scope)
    mask=first_vec+len(scope)
    scratch=mask+1
    # Hoist all planar base addresses out of the hot pair loop.
    # local 1=index, locals 2..arity+1=plane bases.
    declarations=b"\x02"+u(1+arity)+b"\x7f"+u(len(scope)+2)+b"\x7b"
    def pair_address(plane):
        offset=get(1)+iconst(3)+b"\x74"
        return offset if plane==0 else get(1+plane)+offset+b"\x6a"
    max_finite=constant(sys.float_info.max)
    def checked(code):
        return (code+tee(scratch)+op(0xec)+max_finite+op(0x4b)
                +get(mask)+op(0x4e)+set_(mask)+get(scratch))
    def expr(e):
        if e.op=="const":return constant(e.value)
        if e.op=="local":return get(scope[e.value])
        code=b"".join(expr(a) for a in e.args)+op(OPS[e.op])
        return checked(code) if bound is None and e.op in CHECKED else code
    # Loop exits when fewer than two elements remain.
    code=b""
    for plane in range(1,arity+1):
        code+=get(0)+iconst(plane*8)+b"\x6c"+set_(1+plane)
    code+=b"\x02\x40\x03\x40"+get(1)+iconst(1)+b"\x6a"+get(0)+b"\x4f\x0d\x01"
    code+=op(12)+b"\xff"*16+set_(mask)
    for plane,(key,_) in enumerate(f.inputs):
        load=pair_address(plane)+op(0)+b"\x03\x00"
        if bound is None:
            code+=checked(load)+set_(scope[key])
        else:
            code+=load+tee(scope[key])+op(0xec)+constant(bound)+op(0x4b)
            code+=get(mask)+op(0x4e)+set_(mask)
    if bound is not None:
        # Failed guard exits the pair loop without advancing index or storing.
        # The original checked scalar tail handles all remaining elements.
        code+=get(mask)+op(195)+b"\x45\x0d\x01"
    for key,e in f.locals:code+=expr(e)+set_(scope[key])
    code+=expr(f.returns)+set_(scratch)
    if bound is None:
        code+=get(mask)+op(195)+b"\x45\x04\x40\x00\x0b"
    code+=pair_address(arity)+get(scratch)+op(11)+b"\x03\x00"
    code+=get(1)+iconst(2)+b"\x6a"+set_(1)+b"\x0c\x00\x0b\x0b"
    return declarations,code
