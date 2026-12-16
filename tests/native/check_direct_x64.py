"""Independent direct codegen replay against Python integers and LLVM native."""
import ctypes
import random
import subprocess
import sys
import tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
from direct_x64 import compile_source,lower,MASK


def generate():
    rng=random.Random(40017);lines=['skelly rune 2'];spec=[]
    for i in range(20):
        arity=1+i%6;args=[chr(97+j) for j in range(arity)]
        name=f'k{i}';lines.append(f'skell recipe {name} with '+', '.join(a+' as u64' for a in args)+' yields u64')
        steps=[];available=args.copy()
        for j in range(5):
            a,b=rng.choices(available,k=2);op=rng.choice('+-*');d=f'v{j}'
            lines.append(f'skell let {d} = {a}{op}{b}');steps.append((d,a,b,op));available.append(d)
        lines.extend(['skell return '+available[-1],'skell end']);spec.append((name,args,steps,available[-1]))
    lines.extend('reveal '+s[0] for s in spec);lines.append('awaken')
    return '\n'.join(lines)+'\n',spec


def main(compiler):
    rng=random.Random(40018);source,spec=generate();checks=0
    with tempfile.TemporaryDirectory(prefix='skell-direct-test-') as tmp:
        p=Path(tmp);src=p/'input.skell';src.write_text(source);obj=p/'direct.o';obj.write_bytes(compile_source(compiler,src))
        assert obj.read_bytes()==compile_source(compiler,src)
        ir=p/'reference.ll';lib=p/'combined.so';subprocess.run([compiler,'compile',str(src),str(ir)],check=True,timeout=30)
        subprocess.run(['clang','-shared','-fPIC','-O3',str(obj),str(ir),'-o',str(lib)],check=True,timeout=30)
        dll=ctypes.CDLL(str(lib))
        for name,args,steps,out in spec:
            fs=[getattr(dll,prefix+name) for prefix in ('sk_direct_','sk_')]
            for f in fs:f.argtypes=[ctypes.c_uint64]*len(args);f.restype=ctypes.c_uint64
            for i in range(1024):
                edges=[0,1,2,MASK,MASK-1,1<<63,(1<<63)-1]
                v=[edges[(i+j)%len(edges)] if i<32 else rng.getrandbits(64) for j in range(len(args))]
                state=dict(zip(args,v))
                for d,a,b,op in steps:
                    x,y=state[a],state[b];state[d]=({'+' : lambda:x+y,'-':lambda:x-y,'*':lambda:x*y}[op]())&MASK
                assert all(f(*v)==state[out] for f in fs),(name,v,state[out]);checks+=1
        # Reject unsafe/noninteger exports and instructions, rather than lower partially.
        for i,body in enumerate(['skell return a/b','skell return a','skell return a+a']):
            bad=p/f'bad{i}.skell';t='u64' if i==0 else 'number'
            bad.write_text(f'skelly rune 2\nskell recipe bad with a as {t}, b as {t} yields {t}\n{body}\nskell end\nreveal bad\nawaken\n')
            try:compile_source(compiler,bad)
            except (ValueError,subprocess.SubprocessError):pass
            else:raise AssertionError('unsupported export admitted')
        for body in ['entry:\nret i64 %unknown','entry:\n%a0 = add i64 %a0, 1\nret i64 %a0','entry:\n%v0 = udiv i64 %a0, 0\nret i64 %v0','entry:\nret i64 %a0\nret i64 %a0','entry:\n%v0 = add nuw i64 %a0, 1\nret i64 %v0']:
            try:lower(body,['%a0'])
            except ValueError:pass
            else:raise AssertionError('malformed or unsupported IR admitted')
    print('PASS',checks,'full-width cases against two independent references, deterministic object, eight rejection fixtures')

if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
