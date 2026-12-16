"""Independent matrix-oracle and native/Wasm tests of weighted periodic residual synthesis."""
import ctypes,json,math,random,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.periodic_orbit import PeriodicOrbit
from benchmarks.orbit_certificate import verify_weighted_periodic as verify_periodic
from benchmarks.finite_difference import MASK
from qualify_adic import family
from qualify_linear import matvec,powers,reference,NODE

CASES=[family(*v) for v in [(3,29,1),(3,30,1),(3,30,2),(7,28,2),(9,28,2)]]
CASES += [(('-x+y','-y'),[[-1,1],[0,-1]],lambda x,y:[x,y]),
          (('3*x+1073741824*y','-y'),[[3,1073741824],[0,-1]],lambda x,y:[x,y])]

def main(compiler,table,geometric=False):
    if geometric:
        from orbit_cases import challenge
        from benchmarks.orbit_certificate import verify_geometric as check
        caseset,negative,seed=challenge()
    else:
        caseset,seed,check=CASES,3501,verify_periodic
        negative=[('x*x',),('y','x+y'),('3*x+268435456*y','y+1'),('x+268435456*y','y+1')]
    rng=random.Random(seed);direct=large=compose=wasm=traps=0
    with tempfile.TemporaryDirectory() as folder:
        p=Path(folder)
        for i,(expr,matrix,lift) in enumerate(caseset):
            try:PeriodicOrbit(expr,weighted=geometric)
            except ValueError:pass
            else:assert geometric and expr in [('2147483647*x+y','-y'),('-x+y','y')], 'unexpected prior acceptance'
            orbit=PeriodicOrbit(expr,weighted=True,geometric=geometric);cert=orbit.certificate();assert check(expr,cert)
            bad=[c.copy() for c in cert];bad[0][0]=(bad[0][0]+1)&MASK;assert not check(expr,bad)
            for j,(a,period) in enumerate(cert):
                if period>1:
                    bad=[c.copy() for c in cert];bad[j][1]=period//2;assert not check(expr,bad)
            src=p/f'p{i}.skell';ll=src.with_suffix('.ll');so=src.with_suffix('.so');ws=src.with_suffix('.wasm');fixture=src.with_suffix('.json')
            src.write_text(orbit.emit(table));subprocess.run([compiler,'compile',str(src),str(ll)],check=True,timeout=30)
            dim=len(expr);fs=[]
            if '--jit' in sys.argv:
                from orbit_cases import native
                engine=native(ll)
                fn=ctypes.CFUNCTYPE(ctypes.c_double,*([ctypes.c_double]*(dim+1)))
                fs=[fn(engine.get_function_address(f'sk_jump{j}')) for j in range(dim)]
            else:
                subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ll),'-o',str(so)],check=True,timeout=30)
                lib=ctypes.CDLL(str(so));dim=len(expr);fs=[]
                for j in range(dim):
                    f=getattr(lib,f'sk_jump{j}');f.argtypes=[ctypes.c_double]*(dim+1);f.restype=ctypes.c_double;fs.append(f)
            def run(n,s):
                result=tuple(f(n,*s) for f in fs)
                assert all(math.isfinite(v) and 0<=v<=MASK and v==int(v) for v in result)
                return tuple(map(int,result))
            cases=[];matrix_powers=powers(matrix)
            for j in range(512):
                state=tuple(rng.getrandbits(32) for _ in expr);n=j if j<32 else rng.randrange(1025);v=lift(*state)
                for _ in range(n):v=matvec(matrix,v)
                assert run(n,state)==tuple(v[:dim]);direct+=dim
                if j%16==0:cases.append([n,state,v[:dim]])
            for j in range(1024):
                state=tuple(rng.getrandbits(32) for _ in expr);n=[0,1,2,3,7,8,15,16,255,256,65536,1<<31,MASK][j] if j<13 else rng.getrandbits(32)
                v=reference(matrix_powers,lift(*state),n)[:dim];assert run(n,state)==v;large+=dim
                split=rng.randrange(n+1);assert run(n,state)==run(n-split,run(split,state));compose+=dim
                if j%8==0:cases.append([n,state,v])
            subprocess.run([compiler,'compile',str(src),str(ws)],check=True,timeout=30)
            fixture.write_text(json.dumps(cases));subprocess.run(['node','-e',NODE,str(ws),str(fixture)],check=True,timeout=30)
            wasm+=len(cases)*dim;traps+=dim*(dim+1)*5
            print('Family',i,cert,'substitutions',orbit.substitutions,flush=True)
    for expr in negative:
        try:PeriodicOrbit(expr,weighted=True,geometric=geometric)
        except ValueError:pass
        else:raise AssertionError('unsupported periodic relation')
    print('PASS',direct,'sequential',large,'full-range',compose,'composition',wasm,'Wasm words;',traps,'traps;',len(caseset),'certificates and mutations')
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()),'--table' in sys.argv[2:],'--geometric' in sys.argv[2:])
