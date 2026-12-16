"""Exact modular recurrence discovery, with a bounded unit-pivot proof search.
A monic relation among polynomial observables implies a recurrence for all
states and counts. No extrapolation from sampled values is used.
"""
try:
    from .finite_difference import Orbit, MASK
except ImportError:
    from finite_difference import Orbit, MASK
import itertools

MAX_RELATION=3

def parsed(expressions):
    # Share the existing bounded grammar, not its finite-difference search.
    p=Orbit.__new__(Orbit)
    if not 1<=len(expressions)<=3:raise ValueError('state dimension')
    p.names=('x','y','z')[:len(expressions)]
    p.zero=(0,)*len(expressions)
    p.basis=[{tuple(int(i==j) for i in range(len(expressions))):1} for j in range(len(expressions))]
    p.maps=[p.parse(e) for e in expressions]
    return p

def solve(columns,target):
    """Only divide by units (odd elements). Refuse underdetermined pivots."""
    keys=sorted(set(target).union(*(set(p) for p in columns)))
    d=len(columns)
    a=[[p.get(k,0) for p in columns]+[target.get(k,0)] for k in keys]
    for j in range(d):
        pivot=next((i for i in range(j,len(a)) if a[i][j]&1),None)
        if pivot is None:return "rank-deficient"
        a[j],a[pivot]=a[pivot],a[j]
        inv=pow(a[j][j],-1,1<<32)
        a[j]=[(v*inv)&MASK for v in a[j]]
        for i,row in enumerate(a):
            if i==j:continue
            f=row[j]
            a[i]=[(v-f*w)&MASK for v,w in zip(row,a[j])]
    if any(row[-1] for row in a[d:]):return None
    c=tuple(row[-1] for row in a[:d])
    if any((sum(p.get(k,0)*v for p,v in zip(columns,c))-target.get(k,0))&MASK for k in keys):raise AssertionError('relation residual')
    return c

def closure_relation(p,basis):
    """Find a finite invariant monomial span; division-free determinant.
    Cayley-Hamilton holds over the commutative ring Z/(2**32).
    """
    keys=list(basis);images=[]
    for k in keys:
        image=p.substitute({k:1});images.append(image)
        for term in image:
            if term not in keys:keys.append(term)
        if len(keys)>MAX_RELATION:raise ValueError('monomial closure budget')
    d=len(keys)
    # det(tI-M) using the Leibniz formula, at most 3! terms.
    a=[[image.get(k,0) for k in keys] for image in images]
    polynomial=[0]*(d+1)
    for perm in itertools.permutations(range(d)):
        sign=(-1)**sum(perm[i]>perm[j] for i in range(d) for j in range(i+1,d))
        term=[sign]
        for i,j in enumerate(perm):
            new=[0]*(len(term)+1)
            for k,c in enumerate(term):
                new[k]=(new[k]-c*a[i][j])&MASK
                if i==j:new[k+1]=(new[k+1]+c)&MASK
            term=new
        polynomial=[(x+y)&MASK for x,y in zip(polynomial,term)]
    if polynomial[-1]!=1:raise AssertionError('nonmonic characteristic polynomial')
    return tuple(-c&MASK for c in polynomial[:-1])

