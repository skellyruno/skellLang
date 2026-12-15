"""Independent exact modular matrix reference, native + Wasm qualification."""
import ctypes,json,math,random,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.linear_orbit import LinearOrbit
from benchmarks.orbit_certificate import verify
from benchmarks.finite_difference import MASK
# Matrix coordinates start with the original state; remaining observables
# are specified independently, not inferred from the discovered recurrence.
CASES=[
 (('3*x',), [[3]],lambda x:[x]),
 (('y','x+y'),[[0,1],[1,1]],lambda x,y:[x,y]),
 (('2*x','y+x*x'),[[2,0,0],[0,1,1],[0,0,4]],lambda x,y:[x,y,x*x&MASK]),
 (('2*x+1',),[[2,1],[0,1]],lambda x:[x,1]),
 (('y','z','x+y+z'),[[0,1,0],[0,0,1],[1,1,1]],lambda x,y,z:[x,y,z]),
 (('y','x'),[[0,1],[1,0]],lambda x,y:[x,y]),
 (('-x','y+x*x'),[[-1,0,0],[0,1,1],[0,0,1]],lambda x,y:[x,y,x*x&MASK]),
 (('x+1',),[[1,1],[0,1]],lambda x:[x,1]),
 (('2*x+2',),[[2,2],[0,1]],lambda x:[x,1]),
 (('x+2',),[[1,2],[0,1]],lambda x:[x,1]),
 (('2*x+2*y','3*y'),[[2,2],[0,3]],lambda x,y:[x,y]),
 (('x','y+2*x*x'),[[1,0,0],[0,1,2],[0,0,1]],lambda x,y:[x,y,x*x&MASK]),
]
def matvec(a,v):return [sum(x*y for x,y in zip(row,v))&MASK for row in a]
def powers(a):
    result=[a]
    for _ in range(31):
        a=result[-1];cols=list(zip(*a));result.append([[sum(x*y for x,y in zip(row,col))&MASK for col in cols] for row in a])
    return result

def reference(table,v,n):
    for i,a in enumerate(table):
        if n>>i&1:v=matvec(a,v)
    return tuple(v)
NODE=r'''const fs=require('fs');const f=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;const cases=JSON.parse(fs.readFileSync(process.argv[2]));let n=0,traps=0;for(const [count,state,expected] of cases){for(let j=0;j<state.length;j++){if(f['jump'+j](count,...state)!==expected[j])throw Error('word mismatch');n++;}}let dim=cases[0][1].length;for(let j=0;j<dim;j++)for(let i=0;i<=dim;i++)for(const v of [-1,.5,4294967296,NaN,Infinity]){let args=Array(dim+1).fill(0);args[i]=v;let bad=false;try{f['jump'+j](...args);}catch(e){bad=true;}if(!bad)throw Error('bad domain');traps++;}console.log('Wasm',n,'words',traps,'traps');'''

def main(compiler,right=False):
    rng=random.Random(3201);direct=large=compose=wasm=0
    with tempfile.TemporaryDirectory() as folder:
        p=Path(folder)
        for i,(expressions,matrix,lift) in enumerate(CASES):
            o=LinearOrbit(expressions);cert=o.certificate();assert verify(expressions,cert)
            bad=[c.copy() for c in cert];bad[0][0]=(bad[0][0]+1)&MASK;assert not verify(expressions,bad)
            dim=len(expressions);table=powers(matrix)
            src=p/f'm{i}.skell';ll=p/f'm{i}.ll';so=p/f'm{i}.so';ws=p/f'm{i}.wasm';fixture=p/f'm{i}.json'
            src.write_text(o.emit(right));subprocess.run([compiler,'compile',str(src),str(ll)],check=True,timeout=30)
            subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ll),'-o',str(so)],check=True,timeout=30)
            lib=ctypes.CDLL(str(so));functions=[]
            for j in range(dim):
                f=getattr(lib,'sk_jump'+str(j));f.argtypes=[ctypes.c_double]*(dim+1);f.restype=ctypes.c_double;functions.append(f)
            def run(n,s):
                v=tuple(f(n,*s) for f in functions)
                assert all(math.isfinite(x) and 0<=x<=MASK and x==int(x) for x in v)
                return tuple(map(int,v))
            cases=[]
            for j in range(512):
                state=tuple(rng.getrandbits(32) for _ in expressions);n=j if j<32 else rng.randrange(1025);v=lift(*state)
                for _ in range(n):v=matvec(matrix,v)
                assert run(n,state)==tuple(v[:dim]);direct+=dim
                if j%16==0:cases.append([n,state,v[:dim]])
            for j in range(1024):
                state=tuple(rng.getrandbits(32) for _ in expressions);n=[0,1,2,3,65536,1<<31,MASK][j] if j<7 else rng.getrandbits(32)
                v=reference(table,lift(*state),n)[:dim];assert run(n,state)==v;large+=dim
                split=rng.randrange(n+1);assert run(n,state)==run(n-split,run(split,state));compose+=dim
                if j%8==0:cases.append([n,state,v])
            subprocess.run([compiler,'compile',str(src),str(ws)],check=True,timeout=30)
            fixture.write_text(json.dumps(cases));subprocess.run(['node','-e',NODE,str(ws),str(fixture)],check=True,timeout=30);wasm+=len(cases)*dim
            print('Family',i,'certificate',cert,'substitutions',o.substitutions,'methods',o.methods,flush=True)
        for expr in [('x*x',),('x+1','y+x*x'),('x/y','y')]:
            try:LinearOrbit(expr)
            except ValueError:pass
            else:raise AssertionError('unsupported relation')
    print('PASS',direct,'sequential',large,'full-range',compose,'composition',wasm,'Wasm output words,',len(CASES),'independent certificates and mutations')
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()),'--right' in sys.argv[2:])
