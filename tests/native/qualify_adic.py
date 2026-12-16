"""Exhaustive small-ring solver and exact native/Wasm regression."""
import itertools, math, random, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.adic_orbit import AdicOrbit, solve_congruences
from benchmarks.recursive_discovery import attempt
from benchmarks.finite_difference import MASK
import qualify_linear as harness


def brute_check():
    checked=0
    def check(matrix,bits):
        nonlocal checked
        mod=1<<bits; mask=mod-1
        # Enumerate the image without using the elimination algorithm.
        image={tuple(sum(a*b for a,b in zip(row,x))&mask for row in matrix) for x in itertools.product(range(mod),repeat=len(matrix[0]))}
        for target in itertools.product(range(mod),repeat=len(matrix)):
            x=solve_congruences(matrix,target,bits)
            assert (x is not None)==(target in image)
            if x is not None:assert tuple(sum(a*b for a,b in zip(row,x))&mask for row in matrix)==target
            checked+=1
    for values in itertools.product(range(4),repeat=4):check([values[:2],values[2:]],2)
    rng=random.Random(3301)
    for _ in range(64):check([[rng.randrange(8) for _ in range(3)] for _ in range(2)],3)
    print('PASS',checked,'exhaustive target membership checks against enumerated images')
    # Width-32 constructed consistent systems with both even and odd entries,
    # and guaranteed contradictions in zero rows.
    for _ in range(1000):
        m=[[rng.getrandbits(32)&(MASK<<(rng.randrange(8))) for _ in range(3)] for _ in range(4)]
        x=[rng.getrandbits(32) for _ in range(3)]
        b=[sum(a*v for a,v in zip(row,x))&MASK for row in m]
        assert solve_congruences(m,b) is not None
        assert solve_congruences(m+[[0,0,0]],b+[1]) is None
    print('PASS 1000 full-width satisfiable systems and 1000 contradictions')


def family(a,k,p):
    b=1<<k
    expr=(f'{a}*x+{b}*'+'*'.join(['y']*p),'y+1')
    # independent lifted reference: coordinates [x,y,y^2,...,y^p,1]
    size=p+2;m=[[0]*size for _ in range(size)]
    m[0][0]=a;m[0][p]=b
    for i in range(1,p+1):
        for j in range(1,i+1):m[i][j]=math.comb(i,j)
        m[i][-1]=1
    m[-1][-1]=1
    return expr,m,lambda x,y:[x]+[pow(y,i,1<<32) for i in range(1,p+1)]+[1]


if __name__=='__main__':
    if '--right' not in sys.argv:brute_check()
    cases=[family(*v) for v in [(2,30,2),(3,31,2),(5,29,4),(7,31,3),(3,29,4),(2,31,5)]]
    for expr,_,_ in cases:
        assert not any(attempt(expr,m)['accepted'] for m in ('newton','unit','closure'))
    harness.CASES=cases
    harness.LinearOrbit=AdicOrbit
    # Preserve the original harness as an independent executable reference.
    harness.main(str(Path(sys.argv[1]).resolve()),'--right' in sys.argv)
