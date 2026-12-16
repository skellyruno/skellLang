"""Bounded exact algebraic synthesis of an approximate affine recurrence jump.
Input grammar: finite decimal literals, state, rate, +, -, *, unary minus.
Extract rational coefficients; reject nonlinear state dependence. Emit Rune 2
candidate with explicit bounded stable-map domain. NOT a strict-FP rewrite.
"""
import ast
import re
from fractions import Fraction
from pathlib import Path
import sys

def discover(expression):
    if len(expression)>512:raise ValueError('source budget')
    tree=ast.parse(expression,mode='eval')
    if sum(1 for _ in ast.walk(tree))>64: raise ValueError('expression budget')
    def add(a,b,sign=1):
        c=dict(a)
        for k,v in b.items():c[k]=c.get(k,Fraction(0))+sign*v
        return {k:v for k,v in c.items() if v}
    def visit(n):
        if isinstance(n,ast.Constant) and type(n.value) in (int,float):
            literal=ast.get_source_segment(expression,n)
            if not literal or len(literal)>24 or not re.fullmatch(r'(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)',literal):raise ValueError('decimal literal')
            q=Fraction(literal);return {(0,0):q} if q else {}
        if isinstance(n,ast.Name) and n.id in ('state','rate'):return {(1,0) if n.id=='state' else (0,1):Fraction(1)}
        if isinstance(n,ast.UnaryOp) and isinstance(n.op,ast.USub):return {k:-v for k,v in visit(n.operand).items()}
        if isinstance(n,ast.BinOp) and isinstance(n.op,(ast.Add,ast.Sub,ast.Mult)):
            a,b=visit(n.left),visit(n.right)
            if isinstance(n.op,ast.Add):return add(a,b)
            if isinstance(n.op,ast.Sub):return add(a,b,-1)
            c={}
            for (i,j),v in a.items():
                for (k,l),w in b.items():
                    if i+k+j+l>8:raise ValueError('degree budget')
                    key=(i+k,j+l);c[key]=c.get(key,Fraction(0))+v*w
            return {k:v for k,v in c.items() if v}
        raise ValueError('unsupported expression')
    p=visit(tree.body)
    if any(i>1 for i,j in p):raise ValueError('nonaffine recurrence')
    if any(abs(v.numerator)>2**32 or v.denominator>2**32 for v in p.values()):raise ValueError('coefficient budget')
    return ({j:v for (i,j),v in p.items() if i==1},{j:v for (i,j),v in p.items() if i==0})

def rune_poly(p):
    terms=[]
    for j,v in sorted(p.items()):
        c=str(v.numerator) if v.denominator==1 else '('+str(v.numerator)+'/'+str(v.denominator)+')'
        terms.append('('+c+''.join('*rate' for _ in range(j))+')')
    return '+'.join(terms) or '0'

def emit(expression):
    a,b=discover(expression)
    return f'''skelly rune 2
# Generated exact-real affine composition; approximate binary64 semantics.
# Only admitted for n<=1024, initial in [-1,1], stable affine map.
# Out-of-range finite domain returns -2; invalid u32 count traps.
skell recipe jump with count as number, initial as number, rate as number yields number
skell let n as u32 = count
skell let alpha = {rune_poly(a)}
skell let beta = {rune_poly(b)}
skell if n > 1024 or initial < -1 or initial > 1 or alpha < 0 or alpha > 1 or abs(beta) > 1-alpha
    skell exit -2
skell endif
skell if n < 1
    skell exit initial
skell endif
skell var result = initial
skell var aa = alpha
skell var bb = beta
skell var bit = 1
skell repeat 11 limit 11
    skell if and32(n,bit) > 0
        skell set result = aa*result+bb
    skell endif
    skell set bb = aa*bb+bb
    skell set aa = aa*aa
    skell set bit = bit*2
skell endrepeat
skell return result
skell end
reveal jump
awaken
'''

if __name__=='__main__':
    expr='state-rate*(1.5*(state*0.75-0.375))'
    assert discover(expr)==({0:Fraction(1),1:Fraction(-9,8)},{1:Fraction(9,16)})
    for bad in ['state*state','state/rate','root(state)','state**2']:
        try:discover(bad)
        except ValueError:pass
        else:raise AssertionError(bad)
    Path(sys.argv[1]).write_text(emit(expr))
