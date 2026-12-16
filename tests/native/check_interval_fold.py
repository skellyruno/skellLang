"""Strict native interval-fold differential, fast path and checked fallback."""
import ctypes,json,math,random,struct,subprocess,sys,tempfile
from pathlib import Path
FIXTURE=Path(__file__).with_name('interval_folds.skell')
NAMES={'integrate':2,'subtract':3,'unsafe':2,'dependent':3,'dead':2}
FAULTS=[('integrate',[1,1e308]),('integrate',[0,math.inf]),('integrate',[-1,0]),('integrate',[.5,0]),('integrate',[1025,0]),('subtract',[1,0,1e308]),('subtract',[0,math.nan,0]),('unsafe',[1,0]),('dead',[1,0]),('dependent',[1,1e308,0])]


def load(path):
    lib=ctypes.CDLL(str(path));fs={}
    for name,arity in NAMES.items():
        f=getattr(lib,'sk_'+name);f.argtypes=[ctypes.c_double]*arity;f.restype=ctypes.c_double;fs[name]=f
    return fs


def reference(name,args):
    n=int(args[0]);o=args[-1];a=args[1] if len(args)==3 else 0.
    for i in range(n):
        if name=='integrate':x=(i+o)/1024;a=a+4/(1+x*x)/1024
        elif name=='subtract':x=(i-o)/1024;a=a-2/(2+x*x)
        elif name=='unsafe':a=a+1/o
        elif name=='dependent':a=a+1/(1+a*a)
        else:a=a+4/(1+o*o)
    return a


def cases():
    rng=random.Random(39020)
    edges=[-1048576.,1048576.,math.nextafter(1048576.,math.inf),math.nextafter(-1048576.,-math.inf),-0.,0.,1e150,-1e150,1e-300,-1e-300]
    for name,arity in NAMES.items():
        for j in range(512):
            n=j if j<16 else rng.randrange(1025)
            o=edges[j%len(edges)] if j<40 else rng.uniform(-2e6,2e6)
            if name in ('unsafe','dead') and abs(o)<1e-10:o=1.
            a=edges[j%len(edges)] if j<40 else rng.uniform(-2e6,2e6)
            args=[n,a,o] if arity==3 else [n,o]
            yield name,args,reference(name,args)


def verify(fs,records):
    for name,args,expected in records:
        assert struct.pack('=d',fs[name](*args))==struct.pack('=d',expected),(name,args)

NODE=r'''const fs=require('node:fs');const e=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;const a=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));for(const [name,args,expected] of a){if(!Object.is(e[name](...args),expected))throw Error('Wasm '+name);}console.log('Wasm exact',a.length);'''


def main(compiler):
    records=list(cases())
    with tempfile.TemporaryDirectory(prefix='skell-interval-fold-') as folder:
        p=Path(folder);fixture=p/'cases.json';fixture.write_text(json.dumps(records))
        for optimized in (False,True):
            name='opt' if optimized else 'raw';flags=[] if optimized else ['--no-opt'];ir=p/(name+'.ll');so=p/(name+'.so');wasm=p/(name+'.wasm')
            subprocess.run([compiler,'compile',str(FIXTURE),str(ir),*flags],check=True,timeout=30)
            text=ir.read_text()
            for f in ('integrate','subtract','unsafe','dependent','dead'):
                body=text.split('define double @sk_'+f+'(',1)[1].split('}',1)[0]
                assert ('@skell_fold_bounded_' in body)==(optimized and f in ('integrate','subtract')),(name,f)
            subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ir),'-o',str(so)],check=True,timeout=30)
            verify(load(so),records)
            for j in range(len(FAULTS)):
                r=subprocess.run([sys.executable,__file__,'--fault',str(so),str(j)],capture_output=True,timeout=10)
                assert r.returncode==-4,(name,j,r.returncode,r.stderr[:300])
            subprocess.run([compiler,'compile',str(FIXTURE),str(wasm),*flags],check=True,timeout=30)
            subprocess.run(['node','-e',NODE,str(wasm),str(fixture)],check=True,timeout=30)
            print('PASS',name,len(records),'native words;',len(FAULTS),'traps',flush=True)


if __name__=='__main__':
    if sys.argv[1]=='--fault':
        name,args=FAULTS[int(sys.argv[3])];load(Path(sys.argv[2]))[name](*args);sys.exit(1)
    main(str(Path(sys.argv[1]).resolve()))
