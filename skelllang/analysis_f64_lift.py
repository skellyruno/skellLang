"""Recover bounded straight-line scalar DSP kernels from owned SysV x86-64 code.

Only register-register binary64 add/sub/mul and scalar-lane copies are
supported. No memory, control flow (except final RET), integer operations,
external calls, executable loading, or arbitrary binary analysis.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Step:
    op: str
    left: int
    right: int
    kind: str = 'number'


@dataclass(frozen=True)
class Kernel:
    arity: int
    steps: tuple[Step, ...]
    result: int

    def evaluate(self, *args):
        if len(args) != self.arity or any(type(a) not in (int, float) for a in args):
            raise ValueError('invalid numeric inputs')
        values = list(map(float, args))
        for step in self.steps:
            a,b = values[step.left],values[step.right]
            values.append(a+b if step.op == 'add' else a-b if step.op == 'sub' else a*b)
        return values[self.result]

    def rune_source(self):
        args = ', '.join(f'a{i} as number' for i in range(self.arity))
        rows = ['skelly rune 1', f'skell function recovered with {args} yields number']
        names = [f'a{i}' for i in range(self.arity)]
        symbols = {'add':'+','sub':'-','mul':'*'}
        for i,s in enumerate(self.steps):
            name=f'v{i}'
            rows.append(f'skell let {name} = {names[s.left]} {symbols[s.op]} {names[s.right]}')
            names.append(name)
        return '\n'.join(rows+['skell return '+names[self.result], 'skell end','reveal recovered','awaken',''])


def lift(code, arity):
    """Accept only an exact function-byte range supplied by the fixture owner."""
    if type(code) is not bytes or not 1 <= len(code) <= 257 or type(arity) is not int or not 1 <= arity <= 4:
        raise ValueError('invalid function extent or signature')
    reg = dict(enumerate(range(arity)))
    steps=[]
    i=0
    while i<len(code):
        if code[i]==0xc3:
            if i!=len(code)-1 or 0 not in reg:
                raise ValueError('invalid return')
            return Kernel(arity,tuple(steps),reg[0])
        prefix=code[i] if code[i] in (0xf2,0x66) else None
        if prefix is not None: i+=1
        if i+3>len(code) or code[i]!=0x0f:
            raise ValueError('unsupported instruction')
        opcode,mod=code[i+1:i+3]; i+=3
        if mod&0xc0!=0xc0:
            raise ValueError('memory operand unsupported')
        dst,src=(mod>>3)&7,mod&7
        if ((prefix==0xf2 and opcode in (0x10,0x11)) or
            (prefix in (None,0x66) and opcode in (0x28,0x29))):
            if opcode in (0x11,0x29): dst,src=src,dst
            if src not in reg: raise ValueError('undefined register')
            reg[dst]=reg[src]
        elif prefix==0xf2 and opcode in (0x58,0x5c,0x59):
            if dst not in reg or src not in reg: raise ValueError('undefined register')
            steps.append(Step({0x58:'add',0x5c:'sub',0x59:'mul'}[opcode],reg[dst],reg[src]))
            reg[dst]=arity+len(steps)-1
        else:
            raise ValueError('unsupported instruction')
    raise ValueError('missing return')
