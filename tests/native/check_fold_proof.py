"""Strict fold propagation: exact native values, Wasm reference and traps."""
import ctypes
import json
import math
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

FIXTURE=Path(__file__).with_name('fold_fixtures.skell')
NAMES=('learning','countindex','keepdead','keepreset','keepmasked','keephidden')
FAULTS=(('learning',3,1e308,1e308),('countindex',2,1e308,1e308),('keepdead',1,1.,1e308),('keepreset',1,1.,1e308),('keepmasked',1,1e308,1e308),('keephidden',1,1.,1e308),('learning',-1,0.,1.),('learning',.5,0.,1.),('learning',1025,0.,1.),('learning',0,math.inf,1.),('learning',0,0.,math.nan))


def load(path):
    lib=ctypes.CDLL(str(path));fs={}
    for name in NAMES:
        fn=getattr(lib,'sk_'+name);fn.argtypes=[ctypes.c_double]*3;fn.restype=ctypes.c_double;fs[name]=fn
    return fs


def ref(name,n,x,r):
    for i in range(n):
        if name=='learning':x=x-r*(1.5*(x*.75-.375))
        elif name=='countindex':x=x+r*i
        elif name=='keepreset':x=r*r
        elif name=='keepmasked':x=1/(x*r)
    return x


def bits(v):return struct.pack('=d',v)


def qualify(fs):
    rng=random.Random(38018);cases=[];count=0
    for name in NAMES:
        for j in range(512):
            n=j if j<16 else rng.randrange(1025);x=.125+rng.random();r=.125+rng.random()
            if name in ('learning','countindex'):r*=.01;x=x-.5
            if j==0:x=-0.
            expected=ref(name,n,x,r)
            assert bits(fs[name](n,x,r))==bits(expected),(name,n,x,r)
            cases.append([name,n,x,r,expected]);count+=1
    return cases,count


NODE=r'''const fs=require('node:fs');const cases=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));const e=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;for(const [name,n,x,r,expected] of cases){if(!Object.is(e[name](n,x,r),expected))throw Error('Wasm parity '+name);}for(const [name,n,x,r] of [['learning',3,1e308,1e308],['countindex',2,1e308,1e308],['keepdead',1,1,1e308],['keepreset',1,1,1e308],['keepmasked',1,1e308,1e308],['keephidden',1,1,1e308],['learning',-1,0,1],['learning',.5,0,1],['learning',1025,0,1],['learning',0,Infinity,1],['learning',0,0,NaN]]){let failed=false;try{e[name](n,x,r)}catch(_){failed=true}if(!failed)throw Error('missing trap '+name)}console.log('Wasm exact cases',cases.length,'traps 11');'''


def main(compiler):
    with tempfile.TemporaryDirectory(prefix='skell-fold-proof-') as folder:
        p=Path(folder)
        for optimized in (False,True):
            mode='opt' if optimized else 'raw'
            ir=p/(mode+'.ll');so=p/(mode+'.so');wasm=p/(mode+'.wasm');data=p/(mode+'.json')
            flags=[] if optimized else ['--no-opt']
            subprocess.run([compiler,'compile',str(FIXTURE),str(ir),*flags],check=True,timeout=30)
            text=ir.read_text()
            def body(name):return text.split('define double @sk_'+name+'(',1)[1].split('}',1)[0]
            assert ('@skell_proven_step(' in body('learning'))==optimized
            assert ('phi i64' in body('learning'))==optimized
            assert ('@skell_proven_indexed(' in body('countindex'))==optimized
            assert 'phi double' in body('countindex')
            for name,step in zip(NAMES[2:],('dead','reset','masked','hidden')):assert '@sk_'+step+'(' in body(name)
            subprocess.run(['clang','-O3','-ffp-contract=off','-shared','-fPIC',str(ir),'-o',str(so)],check=True,timeout=30)
            cases,count=qualify(load(so))
            for i in range(len(FAULTS)):
                r=subprocess.run([sys.executable,__file__,'--fault',str(so),str(i)],capture_output=True,timeout=10)
                assert r.returncode==-4,(i,r.returncode,r.stderr[:300])
            subprocess.run([compiler,'compile',str(FIXTURE),str(wasm),*flags],check=True,timeout=30)
            data.write_text(json.dumps(cases))
            subprocess.run(['node','-e',NODE,str(wasm),str(data)],check=True,timeout=30)
            print('PASS', 'optimized' if optimized else 'raw',count,'native comparisons,',len(FAULTS),'native traps',flush=True)


if __name__=='__main__':
    if sys.argv[1]=='--fault':
        name,*args=FAULTS[int(sys.argv[3])];load(Path(sys.argv[2]))[name](*args);sys.exit(1)
    main(str(Path(sys.argv[1]).resolve()))
