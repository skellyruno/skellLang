"""Independent exact certificate replay using sorted variable-string monomials.
This verifier does not call the discovery solver or its polynomial operations.
"""
import ast
MOD=2**32

def verify(expressions,relations):
    if not 1<=len(expressions)<=3 or len(relations)!=len(expressions):raise ValueError('certificate dimension')
    names='xyz'[:len(expressions)]
    def normalize(p):
        q={k:v%MOD for k,v in p.items() if v%MOD}
        if len(q)>64 or any(len(k)>8 for k in q):raise ValueError('certificate polynomial budget')
        return q
    def add(a,b,sign=1):
        r=a.copy()
        for k,v in b.items():r[k]=r.get(k,0)+sign*v
        return normalize(r)
    def mul(a,b):
        r={}
        for k,v in a.items():
            for l,w in b.items():
                key=''.join(sorted(k+l))
                if len(key)>8:raise ValueError('certificate degree')
                r[key]=r.get(key,0)+v*w
        return normalize(r)
    def parse(source):
        if len(source)>512:raise ValueError('source budget')
        tree=ast.parse(source,mode='eval')
        if sum(1 for _ in ast.walk(tree))>64:raise ValueError('AST budget')
        def visit(n):
            if isinstance(n,ast.Constant) and type(n.value) is int and 0<=n.value<MOD:return normalize({'':n.value})
            if isinstance(n,ast.Name) and n.id in names:return {n.id:1}
            if isinstance(n,ast.UnaryOp) and isinstance(n.op,ast.USub):return add({},visit(n.operand),-1)
            if isinstance(n,ast.BinOp) and isinstance(n.op,(ast.Add,ast.Sub,ast.Mult)):
                a,b=visit(n.left),visit(n.right)
                return mul(a,b) if isinstance(n.op,ast.Mult) else add(a,b,-1 if isinstance(n.op,ast.Sub) else 1)
            raise ValueError('unsupported certificate source')
        return visit(tree.body)
    maps=dict(zip(names,map(parse,expressions)))
    def transform(p):
        r={}
        for monomial,c in p.items():
            term={'':c}
            for var in monomial:term=mul(term,maps[var])
            r=add(r,term)
        return r
    for name,c in zip(names,relations):
        if not 1<=len(c)<=7 or any(type(v) is not int or not 0<=v<MOD for v in c):raise ValueError('certificate coefficients')
        value={name:1};total={}
        for v in c:
            total=add(total,normalize({k:x*v for k,x in value.items()}))
            value=transform(value)
        if total!=value:return False
    return True
