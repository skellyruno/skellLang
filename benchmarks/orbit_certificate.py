"""Independent exact certificate replay using sorted variable-string monomials.
This verifier does not call the discovery solver or its polynomial operations.
"""
import ast
MOD=2**32

def _check(expressions,identities):
    if not 1<=len(expressions)<=3:raise ValueError('certificate dimension')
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
    for index,coeffs in identities:
        if type(index) is not int or not 0<=index<len(names):raise ValueError('certificate coordinate')
        if not 1<=len(coeffs)<=10 or any(type(v) is not int or not 0<=v<MOD for v in coeffs):raise ValueError('certificate coefficients')
        value={names[index]:1};total={}
        for j,v in enumerate(coeffs):
            total=add(total,normalize({k:x*v for k,x in value.items()}))
            if j+1<len(coeffs):value=transform(value)
        if total:return False
    return True


def verify(expressions,relations):
    if len(relations)!=len(expressions):raise ValueError('certificate dimension')
    for c in relations:
        if not 1<=len(c)<=7 or any(type(v) is not int or not 0<=v<MOD for v in c):raise ValueError('certificate coefficients')
    return _check(expressions,[(i,[(-v)%MOD for v in c]+[1]) for i,c in enumerate(relations)])


def verify_periodic(expressions,certificate):
    # h=(T-aI)x; prove (T^p-I)h=0 and (a-1)h=0 independently.
    # Together these imply T^n x=a^n x+sum_{j<n}T^j h.
    if len(certificate)!=len(expressions):raise ValueError('certificate dimension')
    identities=[]
    for i,(a,p) in enumerate(certificate):
        if type(a) is not int or not 0<=a<MOD or type(p) is not int or p not in (1,2,4,8):raise ValueError('periodic certificate')
        c=[0]*(p+2)
        for j,v in ((p+1,1),(p,-a),(1,-1),(0,a)):c[j]=(c[j]+v)%MOD
        identities.extend(((i,c),(i,[-a*(a-1)%MOD,(a-1)%MOD])))
    return _check(expressions,identities)


def verify_geometric(expressions,certificate):
    return _periodic_identity(expressions,certificate,False)


def verify_weighted_periodic(expressions,certificate):
    return _periodic_identity(expressions,certificate,True)


def _periodic_identity(expressions,certificate,require_fixed):
    # h=(T-aI)x, T^p h=h and a^p h=h. Verify both polynomial
    # identities independently of the search and emitter.
    if len(certificate)!=len(expressions):raise ValueError('certificate dimension')
    identities=[]
    for i,(a,p) in enumerate(certificate):
        if type(a) is not int or not 0<=a<MOD or type(p) is not int or p not in (1,2,4,8):raise ValueError('weighted periodic certificate')
        c=[0]*(p+2)
        for j,v in ((p+1,1),(p,-a),(1,-1),(0,a)):c[j]=(c[j]+v)%MOD
        identities.append((i,c))
        if require_fixed:
            b=(pow(a,p,MOD)-1)%MOD
            identities.append((i,[-a*b%MOD,b]))
    return _check(expressions,identities)
