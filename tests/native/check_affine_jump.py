"""Qualify generated approximate affine candidates through the real compiler.
Linux/Clang + Node; no performance gate on shared CI machines.
Usage: check_affine_jump.py /absolute/path/to/skell
"""
import ctypes, decimal, json, math, random, subprocess, sys, tempfile
from pathlib import Path
# In the repository, generator lives under benchmarks; also support the evidence pack.
try:
    from affine_discovery import discover, emit
except ModuleNotFoundError:
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from benchmarks.affine_discovery import discover, emit
from fractions import Fraction

D = decimal.Decimal
EXPR = 'state-rate*(1.5*(state*0.75-0.375))'
BASE = '''skelly rune 2
skell recipe step with state as number, i as number, rate as number yields number
skell return state-rate*(1.5*(state*0.75-0.375))
skell end
skell recipe learn with count as number, initial as number, rate as number yields number
skell return fold step over count from initial with rate
skell end
reveal learn
awaken
'''
NODE = r'''
const fs=require('node:fs');const wasm=fs.readFileSync(process.argv[1]),cases=JSON.parse(fs.readFileSync(process.argv[2]));
WebAssembly.instantiate(wasm).then(({instance})=>{
  for(const [n,w,r,expected] of cases){const actual=instance.exports.jump(n,w,r);if(!Number.isFinite(actual)||Math.abs(actual-expected)>2e-12)throw Error('native/wasm mismatch');}
  for(const count of [-1,0.5,NaN,Infinity]){let rejected=false;try{instance.exports.jump(count,0.5,0.001);}catch(e){rejected=true;}if(!rejected)throw Error('invalid count accepted');}
  console.log('Wasm parity:',cases.length,'cases; 4 invalid counts rejected');
}).catch(e=>{console.error(e);process.exitCode=1;});
'''

def main(compiler):
    assert discover(EXPR)==({0:Fraction(1),1:Fraction(-9,8)},{1:Fraction(9,16)})
    for bad in ['state*state','state/rate','root(state)','state**2','1e309*state']:
        try:discover(bad)
        except ValueError:pass
        else:raise AssertionError('invalid grammar accepted')
    decimal.getcontext().prec=70
    rng=random.Random(3001)
    with tempfile.TemporaryDirectory(prefix='skell-affine-') as folder:
        p=Path(folder)
        def build(name,source,export):
            src=p/(name+'.skell');ll=p/(name+'.ll');so=p/(name+'.so');src.write_text(source,encoding='utf-8')
            subprocess.run([compiler,'compile',str(src),str(ll)],check=True,timeout=30)
            subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ll),'-o',str(so)],check=True,timeout=30)
            f=getattr(ctypes.CDLL(str(so)),export);f.argtypes=[ctypes.c_double]*3;f.restype=ctypes.c_double;return f,src
        base,_=build('base',BASE,'sk_learn');jump,src=build('jump',emit(EXPR),'sk_jump')
        err=oracle_err=base_err=0.;cases=[];count=0
        for n in range(1025):
            for rate in [0.,.0001,.001,.002,.005,.05,.25,8/9]:
                for w in [-1.,0.,.5,1.,rng.uniform(-1,1)]:
                    x=jump(n,w,rate);y=base(n,w,rate)
                    if not math.isfinite(x) or abs(x-y)>2e-12:raise AssertionError('sequential parity')
                    err=max(err,abs(x-y));count+=1
                    if n%17==0:
                        truth=D('0.5')+(D(w)-D('0.5'))*(1-D(rate)*D('1.125'))**n
                        oracle_err=max(oracle_err,abs(x-float(truth)));base_err=max(base_err,abs(y-float(truth)))
                        cases.append([n,w,rate,x])
        if oracle_err>2e-12:raise AssertionError('independent decimal oracle')
        for args in [(1025,.5,.001),(1,2.,.001),(1,.5,-.1),(1,.5,1.)]:
            if jump(*args)!=-2.:raise AssertionError('domain rejection')
        print('Native parity:',count,'cases; max sequential difference',err,'decimal oracle jump/sequential',oracle_err,base_err)
        for i,expr in enumerate(['state*0.875+rate','state-state*rate+rate*0.25']):
            f,_=build('other'+str(i),emit(expr),'sk_jump');maximum=0.
            for _ in range(2000):
                n=rng.randrange(1025);w=rng.uniform(-1,1);r=rng.uniform(0,.1);y=w
                for j in range(n):y=y*.875+r if i==0 else y-y*r+r*.25
                x=f(n,w,r);maximum=max(maximum,abs(x-y))
                if not math.isfinite(x) or abs(x-y)>2e-12:raise AssertionError('unseen family parity')
            print('Unseen family',i,': 2000 cases; max difference',maximum)
        wasm=p/'jump.wasm';fixture=p/'cases.json';fixture.write_text(json.dumps(cases),encoding='utf-8')
        subprocess.run([compiler,'compile',str(src),str(wasm)],check=True,timeout=30)
        subprocess.run(['node','-e',NODE,str(wasm),str(fixture)],check=True,timeout=30)
    print('PASS: generated affine candidates, 45000 native comparisons, high-precision oracle and wasm qualification')

if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
