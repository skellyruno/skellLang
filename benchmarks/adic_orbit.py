"""Complete bounded linear congruence solving over Z/(2**bits).
Unlike unit-only elimination, a minimum-valuation pivot can be even.
No division by a nonunit is performed in the ring: divisibility is checked
before ordinary integer quotient operations. Independent certificate replay
is still required before admitting any generated source.
"""
try:
    from .linear_orbit import LinearOrbit, parsed, MAX_RELATION
    from .finite_difference import MASK
except ImportError:
    from linear_orbit import LinearOrbit, parsed, MAX_RELATION
    from finite_difference import MASK


def solve_congruences(matrix, target, bits=32):
    if type(bits) is not int or not 1 <= bits <= 32:
        raise ValueError('congruence width')
    if not 1 <= len(matrix) <= 64 or len(target) != len(matrix):
        raise ValueError('congruence rows')
    n = len(matrix[0])
    if not 1 <= n <= MAX_RELATION or any(len(row) != n for row in matrix):
        raise ValueError('congruence columns')
    mod = 1 << bits
    mask = mod - 1
    if any(type(v) is not int or not 0 <= v <= mask for row in matrix for v in row) or any(type(v) is not int or not 0 <= v <= mask for v in target):
        raise ValueError('congruence coefficient')
    a = [list(row)+[b] for row,b in zip(matrix,target)]
    perm = list(range(n))
    pivots = []
    for k in range(min(n,len(a))):
        candidates = [(v & -v,i,j) for i in range(k,len(a)) for j in range(k,n) if (v := a[i][j])]
        if not candidates: break
        power,i,j = min(candidates)
        a[k],a[i] = a[i],a[k]
        for row in a: row[k],row[j] = row[j],row[k]
        perm[k],perm[j] = perm[j],perm[k]
        # Multiplication by an odd unit normalizes the pivot to 2^v.
        inv = pow(a[k][k]//power,-1,mod)
        a[k] = [(v*inv)&mask for v in a[k]]
        assert a[k][k] == power
        for i in range(k+1,len(a)):
            assert a[i][k]%power == 0
            factor = a[i][k]//power
            a[i] = [(v-factor*w)&mask for v,w in zip(a[i],a[k])]
        pivots.append(power)
    if any(row[-1] for row in a[len(pivots):]): return None
    solution = [0]*n
    for i in range(len(pivots)-1,-1,-1):
        power = pivots[i]
        rhs = (a[i][-1]-sum(a[i][j]*solution[j] for j in range(i+1,n)))&mask
        if rhs%power: return None
        solution[i] = rhs//power
    out = [0]*n
    for i,j in enumerate(perm): out[j] = solution[i]
    if any((sum(v*w for v,w in zip(row,out))-b)&mask for row,b in zip(matrix,target)):
        raise AssertionError('congruence residual')
    return tuple(out)


def relation(columns,target):
    keys = sorted(set(target).union(*(set(p) for p in columns)))
    if not keys: return (0,)*len(columns)
    # Union may be larger than the per-polynomial term budget. Refuse
    # rather than silently truncate the system.
    if len(keys)>64: raise ValueError('congruence term budget')
    return solve_congruences([[p.get(k,0) for p in columns] for k in keys], [target.get(k,0) for k in keys])


class AdicOrbit(LinearOrbit):
    def __init__(self,expressions,meter=None):
        self.expressions=tuple(expressions)
        self.p=parsed(expressions)
        self.relations=[];self.substitutions=0;self.methods=[]
        # Unlike the unit-pivot search, rank deficiency is not a reason
        # to stop. Try each monic relation degree within the existing cap.
        for basis in self.p.basis:
            seq=[basis]
            for _ in range(MAX_RELATION):
                self.substitutions+=1
                if meter is not None:meter[0]+=1
                seq.append(self.p.substitute(seq[-1]))
                c=relation(seq[:-1],seq[-1])
                if c is not None:
                    self.relations.append((c,seq[:-1]));self.methods.append('adic')
                    break
            else:raise ValueError('no bounded monic congruence relation')
