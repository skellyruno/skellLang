"""Run exact native + Wasm qualification; no private inputs.
Usage: python qualify_orbits.py /absolute/path/to/skell
"""
import ctypes,json,math,random,subprocess,sys,tempfile
from pathlib import Path
try:
    from finite_difference import Orbit,MASK
except ModuleNotFoundError:
    sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
    from benchmarks.finite_difference import Orbit,MASK
FAMILIES=(('x+1','y+x*x'),('x+3','y+2*x','z+y*y'),('x+1','y+x*x*x'),('x+y','y+3'),('x+2','y+x*x*x*x*x'),('x+2147483648*x',))
# Independently written simultaneous-update references, deliberately do not
# call the symbolic parser or substitution implementation.
STEPS=(lambda x,y:((x+1)&MASK,(y+x*x)&MASK),lambda x,y,z:((x+3)&MASK,(y+2*x)&MASK,(z+y*y)&MASK),lambda x,y:((x+1)&MASK,(y+x*x*x)&MASK),lambda x,y:((x+y)&MASK,(y+3)&MASK),lambda x,y:((x+2)&MASK,(y+x**5)&MASK),lambda x:((x+2147483648*x)&MASK,))
NODE=r'''const fs=require('node:fs'),a=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));const f=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;let n=0;for(const [count,state,expected] of a){for(let j=0;j<state.length;j++){if(f['jump'+j](count,...state)!==expected[j])throw Error('Wasm mismatch');n++;}}let traps=0;const dim=a[0][1].length;for(let j=0;j<dim;j++)for(let i=0;i<=dim;i++)for(const bad of [-1,.5,4294967296,Infinity,NaN]){let args=Array(dim+1).fill(0);args[i]=bad;let rejected=false;try{f['jump'+j](...args);}catch(e){rejected=true;}if(!rejected)throw Error('invalid word accepted');traps++;}console.log('Wasm:',n,'exact output words;',traps,'invalid-input traps');'''
def numerical_jump(step,state,count):
    # Independent integer-valued interpolation from actual sequential states.
    # No symbolic coefficients or extracted monomials are used.
    samples=[state]
    for _ in range(9):samples.append(step(*samples[-1]))
    result=[]
    for j in range(len(state)):
        row=[s[j] for s in samples];coeff=[]
        while row:
            coeff.append(row[0]);row=[(b-a)&MASK for a,b in zip(row,row[1:])]
        if any(coeff[7:]):raise AssertionError('numerical closure oracle')
        result.append(sum(math.comb(count,k)*v for k,v in enumerate(coeff))&MASK)
    return tuple(result)
def main(compiler,typed=True):
    rng=random.Random(3101);direct=large=composition=wasm=0
    with tempfile.TemporaryDirectory(prefix='skell-exact-orbit-') as folder:
        p=Path(folder)
        for i,(expressions,step) in enumerate(zip(FAMILIES,STEPS)):
            orbit=Orbit(expressions);src=p/'orbit.skell';ll=p/'orbit.ll';so=p/f'orbit{i}.so';w=p/'orbit.wasm';fixture=p/'cases.json'
            src.write_text(orbit.emit(typed),encoding='utf-8')
            subprocess.run([compiler,'compile',str(src),str(ll)],check=True,timeout=30)
            subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ll),'-o',str(so)],check=True,timeout=30)
            lib=ctypes.CDLL(str(so));functions=[]
            for j in range(len(expressions)):
                f=getattr(lib,'sk_jump'+str(j));f.argtypes=[ctypes.c_double]*(len(expressions)+1);f.restype=ctypes.c_double;functions.append(f)
            def run(n,s):
                values=tuple(f(n,*s) for f in functions)
                if any(not math.isfinite(v) or not 0<=v<=MASK or v!=int(v) for v in values):
                    raise AssertionError('native result outside exact word domain')
                return tuple(int(v) for v in values)
            cases=[];width=len(expressions)
            for trial in range(1024):
                n=trial if trial<128 else rng.randrange(4097);s=tuple(rng.getrandbits(32) for _ in expressions);expected=s
                for _ in range(n):expected=step(*expected)
                assert run(n,s)==expected==orbit.jump(n,s);direct+=width
                if trial%8==0:cases.append([n,s,expected])
            for trial in range(2048):
                n=(0,1,2,3,4,5,6,7,1024,65536,1<<31,MASK-1,MASK)[trial] if trial<13 else rng.getrandbits(32)
                s=tuple(rng.getrandbits(32) for _ in expressions);expected=numerical_jump(step,s,n)
                assert run(n,s)==expected==orbit.jump(n,s);large+=width
                if trial%8==0:cases.append([n,s,expected])
                a=rng.randrange(n+1);assert run(n,s)==run(n-a,run(a,s));composition+=width
            subprocess.run([compiler,'compile',str(src),str(w)],check=True,timeout=30)
            fixture.write_text(json.dumps(cases),encoding='utf-8');subprocess.run(['node','-e',NODE,str(w),str(fixture)],check=True,timeout=30)
            wasm+=len(cases)*width
            print('family',i,'orders',[len(t)-1 for t in orbit.towers],'terms',sum(len(q) for t in orbit.towers for q in t),flush=True)
            for file in (src,ll,w,fixture):file.unlink()
    for invalid in [('x*x',),('2*x',),('x/y','y'),('x+missing',),('x**2',),('x+4294967296',)]:
        try:Orbit(invalid)
        except ValueError:pass
        else:raise AssertionError('unsupported map admitted')
    print('PASS:',direct,'sequential output words;',large,'full-u32 independent oracle words;',composition,'composition words;',wasm,'Wasm words; 6 rejected maps')
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()),'--number' not in sys.argv[2:])
