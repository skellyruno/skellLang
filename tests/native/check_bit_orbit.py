"""Native and Wasm differential, independent row-matrix oracle, proof mutations."""
import ctypes,json,random,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from benchmarks.bit_orbit import discover,emit,verify,MASK


def row_apply(m,x):return sum(((r&x).bit_count()&1)<<i for i,r in enumerate(m))


def powers(offsets):
    m=[]
    for j in range(64):
        r=0
        for k in offsets:r^=1<<((j-k)%64)
        m.append(r)
    result=[m]
    for _ in range(63):
        m=[combine(m,r) for r in m]
        result.append(m)
    return result


def combine(m,row):
    out=0
    for i in range(64):
        if row>>i&1:out^=m[i]
    return out


def reference(p,n,x):
    for i,m in enumerate(p):
        if n>>i&1:x=row_apply(m,x)
    return x

NODE=r'''const fs=require('node:fs');const e=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;const rows=JSON.parse(fs.readFileSync(process.argv[2]));for(const [n,x,y] of rows){if(BigInt.asUintN(64,e.jump(BigInt(n),BigInt(x)))!==BigInt(y))throw Error('bit orbit parity')}console.log('Wasm exact',rows.length);'''

def main(compiler):
    rng=random.Random(4103);cases=[(0,1,63),(1,63),(0,8,16,24,32),(0,1,2,3,4,5,6,7),(3,17,39),(5,5),(0,),(1,9,17,25,33,41,49),(13,31,59),(2,2,4,8)]
    total=wasm=mutated=0
    with tempfile.TemporaryDirectory(prefix='skell-bit-orbit-') as tmp:
        p=Path(tmp)
        for i,offsets in enumerate(cases):
            cert=discover(offsets);assert verify(offsets,cert)
            for k in range(7):
                bad=cert.copy();bad[k]=tuple(sorted(set(bad[k])^{0}));assert not verify(offsets,bad);mutated+=1
            src=p/f'm{i}.skell';src.write_text(emit(offsets));ll=src.with_suffix('.ll');so=src.with_suffix('.so');ws=src.with_suffix('.wasm');fixture=src.with_suffix('.json')
            subprocess.run([compiler,'compile',str(src),str(ll)],check=True,timeout=30)
            subprocess.run(['clang','-O3','-shared','-fPIC',str(ll),'-o',str(so)],check=True,timeout=30)
            dll=ctypes.CDLL(str(so));fn=dll.sk_jump;fn.argtypes=[ctypes.c_uint64]*2;fn.restype=ctypes.c_uint64
            pm=powers(offsets);data=[]
            for j in range(1024):
                n=j%129 if j<256 else rng.getrandbits(64);x=1<<(j%64) if j<128 else rng.getrandbits(64)
                y=reference(pm,n,x)
                if j<256:
                    v=x
                    for _ in range(n):v=row_apply(pm[0],v)
                    assert v==y
                assert fn(n,x)==y,(offsets,n,x,y)
                if j%4==0:data.append([str(n),str(x),str(y)])
                total+=1
            subprocess.run([compiler,'compile',str(src),str(ws)],check=True,timeout=30);fixture.write_text(json.dumps(data));subprocess.run(['node','-e',NODE,str(ws),str(fixture)],check=True,timeout=30);wasm+=len(data)
        for offsets in [(),(-1,),(64,),(True,),tuple(range(9))]:
            try:discover(offsets)
            except ValueError:pass
            else:raise AssertionError('invalid grammar admitted')
    print('PASS',total,'native cases;',wasm,'Wasm cases;',mutated,'altered certificates rejected; five invalid grammars')

if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