class LinearOrbit:
    def __init__(self,expressions,method='auto',meter=None):
        if method not in ('auto','unit','closure'):raise ValueError('relation method')
        self.expressions=tuple(expressions)
        self.p=parsed(expressions)
        self.relations=[];self.substitutions=0;self.methods=[]
        raw=self.p.substitute
        def transform(p):
            self.substitutions+=1
            if meter is not None:meter[0]+=1
            return raw(p)
        self.p.substitute=transform
        for basis in self.p.basis:
            seq=[basis];c=None;used='unit'
            if method!='closure':
                for d in range(1,MAX_RELATION+1):
                    seq.append(self.p.substitute(seq[-1]))
                    c=solve(seq[:-1],seq[-1])
                    if c=="rank-deficient":c=None;break
                    if c is not None:break
            if c is None:
                if method=='unit':raise ValueError('no bounded monic unit-pivot recurrence')
                used='closure';c=closure_relation(self.p,basis)
            while len(seq)<=len(c):seq.append(self.p.substitute(seq[-1]))
            residual=seq[len(c)]
            for k,coeff in enumerate(c):residual=self.p.add(residual,{m:v*coeff&MASK for m,v in seq[k].items()},-1)
            if residual:raise AssertionError('relation residual')
            self.relations.append((c,seq[:len(c)]));self.methods.append(used)
    def certificate(self):return [list(c) for c,_ in self.relations]
    def emit(self,right=False):
        # Powers of t in R[t]/(t^d-sum(c_i*t^i)). 64-bit wrap preserves
        # the low word; no floating point arithmetic in the recurrence.
        funcs=[];exports=[];helpers={}
        def w(v):return str(v) if v<1000000000 else f'add32(mul32({v>>16},65536),{v&65535})'
        def lit(v):return f'pack64(0,{w(v&MASK)})'
        def plus(terms):return '+'.join(terms) or lit(0)
        def product(terms):return '*'.join(terms) or lit(1)
        def polynomial(p):
            terms=[]
            for powers,c in sorted(p.items()):
                factors=[lit(c)] if c!=1 or not sum(powers) else []
                for n,k in zip(self.p.names,powers):factors+=['v'+n]*k
                terms.append('('+product(factors)+')')
            return plus(terms)
        for out,(c,seq) in enumerate(self.relations):
            d=len(c)
            if c not in helpers:
                tag=len(helpers);helpers[c]=tag
                # Reduction table t^k, k<=2*d-2, exact modular coefficients.
                powers=[tuple(int(i==j) for i in range(d)) for j in range(d)]
                for _ in range(d,2*d-1):
                    p=powers[-1];powers.append(tuple(((p[i-1] if i else 0)+p[-1]*c[i])&MASK for i in range(d)))
                args=', '.join(f'r{i} as u64' for i in range(d))
                for j in range(d):
                    terms=[]
                    for a in range(d):
                        for b in range(a,d):
                            v=(powers[a+b][j]*(1 if a==b else 2))&MASK
                            if v:terms.append(product(([lit(v)] if v!=1 else [])+[f'r{a}',f'r{b}']))
                    funcs.append(f'skell recipe square{tag}_{j} with {args} yields u64\nskell return {plus(terms)}\nskell end')
                # Left-to-right exponentiation; multiplication by t uses
                # the monic recurrence directly, no general matrix product.
                params='count as u64, '+', '.join(f's{i} as u64' for i in range(d))
                lines=[f'skell recipe power{tag} with {params} yields u64','skell var n = count','skell var active = false']
                for j in range(d):lines.append(f'skell var r{j} = {lit(int(j==0))}')
                for j in range(d):lines.append(f'skell var q{j} = {lit(0)}')
                lines+=['skell repeat 32 limit 32',f'    skell if and64(n,{lit(1<<31)}) > {lit(0)} or active','        skell set active = true']
                call=','.join(f'r{j}' for j in range(d))
                for j in range(d):lines.append(f'        skell set q{j} = square{tag}_{j}({call})')
                # q is the squared coefficient vector, multiply by t iff bit set.
                lines+=[f'        skell if and64(n,{lit(1<<31)}) > {lit(0)}']
                for j in range(d):lines.append(f'            skell set r{j} = '+plus(([f'q{j-1}'] if j else [])+([product(([lit(c[j])] if c[j]!=1 else [])+[f'q{d-1}'])] if c[j] else [])))
                lines+=['        skell else']
                for j in range(d):lines.append(f'            skell set r{j} = q{j}')
                lines+=['        skell endif','    skell endif','    skell set n = shl64(n,pack64(0,1))','skell endrepeat','skell return '+plus([f'r{j}*s{j}' for j in range(d)]),'skell end']
                if right:
                    args2=', '.join([f'r{i} as u64' for i in range(d)]+[f'b{i} as u64' for i in range(d)])
                    for j in range(d):
                        terms=[]
                        for a in range(d):
                            for b in range(d):
                                v=powers[a+b][j]
                                if v:terms.append(product(([lit(v)] if v!=1 else [])+[f'r{a}',f'b{b}']))
                        # Keep the frontend's expression node bound by chunks.
                        chunk_names=[];body=[]
                        for k in range(0,len(terms),3):
                            tmp=f'part{k//3}';chunk_names.append(tmp);body.append(f'skell let {tmp} = '+plus(terms[k:k+3]))
                        funcs.append('\n'.join([f'skell recipe multiply{tag}_{j} with {args2} yields u64']+body+['skell return '+plus(chunk_names),'skell end']))
                    result=plus([f'r{j}*s{j}' for j in range(d)])
                    lines=[f'skell recipe power{tag} with {params} yields u64','skell var n = count']
                    for j in range(d):lines.append(f'skell var r{j} = {lit(int(j==0))}')
                    for j in range(d):lines.append(f'skell var b{j} = {lit(c[j] if d==1 else int(j==1))}')
                    for j in range(d):lines.append(f'skell var q{j} = {lit(0)}')
                    lines+=['skell repeat 32 limit 32',f'    skell if n == {lit(0)}',f'        skell exit {result}','    skell endif',f'    skell if and64(n,{lit(1)}) > {lit(0)}']
                    call=','.join([f'r{j}' for j in range(d)]+[f'b{j}' for j in range(d)])
                    for j in range(d):lines.append(f'        skell set q{j} = multiply{tag}_{j}({call})')
                    for j in range(d):lines.append(f'        skell set r{j} = q{j}')
                    lines+=['    skell endif','    skell set n = shr64(n,pack64(0,1))']
                    call=','.join(f'b{j}' for j in range(d))
                    for j in range(d):lines.append(f'    skell set q{j} = square{tag}_{j}({call})')
                    for j in range(d):lines.append(f'    skell set b{j} = q{j}')
                    lines+=['skell endrepeat','skell return '+result,'skell end']
                funcs.append('\n'.join(lines))
            tag=helpers[c];name=f'jump{out}'
            params='count as number, '+', '.join(n+' as number' for n in self.p.names)
            lines=[f'skell recipe {name} with {params} yields number','skell let n = pack64(0,count)']+[f'skell let v{n} = pack64(0,{n})' for n in self.p.names]
            for i,p in enumerate(seq):lines.append(f'skell let s{i} = '+polynomial(p))
            lines+=['skell return lo32(power'+str(tag)+'(n,'+','.join(f's{i}' for i in range(d))+'))','skell end']
            funcs.append('\n'.join(lines));exports.append('reveal '+name)
        if len(funcs)>32:raise ValueError('recipe budget')
        source='skelly rune 2\n# Certified modular observable recurrence.\n'+'\n'.join(funcs+exports)+'\nawaken\n'
        if len(source)>32768:raise ValueError('source budget')
        return source
